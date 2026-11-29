#include "desktop_notification.h"

#include "common/blur.h"
#include "gui/gui.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.ApplicationModel.h>

using namespace winrt;
using namespace Windows::UI::Notifications;
using namespace Windows::Data::Xml::Dom;

namespace {
	std::string g_app_name;
	desktop_notification::ClickCallback g_click_callback;
	bool g_initialised = false;
}

bool desktop_notification::initialise(const std::string& app_name) {
	if (g_initialised)
		return true;

	g_app_name = app_name;
	g_initialised = true;
	return true;
}

bool desktop_notification::show(const std::string& title, const std::string& message, ClickCallback on_click) {
	// keine Benachrichtigung, wenn das Fenster gerade im Fokus ist
	if (gui::is_window_focused())
		return false;

	if (!g_initialised)
		initialise(APPLICATION_NAME);

	g_click_callback = on_click;

	try {
		auto toast_xml = ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);

		auto text_elements = toast_xml.GetElementsByTagName(L"text");
		text_elements.Item(0).AppendChild(toast_xml.CreateTextNode(winrt::to_hstring(title)));
		text_elements.Item(1).AppendChild(toast_xml.CreateTextNode(winrt::to_hstring(message)));

		auto toast = ToastNotification(toast_xml);

		if (on_click) {
			toast.Activated([](ToastNotification const&, auto const&) {
				gui::focus_window();

				if (g_click_callback)
					g_click_callback();
			});
		}

		ToastNotificationManager::CreateToastNotifier(winrt::to_hstring(g_app_name)).Show(toast);
		return true;
	}
	catch (...) {
		return false;
	}
}

bool desktop_notification::is_supported() {
	return true;
}

bool desktop_notification::has_permission() {
	return true;
}

void desktop_notification::cleanup() {
	if (!g_initialised)
		return;

	g_initialised = false;
}
