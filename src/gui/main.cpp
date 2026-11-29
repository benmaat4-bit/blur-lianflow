#include "gui.h"
#include "tasks.h"

#include <shellapi.h>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
	// Kommandozeile als UTF-16 holen (Dateipfade mit Sonderzeichen)
	std::vector<std::filesystem::path> arguments;

	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (argv) {
		for (int i = 1; i < argc; ++i)
			arguments.emplace_back(argv[i]);
		LocalFree(argv);
	}

	std::thread(tasks::run, arguments).detach();

	return gui::run();
}
