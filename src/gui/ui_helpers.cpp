#include "ui_helpers.h"

namespace {
	int input_text_resize_cb(ImGuiInputTextCallbackData* data) {
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
			auto* str = static_cast<std::string*>(data->UserData);
			str->resize(data->BufTextLen);
			data->Buf = str->data();
		}
		return 0;
	}
}

void gui::ui::begin_page() {
	ImGui::SetCursorPos(ImVec2(CONTENT_X, CONTENT_Y + page_offset));
}

void gui::ui::begin_card(const char* title, float width, float height) {
	custom::Child(title, ImVec2(width, height), true);
}

void gui::ui::end_card() {
	custom::EndChild();
}

bool gui::ui::dropdown(const char* label, std::string& value, const std::vector<std::string>& options) {
	std::vector<std::string> items = options;

	int index = -1;
	for (size_t i = 0; i < items.size(); ++i) {
		if (items[i] == value) {
			index = static_cast<int>(i);
			break;
		}
	}

	if (index < 0) { // aktueller Wert ist nicht in der Liste (z.B. aus Config) -> trotzdem anzeigen
		items.push_back(value);
		index = static_cast<int>(items.size()) - 1;
	}

	const int old_index = index;

	custom::Combo(
		label,
		&index,
		[](void* data, int i) -> const char* {
			return static_cast<std::vector<std::string>*>(data)->at(static_cast<size_t>(i)).c_str();
		},
		&items,
		static_cast<int>(items.size())
	);

	if (index != old_index && index >= 0 && index < static_cast<int>(items.size())) {
		value = items[static_cast<size_t>(index)];
		return true;
	}

	return false;
}

bool gui::ui::text_input(const char* id, const char* label, std::string& value) {
	ImGui::PushID(id);

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(18, 6));
	ImGui::PushStyleColor(ImGuiCol_Text, c::label::normal.Value);
	ImGui::TextUnformatted(label);
	ImGui::PopStyleColor();

	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, 7));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, c::elements::rounding);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, c::background_color.Value);
	ImGui::PushStyleColor(ImGuiCol_Text, c::label::active.Value);

	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
	const bool changed = ImGui::InputText(
		"##input", value.data(), value.capacity() + 1, ImGuiInputTextFlags_CallbackResize, input_text_resize_cb, &value
	);

	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(3);
	ImGui::PopID();

	return changed;
}

void gui::ui::section(const char* title) {
	ImGui::PushFont(font::regular_m);
	ImGui::PushStyleColor(ImGuiCol_Text, c::main_color.Value);
	ImGui::TextUnformatted(title);
	ImGui::PopStyleColor();
	ImGui::PopFont();
}

void gui::ui::hint(const std::string& text) {
	ImGui::PushFont(font::esp_font);
	ImGui::PushStyleColor(ImGuiCol_Text, utils::GetColorWithAlpha(c::label::normal, 0.8f).Value);
	ImGui::PushTextWrapPos(0.f);
	ImGui::TextUnformatted(text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
	ImGui::PopFont();
}

void gui::ui::note(const std::string& text, ImColor color) {
	ImGui::PushFont(font::esp_font);
	ImGui::PushStyleColor(ImGuiCol_Text, color.Value);
	ImGui::PushTextWrapPos(0.f);
	ImGui::TextUnformatted(text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
	ImGui::PopFont();
}

void gui::ui::progress_bar(float width, float height, float fraction) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	const ImVec2 p1 = p0 + ImVec2(width, height);

	dl->AddRectFilled(p0, p1, ImGui::GetColorU32(c::elements::background), height * 0.5f);

	fraction = std::clamp(fraction, 0.f, 1.f);
	if (fraction > 0.001f) {
		const ImVec2 fill_max = p0 + ImVec2(std::max(height, width * fraction), height);
		const int v0 = dl->VtxBuffer.Size;
		dl->AddRectFilled(p0, fill_max, ImGui::GetColorU32(c::main_color.Value), height * 0.5f);
		ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, p0, fill_max, c::second_color, c::main_color);
	}

	ImGui::Dummy(ImVec2(width, height));
}

void gui::ui::weighting_graph(ImVec2 size, const std::vector<double>& weights) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	const ImVec2 p1 = p0 + size;

	dl->AddRectFilled(p0, p1, ImGui::GetColorU32(c::elements::background), c::elements::rounding);
	ImGui::Dummy(size);

	if (weights.empty())
		return;

	const double max_weight = *std::max_element(weights.begin(), weights.end());
	if (max_weight <= 0.0)
		return;

	const float pad = 10.f;
	const float inner_w = size.x - pad * 2;
	const float inner_h = size.y - pad * 2;

	const int columns = std::max(1, std::min(static_cast<int>(weights.size()), static_cast<int>(inner_w / 3.f)));
	const float col_w = inner_w / static_cast<float>(columns);

	for (int i = 0; i < columns; ++i) {
		const size_t from = static_cast<size_t>(i) * weights.size() / static_cast<size_t>(columns);
		size_t to = static_cast<size_t>(i + 1) * weights.size() / static_cast<size_t>(columns);
		to = std::max(to, from + 1);

		double sum = 0.0;
		for (size_t j = from; j < to && j < weights.size(); ++j)
			sum += weights[j];
		const double avg = sum / static_cast<double>(to - from);

		const float h = std::max(1.f, static_cast<float>(avg / max_weight) * inner_h);
		const float x = p0.x + pad + col_w * static_cast<float>(i);
		const float gap = col_w > 4.f ? 1.f : 0.f;

		dl->AddRectFilled(
			ImVec2(x, p1.y - pad - h), ImVec2(x + col_w - gap, p1.y - pad), ImGui::GetColorU32(c::main_color.Value), 1.5f
		);
	}
}
