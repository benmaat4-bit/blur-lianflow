#include "pages.h"

#include "dialogs.h"
#include "gui.h"
#include "icons.h"
#include "preview.h"
#include "state.h"
#include "tasks.h"
#include "texture.h"
#include "toasts.h"
#include "ui_helpers.h"

#include "common/config_presets.h"
#include "common/weighting.h"

using namespace gui;
namespace s = gui::state;

namespace {
	using clock = std::chrono::steady_clock;

	// ---------------------------------------------------------------- helpers

	// Karte mit "Loading config..." solange die Config noch nicht geladen ist. true = Seite darf gezeichnet werden.
	bool config_ready(const char* title) {
		if (s::loaded)
			return true;

		ui::begin_page();
		ui::begin_card(title, ui::CONTENT_W);

		if (!gui::initialised) {
			ui::hint("Starting up...");
		}
		else if (!gui::initialisation_res) {
			ui::note("Failed to initialise: " + gui::initialisation_res.error(), ImColor(255, 100, 100));
		}
		else {
			ui::hint("Loading config...");
		}

		ui::end_card();
		return false;
	}

	void center_text(const char* text, ImColor color, ImFont* font = nullptr) {
		if (font)
			ImGui::PushFont(font);
		const float w = ImGui::CalcTextSize(text).x;
		ImGui::SetCursorPosX((ImGui::GetWindowSize().x - w) * 0.5f);
		ImGui::PushStyleColor(ImGuiCol_Text, color.Value);
		ImGui::TextUnformatted(text);
		ImGui::PopStyleColor();
		if (font)
			ImGui::PopFont();
	}

	bool centered_button(const char* label, ImVec2 size) {
		ImGui::SetCursorPosX((ImGui::GetWindowSize().x - size.x) * 0.5f);
		return custom::Button(label, size);
	}

	void pick_files_to_queue() {
		dialogs::open_video_files(
			[](std::vector<std::filesystem::path> paths) {
				tasks::add_files(paths);
			},
			true
		);
	}

	void pick_sample_video() {
		dialogs::open_video_files(
			[](std::vector<std::filesystem::path> paths) {
				tasks::add_sample_video(paths.front());
			},
			false
		);
	}

	// ---------------------------------------------------------------- queue

	struct QueueItem {
		uint32_t id = 0;
		std::string name;
		bool current = false;
		bool paused = false;
		RenderStatus status;
		std::filesystem::path preview_path;
	};

	QueueItem make_item(const ::Render& render, bool current) {
		QueueItem item;
		item.id = render.get_render_id();
		item.name = render.get_video_name();
		item.current = current;
		item.paused = render.is_paused();
		item.status = render.get_status();
		item.preview_path = render.get_preview_path();
		return item;
	}

	texture::Image queue_preview;
	std::filesystem::path queue_preview_path;
	int queue_preview_frame = -1;
	clock::time_point queue_preview_loaded_at{};

	std::optional<QueueItem> final_item;
	clock::time_point final_until{};

	float bar_percent = 0.f;

	void draw_current_item(const QueueItem& item, size_t queue_size) {
		std::string title = item.name;
		if (queue_size > 1)
			title = std::format("{} ({}/{})", title, tasks::finished_renders + 1, queue_size);

		ImGui::PushFont(font::regular_m);
		ImGui::TextUnformatted(title.c_str());
		ImGui::PopFont();

		const float avail_w = ImGui::GetContentRegionAvail().x;

		// Vorschau-Bild (jpg wird vom Backend laufend überschrieben)
		if (!item.preview_path.empty() && item.status.current_frame > 0) {
			const auto now = clock::now();
			const bool path_changed = item.preview_path != queue_preview_path;
			const bool frame_changed = item.status.current_frame != queue_preview_frame;

			if (path_changed || (frame_changed && now - queue_preview_loaded_at > std::chrono::milliseconds(300))) {
				std::error_code ec;
				if (std::filesystem::exists(item.preview_path, ec) &&
				    texture::load_from_file(item.preview_path, queue_preview)) {
					queue_preview_loaded_at = now;
				}
				queue_preview_path = item.preview_path;
				queue_preview_frame = item.status.current_frame;
			}

			if (queue_preview.valid()) {
				const float max_h = 190.f;
				float w = avail_w;
				float h = w * static_cast<float>(queue_preview.height) / static_cast<float>(queue_preview.width);
				if (h > max_h) {
					h = max_h;
					w = h * static_cast<float>(queue_preview.width) / static_cast<float>(queue_preview.height);
				}

				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail_w - w) * 0.5f);
				ImGui::Image(reinterpret_cast<ImTextureID>(queue_preview.srv), ImVec2(w, h));
			}
		}

		if (!item.status.init_frames) {
			ui::hint(item.paused ? "Paused" : "Initialising render...");
			return;
		}

		const float progress = static_cast<float>(item.status.current_frame) / static_cast<float>(std::max(1, item.status.total_frames));
		bar_percent = ImLerp(bar_percent, progress, std::min(1.f, ImGui::GetIO().DeltaTime * 8.f));

		ui::progress_bar(avail_w, 10.f, bar_percent);

		std::string line = std::format("{:.1f}%  |  frame {}/{}", progress * 100.f, item.status.current_frame, item.status.total_frames);
		if (item.status.fps > 0.f) {
			line += std::format("  |  {:.2f} fps", item.status.fps);

			const int eta_seconds = static_cast<int>(
				static_cast<float>(item.status.total_frames - item.status.current_frame) / item.status.fps
			);
			const int hours = eta_seconds / 3600;
			const int minutes = (eta_seconds % 3600) / 60;
			const int seconds = eta_seconds % 60;

			line += "  |  ~";
			if (hours > 0)
				line += std::format("{}h ", hours);
			if (minutes > 0 || hours > 0)
				line += std::format("{}m ", minutes);
			line += std::format("{}s left", seconds);
		}
		if (item.paused)
			line += "  |  paused";

		ui::hint(line);
	}
}

void pages::queue() {
	ui::begin_page();
	ui::begin_card("Render queue##queue", ui::CONTENT_W);

	if (!gui::initialised) {
		ui::hint("Starting up...");
		ui::end_card();
		return;
	}

	if (!gui::initialisation_res) {
		ui::note("Failed to initialise", ImColor(255, 100, 100));
		ui::note(gui::initialisation_res.error(), c::label::normal);
		ui::end_card();
		return;
	}

	// Snapshot der Queue (nicht unter Lock zeichnen)
	std::vector<QueueItem> items;
	{
		rendering.lock();

		const auto current = rendering.get_current_render();

		{
			std::lock_guard lock(tasks::current_render_copy_mutex);
			if (tasks::current_render_copy) {
				const bool still_queued =
					current && (*current)->get_render_id() == tasks::current_render_copy->get_render_id();

				if (!still_queued) {
					final_item = make_item(*tasks::current_render_copy, true);
					final_until = clock::now() + std::chrono::milliseconds(1500);
					tasks::current_render_copy.reset();
				}
			}
		}

		for (const auto& render : rendering.get_queue()) {
			items.push_back(make_item(*render, current && render.get() == *current));
		}

		rendering.unlock();
	}

	const bool show_final = final_item && clock::now() < final_until && items.empty();
	if (!show_final)
		final_item.reset();

	if (items.empty() && !show_final) {
		bar_percent = 0.f;

		const float h = ImGui::GetWindowSize().y;
		ImGui::SetCursorPosY(h * 0.5f - 90.f);
		center_text(ICON_FILM_FILL, c::main_color, font::regular_l);
		ImGui::Dummy(ImVec2(0, 4));
		center_text("Drop videos here", c::label::active, font::regular_m);
		center_text("or", c::label::normal);
		ImGui::Dummy(ImVec2(0, 4));

		if (centered_button("Open files", ImVec2(200, 44)))
			pick_files_to_queue();

		ui::end_card();
		return;
	}

	// aktuell laufender Render (oder der gerade fertig gewordene)
	const QueueItem* current_item = nullptr;
	if (show_final) {
		current_item = &*final_item;
	}
	else {
		for (const auto& item : items) {
			if (item.current) {
				current_item = &item;
				break;
			}
		}
	}

	const size_t queue_size = items.size() + static_cast<size_t>(tasks::finished_renders);

	if (current_item) {
		draw_current_item(*current_item, queue_size);
	}
	else {
		ui::hint("Waiting for the next render...");
	}

	// Steuerung
	ImGui::Dummy(ImVec2(0, 2));
	const bool can_control = current_item && !show_final;

	if (can_control) {
		if (custom::Button(current_item->paused ? "Resume" : "Pause", ImVec2(130, 40))) {
			rendering.lock();
			if (auto current = rendering.get_current_render()) {
				if ((*current)->is_paused())
					(*current)->resume();
				else
					(*current)->pause();
			}
			rendering.unlock();
		}

		ImGui::SameLine();

		if (custom::Button("Cancel", ImVec2(130, 40))) {
			rendering.lock();
			if (auto current = rendering.get_current_render())
				(*current)->stop();
			rendering.unlock();
		}

		ImGui::SameLine();
	}

	if (custom::Button("Add files", ImVec2(130, 40)))
		pick_files_to_queue();

	// Warteschlange
	std::vector<const QueueItem*> upcoming;
	for (const auto& item : items) {
		if (!item.current)
			upcoming.push_back(&item);
	}

	if (!upcoming.empty()) {
		ImGui::Dummy(ImVec2(0, 2));
		ui::section("Up next");

		constexpr size_t max_shown = 6;
		for (size_t i = 0; i < upcoming.size() && i < max_shown; ++i)
			ui::hint(upcoming[i]->name);

		if (upcoming.size() > max_shown)
			ui::hint(std::format("+ {} more", upcoming.size() - max_shown));
	}

	ui::end_card();
}

// ---------------------------------------------------------------------- preview

void pages::preview() {
	if (!config_ready("Preview##preview_loading"))
		return;

	gui::preview::update();
	const auto snapshot = gui::preview::get();

	static texture::Image image;
	static size_t loaded_id = 0;
	static std::filesystem::path loaded_path;

	if (snapshot.sample_exists && !snapshot.path.empty() && (snapshot.id != loaded_id || snapshot.path != loaded_path)) {
		std::error_code ec;
		if (std::filesystem::exists(snapshot.path, ec) && texture::load_from_file(snapshot.path, image)) {
			loaded_id = snapshot.id;
			loaded_path = snapshot.path;
		}
	}
	if (!snapshot.sample_exists && image.valid()) {
		image.release();
		loaded_path.clear();
		loaded_id = 0;
	}

	const float left_w = 470.f;
	const float right_w = ui::CONTENT_W - left_w - ui::COLUMN_GAP;

	ui::begin_page();
	ui::begin_card("Output preview##preview_left", left_w);

	if (!snapshot.sample_exists) {
		ui::hint("No preview video found.");
		ui::hint("Drop a video here to add one.");
		ImGui::Dummy(ImVec2(0, 4));
		if (custom::Button("Or open file", ImVec2(160, 40)))
			pick_sample_video();
	}
	else {
		const float avail_w = ImGui::GetContentRegionAvail().x;

		if (image.valid()) {
			const float w = avail_w;
			const float h = w * static_cast<float>(image.height) / static_cast<float>(image.width);
			ImGui::Image(
				reinterpret_cast<ImTextureID>(image.srv),
				ImVec2(w, h),
				ImVec2(0, 0),
				ImVec2(1, 1),
				ImVec4(1, 1, 1, snapshot.loading ? 0.4f : 1.f)
			);
		}
		else if (snapshot.loading) {
			ui::hint("Loading config preview...");
		}
		else {
			ui::hint("Failed to generate preview.");
		}

		ImGui::Dummy(ImVec2(0, 4));
		if (custom::Button("Change video", ImVec2(160, 40)))
			pick_sample_video();
	}

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("Config##preview_right", right_w);

	if (custom::Button("Export", ImVec2(ImGui::GetContentRegionAvail().x, 38))) {
		ImGui::SetClipboardText(config_blur::export_concise(s::settings).c_str());
		toasts::add("Exported config to clipboard", toasts::Type::INFO, {}, std::chrono::duration<float>(2.f));
	}

	if (custom::Button("Import", ImVec2(ImGui::GetContentRegionAvail().x, 38))) {
		const char* clipboard = ImGui::GetClipboardText();
		if (clipboard && *clipboard) {
			try {
				s::import_settings(config_blur::parse(std::string(clipboard)));
				toasts::add("Imported config from clipboard", toasts::Type::INFO, {}, std::chrono::duration<float>(2.f));
			}
			catch (const std::exception& e) {
				toasts::add(
					std::string("Failed to load config: ") + e.what(),
					toasts::Type::FAILURE,
					{},
					std::chrono::duration<float>(3.f)
				);
			}
		}
		else {
			toasts::add("Clipboard is empty or unreadable", toasts::Type::FAILURE, {}, std::chrono::duration<float>(2.f));
		}
	}

	if (custom::Button("Config folder", ImVec2(ImGui::GetContentRegionAvail().x, 38)))
		dialogs::open_path(::blur.settings_path);

	auto validation = config_blur::validate(s::settings, false);
	if (!validation) {
		ui::note(validation.error(), ImColor(255, 100, 100));

		if (custom::Button("Fix invalid options", ImVec2(ImGui::GetContentRegionAvail().x, 38)))
			config_blur::validate(s::settings, true);
	}

	ui::end_card();
}

// ------------------------------------------------------------------------ blur

void pages::blur() {
	if (!config_ready("Blur##blur_loading"))
		return;

	auto& st = s::settings;

	ui::begin_page();
	ui::begin_card("Blur##blur_left", ui::half_width());

	custom::Checkbox("Enable blur", &st.blur);

	if (st.blur) {
		const int old_fps = st.blur_output_fps;

		custom::SliderFloat("Blur amount", &st.blur_amount, 0.f, 2.f, "%.2f");
		custom::SliderInt("Output FPS", &st.blur_output_fps, 1, 120, "%d fps");
		(void)old_fps;
		s::apply_blur_amount_tie();

		ui::dropdown(
			"Blur weighting",
			st.blur_weighting,
			{ "equal", "gaussian_sym", "vegas", "pyramid", "gaussian", "ascending", "descending", "gaussian_reverse" }
		);

		custom::SliderFloat("Blur gamma", &st.blur_gamma, 1.f, 10.f, "%.2f");
		custom::Checkbox("Tie blur amount to FPS", &s::app_settings.blur_amount_tied_to_fps);
	}

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("Weighting##blur_right", ui::half_width());

	int interp_fps = 1200;
	bool parsed_interp_fps = false;
	if (st.interpolate) {
		std::istringstream iss(st.interpolated_fps);
		int temp_fps{};
		if ((iss >> temp_fps) && iss.eof()) {
			interp_fps = temp_fps;
			parsed_interp_fps = true;
		}
	}

	if (!st.blur) {
		ui::hint("Blur is disabled.");
	}
	else {
		const auto weights_res = weighting::get_weights(st, interp_fps);
		if (weights_res.error.empty()) {
			ui::weighting_graph(ImVec2(ImGui::GetContentRegionAvail().x, 200.f), weights_res.weights);
			if (!parsed_interp_fps && st.interpolate)
				ui::hint("Interpolated FPS is a multiplier, graph assumes 1200 fps.");
			ui::hint(std::format("{} frames blended per output frame", weights_res.weights.size()));
		}
		else {
			ui::note(weights_res.error, ImColor(255, 100, 100));
		}
	}

	ui::end_card();
}

// -------------------------------------------------------------- interpolation

void pages::interpolation() {
	if (!config_ready("Interpolation##interp_loading"))
		return;

	auto& st = s::settings;

	ui::begin_page();
	ui::begin_card("Interpolation##interp_left", ui::half_width());

	custom::Checkbox("Interpolate", &st.interpolate);

	if (st.interpolate) {
		if (custom::Checkbox("Scale by FPS multiplier", &s::interpolate_scale))
			s::set_interpolated_fps();

		if (s::interpolate_scale) {
			if (custom::SliderFloat("Interpolated FPS", &s::interpolated_fps_mult, 1.f, 10.f, "%.1fx"))
				s::set_interpolated_fps();
		}
		else {
			if (custom::SliderInt("Interpolated FPS ", &s::interpolated_fps, 1, std::max(2, st.blur_output_fps * 50), "%d fps"))
				s::set_interpolated_fps();
		}

		ui::dropdown("Interpolation method", st.interpolation_method, { "svp", "rife" });
	}

	if (st.interpolate && st.interpolation_method != "rife") {
		ui::section("Pre-interpolation");
		custom::Checkbox("Pre-interpolate", &st.pre_interpolate);

		if (st.pre_interpolate) {
			if (custom::Checkbox("Pre-scale by multiplier", &s::pre_interpolate_scale))
				s::set_interpolated_fps();

			if (s::pre_interpolate_scale) {
				if (custom::SliderFloat(
						"Pre-interpolated FPS",
						&s::pre_interpolated_fps_mult,
						1.f,
						s::interpolate_scale ? std::max(1.f, s::interpolated_fps_mult) : 10.f,
						"%.1fx"
					))
					s::set_interpolated_fps();
			}
			else {
				if (custom::SliderInt(
						"Pre-interpolated FPS ",
						&s::pre_interpolated_fps,
						1,
						!s::interpolate_scale ? std::max(2, s::interpolated_fps) : 2400,
						"%d fps"
					))
					s::set_interpolated_fps();
			}
		}
	}

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("Deduplication##interp_right", ui::half_width());

	custom::Checkbox("Deduplicate", &st.deduplicate);
	if (st.deduplicate)
		ui::dropdown("Deduplicate method", st.deduplicate_method, { "svp", "rife", "old" });

	ui::end_card();
}

// ---------------------------------------------------------------------- output

namespace {
	struct EncodeCache {
		bool valid = false;
		bool gpu_encoding = false;
		std::string gpu_type;
		std::string preset;
		std::vector<std::string> presets;
		config_presets::QualityConfig quality{ 0, 51, "" };
	};
	EncodeCache encode_cache;

	void refresh_encode_cache() {
		const auto& st = s::settings;
		const auto& app = s::app_settings;

		if (encode_cache.valid && encode_cache.gpu_encoding == st.gpu_encoding && encode_cache.gpu_type == app.gpu_type &&
		    encode_cache.preset == st.encode_preset)
			return;

		encode_cache.valid = true;
		encode_cache.gpu_encoding = st.gpu_encoding;
		encode_cache.gpu_type = app.gpu_type;
		encode_cache.preset = st.encode_preset;
		encode_cache.presets = u::get_supported_presets(st.gpu_encoding, app.gpu_type);

		auto preset_args = config_presets::get_preset_params(
			st.gpu_encoding ? app.gpu_type : "cpu",
			u::to_lower(st.encode_preset.empty() ? "h264" : st.encode_preset),
			st.quality
		);
		auto codec = config_presets::extract_codec_from_args(preset_args);
		encode_cache.quality = config_presets::get_quality_config(codec ? *codec : "");
	}
}

void pages::output() {
	if (!config_ready("Output##output_loading"))
		return;

	auto& st = s::settings;
	auto& app = s::app_settings;

	refresh_encode_cache();

	ui::begin_page();
	ui::begin_card("Encoding##output_left", ui::half_width());

	ui::dropdown(
		st.gpu_encoding ? "Preset (gpu)" : "Preset (cpu)", st.encode_preset, encode_cache.presets
	);

	if (st.advanced.ffmpeg_override.empty()) {
		custom::SliderInt("Quality", &st.quality, encode_cache.quality.min_quality, encode_cache.quality.max_quality, "%d");

		std::string label = encode_cache.quality.quality_label;
		while (!label.empty() && (label.back() == '\n' || label.back() == ' '))
			label.pop_back();
		if (!label.empty())
			ui::hint(label);
	}
	else {
		ui::note("Quality overridden by custom ffmpeg filters", ImColor(252, 186, 3));
	}

	custom::Checkbox("Preview", &st.preview);
	custom::Checkbox("Detailed filenames", &st.detailed_filenames);
	custom::Checkbox("Copy dates", &st.copy_dates);

	ui::text_input("output_path", "Output path", app.output_prefix);

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("GPU acceleration##output_right", ui::half_width());

	custom::Checkbox("GPU decoding", &st.gpu_decoding);
	custom::Checkbox("GPU interpolation", &st.gpu_interpolation);

	if (st.advanced.ffmpeg_override.empty()) {
		custom::Checkbox("GPU encoding", &st.gpu_encoding);

		if (st.gpu_encoding && s::gpu_types.size() > 1)
			ui::dropdown("Encoding device", app.gpu_type, s::gpu_types);
	}
	else {
		ui::note("GPU encoding overridden by custom ffmpeg filters", ImColor(252, 186, 3));
	}

	std::string rife_gpu;
	if (app.rife_gpu_index == -1) {
		rife_gpu = "default (first available)";
	}
	else {
		const auto it = ::blur.rife_gpus.find(app.rife_gpu_index);
		if (::blur.initialised_rife_gpus && it != ::blur.rife_gpus.end())
			rife_gpu = it->second;
		else
			rife_gpu = std::format("gpu {}", app.rife_gpu_index);
	}

	if (!::blur.rife_gpu_names.empty()) {
		if (ui::dropdown("RIFE GPU", rife_gpu, ::blur.rife_gpu_names)) {
			for (const auto& [index, name] : ::blur.rife_gpus) {
				if (name == rife_gpu)
					app.rife_gpu_index = index;
			}
		}
	}
	else {
		ui::hint("RIFE GPU: " + rife_gpu);
	}

	ui::end_card();
}

// --------------------------------------------------------------------- effects

void pages::effects() {
	if (!config_ready("Effects##effects_loading"))
		return;

	auto& st = s::settings;

	ui::begin_page();
	ui::begin_card("Timescale##effects_left", ui::half_width());

	custom::Checkbox("Enable timescale", &st.timescale);
	if (st.timescale) {
		custom::SliderFloat("Input timescale", &st.input_timescale, 0.f, 2.f, "%.2f");
		custom::SliderFloat("Output timescale", &st.output_timescale, 0.f, 2.f, "%.2f");
		custom::Checkbox("Adjust audio pitch", &st.output_timescale_audio_pitch);
	}

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("Filters##effects_right", ui::half_width());

	custom::Checkbox("Enable filters", &st.filters);
	if (st.filters) {
		custom::SliderFloat("Brightness", &st.brightness, 0.f, 2.f, "%.2f");
		custom::SliderFloat("Saturation", &st.saturation, 0.f, 2.f, "%.2f");
		custom::SliderFloat("Contrast", &st.contrast, 0.f, 2.f, "%.2f");
	}

	ui::end_card();
}

// -------------------------------------------------------------------- advanced

void pages::advanced() {
	if (!config_ready("Advanced##advanced_loading"))
		return;

	auto& st = s::settings;
	auto& adv = st.advanced;

	const bool modified_advanced = adv != config_blur::DEFAULT_CONFIG.advanced;

	ui::begin_page();
	ui::begin_card("Advanced##advanced", ui::CONTENT_W);

	if (modified_advanced) {
		st.override_advanced = true;
		ui::note("Advanced options are forced on because settings in this section have been modified.", ImColor(252, 186, 3));
	}
	else {
		custom::Checkbox("Override advanced options", &st.override_advanced);
	}

	if (!st.override_advanced) {
		adv = config_blur::DEFAULT_CONFIG.advanced;
		ui::end_card();
		return;
	}

	if (st.deduplicate_method != "old") {
		ui::section("Deduplication");
		custom::SliderInt("Deduplicate range", &adv.deduplicate_range, -1, 10, "%d");
		ui::hint("-1 = infinite");
	}

	ui::text_input("dedup_threshold", "Deduplicate threshold", adv.deduplicate_threshold);
	{
		std::istringstream iss(adv.deduplicate_threshold);
		float f = 0.f;
		iss >> std::noskipws >> f;
		if (!(iss.eof() && !iss.fail()))
			ui::note("Deduplicate threshold must be a decimal number", ImColor(255, 80, 80));
	}

	ui::section("Rendering");
	ui::text_input("video_container", "Video container", adv.video_container);
	ui::text_input("ffmpeg_override", "Custom ffmpeg filters", adv.ffmpeg_override);

	if (st.timescale && (u::contains(adv.ffmpeg_override, "-c:a copy") || u::contains(adv.ffmpeg_override, "-codec:a copy")))
		ui::note("Cannot use -c:a copy while using timescale", ImColor(255, 80, 80));

	custom::Checkbox("Debug", &adv.debug);

	ui::section("Interpolation");
	if (st.interpolation_method == "svp") {
		ui::dropdown("SVP preset", adv.svp_interpolation_preset, config_blur::SVP_INTERPOLATION_PRESETS);
		ui::dropdown("SVP algorithm", adv.svp_interpolation_algorithm, config_blur::SVP_INTERPOLATION_ALGORITHMS);
	}
	ui::dropdown("Block size", adv.interpolation_blocksize, config_blur::INTERPOLATION_BLOCK_SIZES);
	custom::SliderInt("Mask area", &adv.interpolation_mask_area, 0, 500, "%d");
	ui::text_input("rife_model", "RIFE model", adv.rife_model);

	ui::section("Blur");
	custom::SliderFloat("Gaussian std dev", &adv.blur_weighting_gaussian_std_dev, 0.f, 10.f, "%.2f");
	custom::SliderFloat("Gaussian mean", &adv.blur_weighting_gaussian_mean, 0.f, 2.f, "%.2f");
	ui::text_input("gaussian_bound", "Gaussian bound", adv.blur_weighting_gaussian_bound);

	ui::end_card();
}

// ------------------------------------------------------------------------- app

void pages::app() {
	if (!config_ready("App##app_loading"))
		return;

	auto& app = s::app_settings;

	ui::begin_page();
	ui::begin_card("Notifications##app_left", ui::half_width());

	custom::Checkbox("Notify when a render succeeds", &app.render_success_notifications);
	custom::Checkbox("Notify when a render fails", &app.render_failure_notifications);
	custom::Checkbox("Notify about config override", &app.notify_about_config_override);

	ui::end_card();

	ImGui::SameLine(0, ui::COLUMN_GAP);

	ui::begin_card("Updates & info##app_right", ui::half_width());

	custom::Checkbox("Check for updates", &app.check_updates);
	custom::Checkbox("Include beta versions", &app.check_beta);

	ui::hint("Version " + BLUR_VERSION);
	ui::hint("Config: " + u::tostring(::blur.settings_path.native()));

	ui::end_card();
}

void pages::shutdown() {
	queue_preview.release();
}
