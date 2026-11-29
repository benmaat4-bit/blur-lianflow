#include "state.h"
#include "gui.h"
#include "toasts.h"

#include "common/blur.h"

void gui::state::ensure_loaded() {
	if (loaded || loading)
		return;

	if (!gui::initialised || !gui::initialisation_res)
		return;

	loading = true;

	std::thread([] {
		BlurSettings new_settings;
		GlobalAppSettings new_app_settings;
		std::vector<std::string> new_gpu_types;

		try {
			new_settings = config_blur::parse_global_config();
			new_app_settings = config_app::get_app_config();
		}
		catch (const std::exception& e) {
			toasts::add(
				std::string("Failed to load config, using defaults: ") + e.what(),
				toasts::Type::FAILURE,
				{},
				std::chrono::duration<float>(5.f)
			);
		}

		try {
			// kann beim ersten Aufruf dauern (testet Hardware-Encoder), deshalb nicht im GUI-Thread
			new_gpu_types = u::get_available_gpu_types();
		}
		catch (...) {
		}

		settings = new_settings;
		app_settings = new_app_settings;
		gpu_types = new_gpu_types;
		on_load();

		loaded = true;
		loading = false;
	}).detach();
}

void gui::state::set_interpolated_fps() {
	if (interpolate_scale) {
		settings.interpolated_fps = std::format("{}x", interpolated_fps_mult);
	}
	else {
		settings.interpolated_fps = std::to_string(interpolated_fps);
	}

	if (pre_interpolate_scale) {
		if (interpolate_scale)
			pre_interpolated_fps_mult = std::min(pre_interpolated_fps_mult, interpolated_fps_mult);

		settings.pre_interpolated_fps = std::format("{}x", pre_interpolated_fps_mult);
	}
	else {
		if (!interpolate_scale)
			pre_interpolated_fps = std::min(pre_interpolated_fps, interpolated_fps);

		settings.pre_interpolated_fps = std::to_string(pre_interpolated_fps);
	}
}

void gui::state::parse_interp() {
	auto parse_fps_setting = [](const std::string& fps_setting,
								int& fps,
								float& fps_mult,
								bool& scale_mode,
								const std::string& log_prefix) {
		try {
			auto split = u::split_string(fps_setting, "x");
			if (split.size() > 1) {
				fps_mult = std::stof(split[0]);
				scale_mode = true;
			}
			else {
				fps = static_cast<int>(std::stof(fps_setting));
				scale_mode = false;
			}

			u::log("loaded {}interp, scale: {} (fps: {}, mult: {})", log_prefix, scale_mode, fps, fps_mult);
		}
		catch (const std::exception&) {
			u::log("failed to parse {}interpolated fps, setting defaults cos user error", log_prefix);
			set_interpolated_fps();
		}
	};

	parse_fps_setting(settings.interpolated_fps, interpolated_fps, interpolated_fps_mult, interpolate_scale, "");
	parse_fps_setting(
		settings.pre_interpolated_fps, pre_interpolated_fps, pre_interpolated_fps_mult, pre_interpolate_scale, "pre-"
	);
}

void gui::state::on_load() {
	saved_settings = settings;
	saved_app_settings = app_settings;
	tie_initialised = false;
	parse_interp();
}

void gui::state::save() {
	config_blur::create(config_blur::get_global_config_path(), settings);
	saved_settings = settings;

	config_app::create(config_app::get_app_config_path(), app_settings);
	saved_app_settings = app_settings;
}

void gui::state::reset_changes() {
	settings = saved_settings;
	app_settings = saved_app_settings;
	on_load();
}

void gui::state::restore_defaults() {
	settings = config_blur::DEFAULT_CONFIG;

	// GPU-Auswahl bleibt, sonst taucht "restore defaults" immer wieder auf (Default-Config kennt keine GPU)
	const auto gpu_type = app_settings.gpu_type;
	const auto rife_gpu_index = app_settings.rife_gpu_index;
	app_settings = config_app::DEFAULT_CONFIG;
	app_settings.gpu_type = gpu_type;
	app_settings.rife_gpu_index = rife_gpu_index;

	tie_initialised = false;
	parse_interp();
}

void gui::state::import_settings(const BlurSettings& imported) {
	settings = imported;
	tie_initialised = false;
	parse_interp();
}

bool gui::state::changed() {
	return settings != saved_settings || app_settings != saved_app_settings;
}

bool gui::state::not_default() {
	auto modified_default_app = config_app::DEFAULT_CONFIG;
	modified_default_app.gpu_type = app_settings.gpu_type;
	modified_default_app.rife_gpu_index = app_settings.rife_gpu_index;

	return settings != config_blur::DEFAULT_CONFIG || app_settings != modified_default_app;
}

void gui::state::apply_blur_amount_tie() {
	if (!app_settings.blur_amount_tied_to_fps) {
		tie_initialised = false;
		return;
	}

	if (tie_initialised && tie_last_fps > 0 && settings.blur_output_fps != tie_last_fps) {
		const float proportion = static_cast<float>(settings.blur_output_fps) / static_cast<float>(tie_last_fps);
		settings.blur_amount = std::clamp(settings.blur_amount * proportion, 0.f, 2.f);
	}

	tie_last_fps = settings.blur_output_fps;
	tie_initialised = true;
}
