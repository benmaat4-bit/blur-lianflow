#pragma once

#include "common/rendering.h"

namespace tasks {
	inline int finished_renders = 0;

	// Kopie des gerade fertig gewordenen Renders, damit der Endzustand einmal im GUI angezeigt werden kann
	inline std::optional<Render> current_render_copy;
	inline std::mutex current_render_copy_mutex;

	void run(const std::vector<std::filesystem::path>& arguments);

	void add_files(const std::vector<std::filesystem::path>& paths);
	void add_sample_video(const std::filesystem::path& path);
	void process_pending_files();

	void on_render_finished(Render* render, const tl::expected<RenderResult, std::string>& result);
}
