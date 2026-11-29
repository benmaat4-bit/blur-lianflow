#pragma once

namespace gui::dialogs {
	// Öffnet den nativen Datei-Dialog in einem eigenen Thread; callback läuft in diesem Thread.
	void open_video_files(std::function<void(std::vector<std::filesystem::path>)> callback, bool multiple);

	// Datei/Ordner mit der Standard-App öffnen
	void open_path(const std::filesystem::path& path);
}
