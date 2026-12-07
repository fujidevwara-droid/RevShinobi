// Editor - the HUD layout editor hosted by DebugTool.exe (GDI+ and plain Win32).
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <filesystem>

namespace editor
{

// Call once after the main window exists. startPath may be empty or point to HudLayer.cpp
// (or to a folder inside the repository).
bool init(HWND hwnd, const std::filesystem::path &startPath);
void shutdown();

// The editor's Layout menu has "Back to main menu": it asks about unsaved changes, then calls this handler.
// The handler should only post a message; it must not call shutdown() from inside the editor's own code.
void setBackToMenuHandler(void (*handler)());

// Offer every message of the main window to the editor first. Returns true when the
// message was handled (result is then the value to return from the window procedure).
bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result);

} // namespace editor
