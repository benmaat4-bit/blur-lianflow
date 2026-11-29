#include "gui.h"

#include "dialogs.h"
#include "icons.h"
#include "pages.h"
#include "preview.h"
#include "state.h"
#include "tasks.h"
#include "toasts.h"
#include "ui_helpers.h"

#include "os/desktop_notification.h"

#include <misc/freetype/imgui_freetype.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <dwmapi.h>

// Schriften: Poppins (font.h) und Icon-Font (font_defines.h). Nur in dieser Datei einbinden (Daten-Arrays).
#include <font.h>
#include <font_defines.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {
	constexpr int CLIENT_W = 940;
	constexpr int CLIENT_H = 640;

	IDXGISwapChain* swap_chain = nullptr;
	ID3D11RenderTargetView* render_target = nullptr;
	UINT resize_w = 0;
	UINT resize_h = 0;

	int shown_tab = gui::TAB_QUEUE;

	void create_render_target() {
		ID3D11Texture2D* back_buffer = nullptr;
		swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer));
		gui::d3d_device->CreateRenderTargetView(back_buffer, nullptr, &render_target);
		back_buffer->Release();
	}

	void cleanup_render_target() {
		if (render_target) {
			render_target->Release();
			render_target = nullptr;
		}
	}

	bool create_device(HWND hwnd) {
		DXGI_SWAP_CHAIN_DESC sd{};
		sd.BufferCount = 2;
		sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		sd.BufferDesc.RefreshRate.Numerator = 60;
		sd.BufferDesc.RefreshRate.Denominator = 1;
		sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		sd.OutputWindow = hwnd;
		sd.SampleDesc.Count = 1;
		sd.Windowed = TRUE;
		sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

		const D3D_FEATURE_LEVEL levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
		D3D_FEATURE_LEVEL level;

		HRESULT res = D3D11CreateDeviceAndSwapChain(
			nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &swap_chain,
			&gui::d3d_device, &level, &gui::d3d_context
		);
		if (res == DXGI_ERROR_UNSUPPORTED) {
			res = D3D11CreateDeviceAndSwapChain(
				nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &swap_chain,
				&gui::d3d_device, &level, &gui::d3d_context
			);
		}
		if (res != S_OK)
			return false;

		create_render_target();
		return true;
	}

	void cleanup_device() {
		cleanup_render_target();
		if (swap_chain) { swap_chain->Release(); swap_chain = nullptr; }
		if (gui::d3d_context) { gui::d3d_context->Release(); gui::d3d_context = nullptr; }
		if (gui::d3d_device) { gui::d3d_device->Release(); gui::d3d_device = nullptr; }
	}

	void handle_dropped_files(const std::vector<std::filesystem::path>& paths) {
		std::vector<std::filesystem::path> videos;

		for (const auto& path : paths) {
			if (u::to_lower(u::tostring(path.extension().native())) == ".cfg") {
				try {
					const auto file_settings = config_blur::parse(path);
					gui::state::import_settings(file_settings);
					gui::request_tab(gui::TAB_BLUR);
					gui::toasts::add("Imported config", gui::toasts::Type::INFO, {}, std::chrono::duration<float>(2.f));
				}
				catch (const std::exception& e) {
					gui::toasts::add(
						std::string("Failed to load config: ") + e.what(),
						gui::toasts::Type::FAILURE,
						{},
						std::chrono::duration<float>(3.f)
					);
				}
				continue;
			}

			videos.push_back(path);
		}

		if (videos.empty())
			return;

		// Auf Einstellungs-Tabs ohne Beispielvideo wird das Video als Vorschau-Video übernommen
		const bool on_settings_tab = gui::current_tab != gui::TAB_QUEUE;
		std::error_code ec;
		if (on_settings_tab && !std::filesystem::exists(gui::preview::sample_video_path(), ec)) {
			const auto sample = videos.front();
			std::thread([sample] { tasks::add_sample_video(sample); }).detach();
			return;
		}

		tasks::add_files(videos);
	}

	LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
		if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam))
			return true;

		switch (msg) {
			case WM_SIZE:
				if (wparam == SIZE_MINIMIZED)
					return 0;
				resize_w = LOWORD(lparam);
				resize_h = HIWORD(lparam);
				return 0;

			case WM_SYSCOMMAND:
				if ((wparam & 0xfff0) == SC_KEYMENU)
					return 0;
				break;

			case WM_DROPFILES: {
				HDROP drop = reinterpret_cast<HDROP>(wparam);
				const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);

				std::vector<std::filesystem::path> paths;
				for (UINT i = 0; i < count; ++i) {
					const UINT len = DragQueryFileW(drop, i, nullptr, 0);
					std::wstring buffer(len + 1, L'\0');
					DragQueryFileW(drop, i, buffer.data(), len + 1);
					buffer.resize(len);
					paths.emplace_back(buffer);
				}
				DragFinish(drop);

				handle_dropped_files(paths);
				return 0;
			}

			case WM_DESTROY:
				PostQuitMessage(0);
				return 0;

			default:
				break;
		}

		return DefWindowProcW(hwnd, msg, wparam, lparam);
	}

	void setup_fonts() {
		ImGuiIO& io = ImGui::GetIO();

		static ImFontConfig cfg;
		cfg.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_NoHinting | ImGuiFreeTypeBuilderFlags_LightHinting | ImGuiFreeTypeBuilderFlags_LoadColor;
		cfg.FontDataOwnedByAtlas = false; // statische Arrays, ImGui darf sie nicht freigeben

		static ImWchar icon_ranges[] = { 0x1, 0x10FFFD, 0 };

		static ImFontConfig icon_config;
		icon_config.OversampleH = icon_config.OversampleV = 1;
		icon_config.MergeMode = true;
		icon_config.GlyphOffset.y = 2;

		const ImWchar* ranges = io.Fonts->GetGlyphRangesCyrillic();

		// Standard-Font (+ Icons)
		io.Fonts->AddFontFromMemoryTTF(PoppinsRegular, sizeof(PoppinsRegular), 20.f, &cfg, ranges);
		io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85, 18.f, &icon_config, icon_ranges);

		font::esp_font = io.Fonts->AddFontFromMemoryTTF(PoppinsRegular, sizeof(PoppinsRegular), 17.f, &cfg, ranges);
		font::regular_m = io.Fonts->AddFontFromMemoryTTF(PoppinsMedium, sizeof(PoppinsMedium), 21.f, &cfg, ranges);
		font::regular_l = io.Fonts->AddFontFromMemoryTTF(PoppinsMedium, sizeof(PoppinsMedium), 41.f, &cfg, ranges);
		font::s_inter_semibold = io.Fonts->AddFontFromMemoryTTF(PoppinsSemiBold, sizeof(PoppinsSemiBold), 17.f, &cfg, ranges);
		font::bold_font = io.Fonts->AddFontFromMemoryTTF(PoppinsBold, sizeof(PoppinsBold), 23.f, &cfg, ranges);
		io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85, 32.f, &icon_config, icon_ranges);
		font::inter_medium = io.Fonts->AddFontFromMemoryTTF(PoppinsMedium, sizeof(PoppinsMedium), 17.f, &cfg, ranges);

		// regular_l wird für das große Icon in der Queue benutzt -> Icons auch dort mergen
		// (ImGui merged immer in den zuletzt hinzugefügten Font, deshalb hier nicht möglich; Fallback: bold_font hat Icons)
		font::regular_l = font::bold_font;
	}

	void setup_style() {
		ImGuiStyle& s = ImGui::GetStyle();
		s.FramePadding = ImVec2(18, 10);
		s.ItemSpacing = ImVec2(4, 10);
		s.FrameRounding = 2.f;
		s.WindowRounding = 20.f;
		s.WindowBorderSize = 0.f;
		s.PopupBorderSize = 0.f;
		s.WindowPadding = ImVec2(20, 20);
		s.ChildBorderSize = 1.f;
		s.Colors[ImGuiCol_Border] = ImVec4(0.f, 0.f, 0.f, 0.f);
		s.Colors[ImGuiCol_Separator] = ImVec4(1.f, 1.f, 1.f, 0.2f);
		s.Colors[ImGuiCol_BorderShadow] = ImVec4(0.f, 0.f, 0.f, 0.f);
		s.WindowShadowSize = 0;
		s.PopupRounding = 5.f;
		s.ScrollbarSize = 1;
		s.SeparatorTextPadding = ImVec2(10, 10);

		// Fenster ist nicht transparent (kein Overlay) -> opake Hintergründe
		c::window_bg_color = rgba(20, 20, 24, 1.f);
		c::background_color = rgba(34, 34, 40, 0.9f);
		c::bg::size = ImVec2(CLIENT_W, CLIENT_H);
		c::bg::rounding = 0.f;
	}

	const char* tab_names[] = { "Queue", "Preview", "Blur", "Interpolation", "Output", "Effects", "Advanced", "App" };

	void draw_tabs() {
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(14, 14));
		ImGui::SetCursorPos(ImVec2(20.f, 85.f));
		ImGui::BeginChild("tabs", ImVec2(160, ImGui::GetContentRegionAvail().y));
		{
			auto header = [](const char* name) {
				ImGui::PushFont(font::regular_m);
				ImGui::TextColored(ImVec4(1.f, 1.f, 1.f, 1.f), "%s", name);
				ImGui::PopFont();
			};

			for (int i = 0; i < gui::TAB_COUNT; ++i) {
				if (i == gui::TAB_QUEUE)
					header("Render");
				if (i == gui::TAB_BLUR)
					header("Settings");
				if (i == gui::TAB_APP)
					header("Application");

				custom::Tab(tab_names[i], &shown_tab, i);
			}
		}
		ImGui::EndChild();
		ImGui::PopStyleVar();

		// Seitenwechsel-Animation
		if (page_is_changing && page_offset > 890.f) {
			page_offset = -900.f;
			page_is_changing = false;
			shown_tab = wanted_idx;
			gui::current_tab = shown_tab;
		}
		page_offset = ImLerp(page_offset, page_is_changing ? 900.f : 0.f, ImGui::GetIO().DeltaTime * 12.f);
	}

	void draw_top_bar() {
		ImDrawList* dl = ImGui::GetBackgroundDrawList();
		const ImVec2 pos = ImGui::GetWindowPos();

		dl->AddRectFilled(pos, pos + ImVec2(CLIENT_W, 70), ImGui::GetColorU32(c::child::background));

		ImGui::PushFont(font::bold_font);
		dl->AddText(pos + ImVec2(24, 17), c::main_color, ICON_FILM_FILL);
		dl->AddText(pos + ImVec2(66, 20), c::label::active, "blur");
		ImGui::PopFont();

		ImGui::PushFont(font::esp_font);
		dl->AddText(pos + ImVec2(130, 27), c::label::normal, std::format("v{}", BLUR_VERSION).c_str());

		// Status rechts
		std::string status = "Idle";
		if (!gui::initialised) {
			status = "Starting...";
		}
		else if (!gui::initialisation_res) {
			status = "Failed to initialise";
		}
		else {
			rendering.lock();
			if (auto current = rendering.get_current_render()) {
				const auto st = (*current)->get_status();
				if (st.init_frames && st.total_frames > 0)
					status = std::format("Rendering {:.0f}%", 100.f * static_cast<float>(st.current_frame) / static_cast<float>(st.total_frames));
				else
					status = "Rendering...";
			}
			rendering.unlock();
		}
		ImGui::PopFont();

		// Config-Buttons
		float x = CLIENT_W - 20.f;
		if (gui::state::loaded) {
			const float bw = 96.f;
			const float gap = 8.f;

			ImGui::PushFont(font::esp_font);

			auto place = [&](const char* label, auto&& fn) {
				x -= bw;
				ImGui::SetCursorPos(ImVec2(x, 16.f));
				if (custom::Button(label, ImVec2(bw, 38)))
					fn();
				x -= gap;
			};

			if (gui::state::not_default())
				place("Defaults", [] { gui::state::restore_defaults(); });
			if (gui::state::changed()) {
				place("Reset", [] { gui::state::reset_changes(); });
				place("Save", [] {
					gui::state::save();
					gui::toasts::add("Saved config", gui::toasts::Type::SUCCESS, {}, std::chrono::duration<float>(2.f));
				});
			}

			ImGui::PopFont();
		}

		ImGui::PushFont(font::esp_font);
		const float status_w = ImGui::CalcTextSize(status.c_str()).x;
		dl->AddText(ImVec2(pos.x + x - status_w - 12.f, pos.y + 27), c::label::normal, status.c_str());
		ImGui::PopFont();
	}

	void draw_frame() {
		const ImGuiIO& io = ImGui::GetIO();

		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(io.DisplaySize);

		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
		ImGui::Begin(
			"blur main",
			nullptr,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
				ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
				ImGuiWindowFlags_NoBringToFrontOnFocus
		);
		ImGui::PopStyleVar();

		c::anim::speed = io.DeltaTime * 14.f;
		c::second_color = utils::GetDarkColor(c::main_color);

		ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, c::window_bg_color);

		gui::state::ensure_loaded();

		draw_top_bar();
		draw_tabs();

		switch (shown_tab) {
			case gui::TAB_QUEUE: gui::pages::queue(); break;
			case gui::TAB_PREVIEW: gui::pages::preview(); break;
			case gui::TAB_BLUR: gui::pages::blur(); break;
			case gui::TAB_INTERPOLATION: gui::pages::interpolation(); break;
			case gui::TAB_OUTPUT: gui::pages::output(); break;
			case gui::TAB_EFFECTS: gui::pages::effects(); break;
			case gui::TAB_ADVANCED: gui::pages::advanced(); break;
			case gui::TAB_APP: gui::pages::app(); break;
			default: break;
		}

		gui::toasts::render();

		ImGui::End();
	}
}

bool gui::is_window_focused() {
	return hwnd && GetForegroundWindow() == hwnd;
}

void gui::focus_window() {
	if (!hwnd)
		return;

	if (IsIconic(hwnd))
		ShowWindow(hwnd, SW_RESTORE);
	SetForegroundWindow(hwnd);
}

void gui::request_tab(Tab tab) {
	page_is_changing = true;
	wanted_idx = tab;
}

int gui::run() {
	// DPI-unaware: Windows skaliert das fest layoutete UI selbst
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

	HINSTANCE instance = GetModuleHandleW(nullptr);

	HICON icon = LoadIconW(instance, MAKEINTRESOURCEW(0));
	if (!icon)
		icon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));

	WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, wnd_proc, 0L, 0L, instance, icon, LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)), nullptr, nullptr, L"BlurLianFlow", icon };
	RegisterClassExW(&wc);

	const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT rect = { 0, 0, CLIENT_W, CLIENT_H };
	AdjustWindowRect(&rect, style, FALSE);

	hwnd = CreateWindowExW(
		WS_EX_ACCEPTFILES, wc.lpszClassName, L"blur", style, CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
		nullptr, nullptr, instance, nullptr
	);

	if (!hwnd) {
		UnregisterClassW(wc.lpszClassName, instance);
		return 1;
	}

	BOOL dark = TRUE;
	DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

	if (!create_device(hwnd)) {
		cleanup_device();
		UnregisterClassW(wc.lpszClassName, instance);
		MessageBoxW(nullptr, L"Failed to create a Direct3D 11 device.", L"blur", MB_ICONERROR);
		return 1;
	}

	ShowWindow(hwnd, SW_SHOWDEFAULT);
	UpdateWindow(hwnd);
	DragAcceptFiles(hwnd, TRUE);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr; // keine imgui.ini neben der exe
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

	setup_fonts();
	setup_style();

	ImGui_ImplWin32_Init(hwnd);
	ImGui_ImplDX11_Init(d3d_device, d3d_context);

	desktop_notification::initialise(APPLICATION_NAME);

	const float clear_color[4] = { 0.f, 0.f, 0.f, 1.f };

	bool done = false;
	while (!done) {
		MSG msg;
		while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
			if (msg.message == WM_QUIT)
				done = true;
		}
		if (done)
			break;

		if (IsIconic(hwnd)) {
			Sleep(50);
			continue;
		}

		if (resize_w != 0 && resize_h != 0) {
			cleanup_render_target();
			swap_chain->ResizeBuffers(0, resize_w, resize_h, DXGI_FORMAT_UNKNOWN, 0);
			resize_w = resize_h = 0;
			create_render_target();
		}

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		draw_frame();

		ImGui::Render();
		d3d_context->OMSetRenderTargets(1, &render_target, nullptr);
		d3d_context->ClearRenderTargetView(render_target, clear_color);
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

		swap_chain->Present(1, 0);
	}

	pages::shutdown();
	desktop_notification::cleanup();

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	cleanup_device();
	DestroyWindow(hwnd);
	UnregisterClassW(wc.lpszClassName, instance);

	return 0;
}
