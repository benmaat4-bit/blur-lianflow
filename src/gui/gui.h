#pragma once

namespace gui {
	// vom Backend-Thread (tasks::run) gesetzt, vom GUI-Thread gelesen
	inline std::atomic<bool> initialised = false;
	inline tl::expected<void, std::string> initialisation_res = tl::make_unexpected("Not initialised");

	inline HWND hwnd = nullptr;
	inline ID3D11Device* d3d_device = nullptr;
	inline ID3D11DeviceContext* d3d_context = nullptr;

	// Tabs (Reihenfolge = Reihenfolge in der linken Leiste)
	enum Tab : int {
		TAB_QUEUE = 0,
		TAB_PREVIEW,
		TAB_BLUR,
		TAB_INTERPOLATION,
		TAB_OUTPUT,
		TAB_EFFECTS,
		TAB_ADVANCED,
		TAB_APP,
		TAB_COUNT
	};

	inline std::atomic<int> current_tab = TAB_QUEUE;

	bool is_window_focused();
	void focus_window();
	void request_tab(Tab tab);

	int run();
}
