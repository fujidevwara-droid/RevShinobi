// SelectEditor - the Select screen editor of DebugTool.exe: a preview of SelectLayer.lua's character
// select screen and the settings of its button grid (columns, rows per page, paddings), kept per game
// mode (Normal, Duels, 1 vs 1) and written into SelectLayer.lua as plain Lua code.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <filesystem>

namespace selecteditor
{

// startPath: SelectLayer.lua, or any folder / file inside the repository; empty: look next to the exe.
bool init(HWND hwnd, const std::filesystem::path &startPath);
void shutdown();
bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result);

// "Back to main menu" (button in the top bar): asks about unsaved changes, then calls the handler. The
// handler should only post a message; it must not call shutdown() from inside the editor's own code.
void setBackToMenuHandler(void (*handler)());

} // namespace selecteditor
