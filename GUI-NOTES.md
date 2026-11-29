# Neues GUI (ImGui "LianFlow", Win32 + DirectX 11)

- Backend unverändert: `src/common`, `src/cli`, `src/vapoursynth`, `tests`, `ci`, `installer`.
- Altes SDL/OpenGL-GUI entfernt, neues GUI in `src/gui/`, ImGui-Fork + Widgets in `dependencies/lianflow/`.
- GUI ist Windows-only; auf Linux/macOS werden nur CLI + Tests gebaut.
- Build wie bisher: `cmake --preset win-release` (vcpkg), Ergebnis `bin/Release/blur-gui.exe`.
- Tabs: Queue, Preview, Blur, Interpolation, Output, Effects, Advanced, App.
