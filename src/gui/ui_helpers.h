#pragma once

#include <imgui_settings.h>
#include <custom_widgets.hpp>

namespace gui::ui {
	// Layout (Fenster-Client 940x640)
	inline constexpr float CONTENT_X = 200.f;
	inline constexpr float CONTENT_Y = 85.f;
	inline constexpr float CONTENT_W = 720.f;
	inline constexpr float CONTENT_H = 490.f; // Höhe ohne 40px Karten-Kopf (custom::Child addiert den)
	inline constexpr float COLUMN_GAP = 14.f;

	inline constexpr float half_width() {
		return (CONTENT_W - COLUMN_GAP) * 0.5f;
	}

	// Cursor an den Seitenanfang setzen (inkl. Slide-Animation)
	void begin_page();

	// Karte (custom::Child mit Kopf). Immer mit end_card() abschließen.
	void begin_card(const char* title, float width, float height = CONTENT_H);
	void end_card();

	bool dropdown(const char* label, std::string& value, const std::vector<std::string>& options);
	bool text_input(const char* id, const char* label, std::string& value);

	void section(const char* title);
	void hint(const std::string& text);
	void note(const std::string& text, ImColor color);

	void weighting_graph(ImVec2 size, const std::vector<double>& weights);
	void progress_bar(float width, float height, float fraction);
}
