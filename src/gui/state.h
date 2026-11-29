#pragma once

#include "common/config_app.h"
#include "common/config_blur.h"

// Bearbeitbarer Config-Zustand (Gegenstück zu gui::components::configs im alten SDL-GUI)
namespace gui::state {
	inline BlurSettings settings;
	inline BlurSettings saved_settings;

	inline GlobalAppSettings app_settings;
	inline GlobalAppSettings saved_app_settings;

	inline std::vector<std::string> gpu_types;

	inline std::atomic<bool> loaded = false;
	inline std::atomic<bool> loading = false;

	inline bool interpolate_scale = true;
	inline float interpolated_fps_mult = 5.f;
	inline int interpolated_fps = 1200;

	inline bool pre_interpolate_scale = true;
	inline float pre_interpolated_fps_mult = 2.f;
	inline int pre_interpolated_fps = 360;

	// Blur-Amount <-> Output-FPS Kopplung
	inline bool tie_initialised = false;
	inline int tie_last_fps = 0;

	void ensure_loaded();

	void set_interpolated_fps();
	void parse_interp();
	void on_load();

	void save();
	void reset_changes();
	void restore_defaults();
	void import_settings(const BlurSettings& imported);

	[[nodiscard]] bool changed();
	[[nodiscard]] bool not_default();

	// muss nach jeder Änderung von blur_output_fps aufgerufen werden, wenn gekoppelt
	void apply_blur_amount_tie();
}
