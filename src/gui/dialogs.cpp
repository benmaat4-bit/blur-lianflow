#include "dialogs.h"
#include "gui.h"

#include <shobjidl.h>

namespace {
	constexpr const wchar_t* VIDEO_EXTENSIONS =
		L"webm;mkv;flv;vob;ogv;ogg;rrc;gifv;mng;mov;avi;qt;wmv;yuv;rm;rmvb;asf;amv;mp4;m4p;m4v;mpg;mp2;mpeg;mpe;"
		L"mpv;svi;3gp;3g2;mxf;roq;nsv;f4v;f4p;f4a;f4b;mod;ts;m2ts;mts;divx;bik;wtv;drc";

	std::wstring build_filter_pattern() {
		std::wstring pattern;
		std::wstring ext;
		for (const wchar_t* p = VIDEO_EXTENSIONS;; ++p) {
			if (*p == L';' || *p == L'\0') {
				if (!ext.empty()) {
					if (!pattern.empty())
						pattern += L';';
					pattern += L"*." + ext;
					ext.clear();
				}
				if (*p == L'\0')
					break;
			}
			else {
				ext += *p;
			}
		}
		return pattern;
	}
}

void gui::dialogs::open_video_files(std::function<void(std::vector<std::filesystem::path>)> callback, bool multiple) {
	std::thread([callback = std::move(callback), multiple] {
		std::vector<std::filesystem::path> paths;

		const HRESULT co_res = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

		{
			Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
			if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog)))) {
				DWORD options = 0;
				dialog->GetOptions(&options);
				options |= FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST;
				if (multiple)
					options |= FOS_ALLOWMULTISELECT;
				dialog->SetOptions(options);

				const std::wstring pattern = build_filter_pattern();
				const COMDLG_FILTERSPEC filters[] = {
					{ L"Video files", pattern.c_str() },
					{ L"All files", L"*.*" },
				};
				dialog->SetFileTypes(2, filters);

				if (SUCCEEDED(dialog->Show(gui::hwnd))) {
					Microsoft::WRL::ComPtr<IShellItemArray> results;
					if (SUCCEEDED(dialog->GetResults(&results))) {
						DWORD count = 0;
						results->GetCount(&count);

						for (DWORD i = 0; i < count; ++i) {
							Microsoft::WRL::ComPtr<IShellItem> item;
							if (FAILED(results->GetItemAt(i, &item)))
								continue;

							PWSTR path = nullptr;
							if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
								paths.emplace_back(path);
								CoTaskMemFree(path);
							}
						}
					}
				}
			}
		}

		if (SUCCEEDED(co_res))
			CoUninitialize();

		if (!paths.empty())
			callback(paths);
	}).detach();
}

void gui::dialogs::open_path(const std::filesystem::path& path) {
	ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
