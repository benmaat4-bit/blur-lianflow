#include "preview.h"
#include "state.h"
#include "toasts.h"

#include <imgui.h>

#include "common/blur.h"
#include "common/rendering_frame.h"

namespace {
	using namespace std::chrono_literals;

	BlurSettings previewed_settings;
	bool first = true;

	std::chrono::steady_clock::time_point last_render_time = std::chrono::steady_clock::now();
	std::chrono::steady_clock::time_point last_exists_check{};
	bool sample_exists = false;

	std::mutex preview_mutex;
	std::filesystem::path preview_path;
	size_t preview_id = 0;
	std::atomic<bool> loading = false;
	std::atomic<bool> failed = false;
	std::atomic<bool> just_added_sample = false;

	std::vector<std::unique_ptr<FrameRender>> renders;
	std::mutex render_mutex;
}

std::filesystem::path gui::preview::sample_video_path() {
	return blur.settings_path / "sample_video.mp4";
}

void gui::preview::notify_sample_added() {
	just_added_sample = true;
}

void gui::preview::update() {
	const auto now = std::chrono::steady_clock::now();

	if (now - last_exists_check > 500ms) {
		std::error_code ec;
		sample_exists = std::filesystem::exists(sample_video_path(), ec);
		last_exists_check = now;
	}

	// fertige Renders aufräumen
	{
		std::lock_guard lock(render_mutex);
		std::erase_if(renders, [](const auto& render) {
			return render->can_delete();
		});
	}

	if (!sample_exists) {
		std::lock_guard lock(preview_mutex);
		preview_path.clear();
		return;
	}

	if (first) {
		first = false;
	}
	else {
		if (state::settings == previewed_settings && !just_added_sample)
			return;

		if (now - last_render_time < 50ms)
			return;
	}

	u::log("generating config preview");

	previewed_settings = state::settings;
	just_added_sample = false;
	last_render_time = now;
	loading = true;

	const auto sample_path = sample_video_path();
	const auto local_settings = state::settings;
	const auto local_app_settings = state::app_settings;

	std::thread([sample_path, local_settings, local_app_settings] {
		FrameRender* render = nullptr;

		{
			std::lock_guard lock(render_mutex);

			// laufende Renders abbrechen, ein neuer ist unterwegs
			for (auto& existing : renders) {
				existing->stop();
			}

			render = renders.emplace_back(std::make_unique<FrameRender>()).get();
		}

		auto res = render->render(sample_path, local_settings, local_app_settings);

		bool is_latest = false;
		{
			std::lock_guard lock(render_mutex);
			is_latest = render == renders.back().get();
		}

		if (is_latest) {
			loading = false;

			if (res) {
				std::lock_guard lock(preview_mutex);
				preview_id++;

				Blur::remove_temp_path(preview_path.parent_path());
				preview_path = *res;
				failed = false;

				u::log("config preview finished rendering");
			}
			else {
				failed = true;

				if (res.error() != "Input path does not exist") {
					const std::string error = res.error();

					gui::toasts::add(
						"Failed to generate config preview. Click to copy error message",
						gui::toasts::Type::FAILURE,
						[error](const std::string& id) {
							ImGui::SetClipboardText(error.c_str());
							gui::toasts::close(id);
							gui::toasts::add(
								"Copied error message to clipboard",
								gui::toasts::Type::INFO,
								{},
								std::chrono::duration<float>(2.f)
							);
						}
					);
				}
			}
		}

		render->set_can_delete();
	}).detach();
}

gui::preview::Snapshot gui::preview::get() {
	Snapshot snapshot;
	snapshot.sample_exists = sample_exists;
	snapshot.loading = loading;
	snapshot.failed = failed;

	std::lock_guard lock(preview_mutex);
	snapshot.path = preview_path;
	snapshot.id = preview_id;
	return snapshot;
}
