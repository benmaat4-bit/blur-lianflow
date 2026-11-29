#pragma once

namespace gui::toasts {
	enum class Type : uint8_t {
		INFO,
		SUCCESS,
		FAILURE,
	};

	inline constexpr float DEFAULT_LENGTH = 4.f;

	using ClickFn = std::function<void(const std::string& id)>;

	// thread-safe, darf von jedem Thread aufgerufen werden
	void add(
		const std::string& id,
		const std::string& text,
		Type type,
		const std::optional<ClickFn>& on_click = {},
		std::optional<std::chrono::duration<float>> duration = std::chrono::duration<float>(DEFAULT_LENGTH),
		bool closable = true
	);

	void add(
		const std::string& text,
		Type type,
		const std::optional<ClickFn>& on_click = {},
		std::optional<std::chrono::duration<float>> duration = std::chrono::duration<float>(DEFAULT_LENGTH),
		bool closable = true
	);

	void close(const std::string& id);

	// nur im GUI-Thread innerhalb eines ImGui-Frames
	void render();
}
