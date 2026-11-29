#include "tasks.h"

#include "common/config_app.h"
#include "common/rendering.h"

#include "dialogs.h"
#include "gui.h"
#include "preview.h"
#include "toasts.h"

#include "os/desktop_notification.h"

namespace {
	std::vector<std::filesystem::path> pending_video_paths;
	std::mutex pending_video_paths_mutex;

	std::optional<std::filesystem::path> canonicalise(const std::filesystem::path& path) {
		std::error_code ec;
		auto result = std::filesystem::canonical(path, ec);
		if (ec || result.empty() || !std::filesystem::exists(result, ec))
			return {};

		return result;
	}
}

void tasks::run(const std::vector<std::filesystem::path>& arguments) {
	gui::initialisation_res = blur.initialise(false, true);
	gui::initialised = true;

	rendering.set_progress_callback([] {
		std::optional<Render*> current_render_opt = rendering.get_current_render();
		if (current_render_opt) {
			Render& current_render = **current_render_opt;

			RenderStatus status = current_render.get_status();
			if (status.finished) {
				u::log("current render is finished, copying it so its final state can be displayed once by gui");

				// wird gleich gelöscht, Kopie wird vom GUI mindestens einmal angezeigt
				std::lock_guard lock(current_render_copy_mutex);
				current_render_copy = current_render;
			}
		}
	});

	rendering.set_render_finished_callback([](Render* render, const tl::expected<RenderResult, std::string>& result) {
		on_render_finished(render, result);
	});

	auto update_res = Blur::check_updates();
	if (update_res && !update_res->is_latest) {
		static const auto update_notification_duration = std::chrono::duration<float>(15.f);

		const auto latest_tag = update_res->latest_tag;

		gui::toasts::add(
			std::format("There's a newer version ({}) available! Click to run the installer.", latest_tag),
			gui::toasts::Type::INFO,
			[latest_tag](const std::string& id) {
				gui::toasts::close(id);

				const static std::string update_notification_id = "update progress notification";

				gui::toasts::add(
					update_notification_id,
					"Downloading update...",
					gui::toasts::Type::INFO,
					{},
					std::chrono::duration<float>(gui::toasts::DEFAULT_LENGTH),
					false
				);

				std::thread([latest_tag] {
					Blur::update(latest_tag, [](const std::string& text, bool done) {
						gui::toasts::add(
							update_notification_id,
							text,
							gui::toasts::Type::INFO,
							{},
							std::chrono::duration<float>(gui::toasts::DEFAULT_LENGTH),
							done
						);
					});

					blur.exiting = true;
				}).detach();
			},
			update_notification_duration
		);
	}

	add_files(arguments);

	std::thread([] {
		while (!blur.exiting) {
			process_pending_files();

			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
	}).detach();

	while (!blur.exiting) {
		if (!rendering.render_next_video()) {
			finished_renders = 0;
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		else {
			finished_renders++;
		}
	}
}

void tasks::add_files(const std::vector<std::filesystem::path>& paths) {
	std::lock_guard<std::mutex> lock(pending_video_paths_mutex);

	for (const auto& raw_path : paths) {
		auto path = canonicalise(raw_path);
		if (!path)
			continue;

		u::log("queueing {}", *path);

		if (gui::current_tab != gui::TAB_QUEUE) {
			gui::toasts::add(std::format("Queued '{}' for rendering", path->filename()), gui::toasts::Type::INFO);
		}

		pending_video_paths.push_back(*path);
	}
}

void tasks::process_pending_files() {
	std::vector<std::filesystem::path> video_paths_to_process;

	{
		std::lock_guard<std::mutex> lock(pending_video_paths_mutex);
		if (pending_video_paths.empty())
			return;

		video_paths_to_process = std::move(pending_video_paths);
		pending_video_paths.clear();
	}

	auto app_config = config_app::get_app_config();

	for (auto& video_path : video_paths_to_process) {
		auto video_info = u::get_video_info(video_path);

		Render render(video_path, video_info);

		if (!video_info.has_video_stream) {
			gui::toasts::add(
				std::format("File is not a valid video or is unreadable: {}", render.get_input_video_path()),
				gui::toasts::Type::FAILURE
			);
			continue;
		}

		if (app_config.notify_about_config_override) {
			if (!render.is_global_config())
				gui::toasts::add("Using override config from video folder", gui::toasts::Type::INFO);
		}

		rendering.queue_render(std::move(render));
	}
}

void tasks::add_sample_video(const std::filesystem::path& raw_path) {
	auto path = canonicalise(raw_path);
	if (!path)
		return;

	const auto video_info = u::get_video_info(*path);
	if (!video_info.has_video_stream) {
		gui::toasts::add(
			std::format("File is not a valid video or is unreadable: {}", path->filename()),
			gui::toasts::Type::FAILURE
		);
		return;
	}

	const auto sample_video_path = gui::preview::sample_video_path();

	std::error_code ec;
	std::filesystem::copy(*path, sample_video_path, std::filesystem::copy_options::overwrite_existing, ec);
	if (ec) {
		gui::toasts::add(std::format("Failed to add sample video: {}", ec.message()), gui::toasts::Type::FAILURE);
		return;
	}

	gui::toasts::add("Added sample video", gui::toasts::Type::SUCCESS);
	gui::preview::notify_sample_added();
}

void tasks::on_render_finished(Render* render, const tl::expected<RenderResult, std::string>& result) {
	if (!result) {
		const std::string error = result.error();

		gui::toasts::add(
			std::format("Render '{}' failed. Click to copy error message", render->get_video_name()),
			gui::toasts::Type::FAILURE,
			[error](const std::string& id) {
				ImGui::SetClipboardText(error.c_str()); // läuft im GUI-Thread (Klick auf den Toast)

				gui::toasts::close(id);

				gui::toasts::add(
					"Copied error message to clipboard", gui::toasts::Type::INFO, {}, std::chrono::duration<float>(2.f)
				);
			},
			std::nullopt
		);

		auto app_config = config_app::get_app_config();
		if (app_config.render_failure_notifications) {
			desktop_notification::show("Blur render failed", u::truncate_with_ellipsis(error, 100));
		}
		return;
	}

	if (result->stopped) {
		gui::toasts::add(std::format("Render '{}' stopped", render->get_video_name()), gui::toasts::Type::INFO);
		return;
	}

	auto output_path = render->get_output_video_path();

	gui::toasts::add(
		std::format("Render '{}' completed", render->get_video_name()),
		gui::toasts::Type::SUCCESS,
		[output_path](const std::string& id) {
			gui::dialogs::open_path(output_path);
		}
	);

	auto app_config = config_app::get_app_config();
	if (app_config.render_success_notifications) {
		desktop_notification::show("Blur render complete", "Render completed successfully");
	}
}
