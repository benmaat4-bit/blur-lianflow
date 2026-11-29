#include "toasts.h"
#include "icons.h"

#include <imgui_settings.h>

namespace {
	struct Toast {
		std::string id;
		std::optional<std::chrono::steady_clock::time_point> end_time;
		std::string text;
		gui::toasts::Type type;
		std::optional<gui::toasts::ClickFn> on_click;
		bool closable = true;
		bool closing = false;

		// nur GUI-Thread
		float appear = 0.f;
	};

	std::vector<Toast> queue;
	std::mutex queue_mutex;

	constexpr float TOAST_WIDTH = 340.f;
	constexpr float TOAST_PAD = 14.f;
	constexpr float TOAST_GAP = 10.f;
	constexpr float SCREEN_MARGIN = 20.f;
}

void gui::toasts::add(
	const std::string& id,
	const std::string& text,
	Type type,
	const std::optional<ClickFn>& on_click,
	std::optional<std::chrono::duration<float>> duration,
	bool closable
) {
	std::lock_guard lock(queue_mutex);

	Toast toast{
		.id = id,
		.end_time = duration ? std::optional(
								   std::chrono::steady_clock::now() +
								   std::chrono::duration_cast<std::chrono::steady_clock::duration>(*duration)
							   )
							 : std::nullopt,
		.text = text,
		.type = type,
		.on_click = on_click,
		.closable = closable,
	};

	for (auto& existing : queue) {
		if (existing.id == id) {
			toast.appear = existing.appear; // kein erneutes Einblenden bei Updates (z.B. Update-Fortschritt)
			existing = std::move(toast);
			return;
		}
	}

	queue.push_back(std::move(toast));
}

void gui::toasts::add(
	const std::string& text,
	Type type,
	const std::optional<ClickFn>& on_click,
	std::optional<std::chrono::duration<float>> duration,
	bool closable
) {
	static std::atomic<uint32_t> next_id = 0;
	add(std::format("toast {}", next_id++), text, type, on_click, duration, closable);
}

void gui::toasts::close(const std::string& id) {
	std::lock_guard lock(queue_mutex);

	for (auto& toast : queue) {
		if (toast.id == id) {
			toast.closing = true;
			break;
		}
	}
}

void gui::toasts::render() {
	// Callbacks außerhalb des Locks ausführen (sie rufen add/close auf)
	std::vector<std::pair<std::function<void(const std::string&)>, std::string>> to_call;

	{
		std::lock_guard lock(queue_mutex);

		const ImGuiIO& io = ImGui::GetIO();
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const auto now = std::chrono::steady_clock::now();

		float y = io.DisplaySize.y - SCREEN_MARGIN;

		for (auto it = queue.begin(); it != queue.end();) {
			if ((it->end_time && now > *it->end_time) || it->closing) {
				it = queue.erase(it);
				continue;
			}

			Toast& toast = *it;
			toast.appear = ImLerp(toast.appear, 1.f, std::min(1.f, io.DeltaTime * 10.f));

			const float text_w = TOAST_WIDTH - TOAST_PAD * 2 - 28.f - (toast.closable ? 22.f : 0.f);
			const ImVec2 text_size = ImGui::CalcTextSize(toast.text.c_str(), nullptr, false, text_w);
			const float h = std::max(text_size.y, 22.f) + TOAST_PAD * 2;

			const float slide = (1.f - toast.appear) * 40.f;
			const ImVec2 max(io.DisplaySize.x - SCREEN_MARGIN + slide, y);
			const ImVec2 min(max.x - TOAST_WIDTH, y - h);
			y -= h + TOAST_GAP;

			ImColor accent = c::main_color;
			const char* icon = ICON_INFORMATION_FILL;
			switch (toast.type) {
				case gui::toasts::Type::SUCCESS:
					accent = ImColor(110, 214, 140);
					icon = ICON_CHECK_CIRCLE_FILL;
					break;
				case gui::toasts::Type::FAILURE:
					accent = ImColor(255, 100, 100);
					icon = ICON_ALERT_FILL;
					break;
				default:
					break;
			}

			const float a = toast.appear;
			dl->AddRectFilled(min, max, ImColor(24, 24, 28, int(245 * a)), 8.f);
			dl->AddRect(min, max, utils::GetColorWithAlpha(accent, 0.35f * a), 8.f);
			dl->AddRectFilled(min + ImVec2(0, 8), ImVec2(min.x + 3, max.y - 8), utils::GetColorWithAlpha(accent, a));

			dl->AddText(min + ImVec2(TOAST_PAD + 4, TOAST_PAD), utils::GetColorWithAlpha(accent, a), icon);
			dl->AddText(
				ImGui::GetFont(),
				ImGui::GetFontSize(),
				min + ImVec2(TOAST_PAD + 32, TOAST_PAD),
				utils::GetColorWithAlpha(c::label::active, a),
				toast.text.c_str(),
				nullptr,
				text_w
			);

			ImVec2 close_min(max.x - 30, min.y);
			if (toast.closable) {
				dl->AddText(
					ImVec2(max.x - TOAST_PAD - 14, min.y + TOAST_PAD),
					utils::GetColorWithAlpha(c::label::normal, a),
					ICON_CLOSE_LINE
				);
			}

			if (a > 0.9f && ImGui::IsMouseHoveringRect(min, max, false) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				const bool on_close_button = toast.closable && ImGui::IsMouseHoveringRect(close_min, max, false);

				if (on_close_button) {
					toast.closing = true;
				}
				else if (toast.on_click) {
					to_call.emplace_back(*toast.on_click, toast.id);
				}
				else if (toast.closable) {
					toast.closing = true;
				}
			}

			++it;
		}
	}

	for (auto& [fn, id] : to_call) {
		fn(id);
	}
}
