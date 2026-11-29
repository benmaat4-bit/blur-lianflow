#pragma once

// Config-Vorschau (rendert ein Beispielvideo mit den aktuellen Einstellungen), Logik aus dem alten SDL-GUI
namespace gui::preview {
	struct Snapshot {
		bool sample_exists = false;
		bool loading = false;
		bool failed = false;
		std::filesystem::path path; // fertiges Vorschau-Bild (jpg)
		size_t id = 0;              // ändert sich bei jedem neuen Bild
	};

	[[nodiscard]] std::filesystem::path sample_video_path();

	// pro Frame aufrufen solange der Preview-Tab offen ist (debounced, rendert nur bei Änderungen)
	void update();

	[[nodiscard]] Snapshot get();

	void notify_sample_added();
}
