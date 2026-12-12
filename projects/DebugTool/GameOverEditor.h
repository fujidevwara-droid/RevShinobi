// GameOverEditor - the game over screen editor of DebugTool.exe: a preview of the result screen GameOver.cpp
// builds (title, result window, list panel, time and coin boxes, rank, buttons ...), where every part can be
// moved, scaled, re-ordered and given another image per game mode (Normal, Duels, Arcade). The result is written
// into the GAMEOVERLAYOUT block of GameOver.cpp, which the game reads where it builds each part.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <filesystem>

namespace gameovereditor
{

// startPath: GameOver.cpp, or any folder / file inside the repository; empty: look next to the exe.
bool init(HWND hwnd, const std::filesystem::path &startPath);
void shutdown();
bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result);

// "Main menu" (button in the top bar): asks about unsaved changes, then calls the handler. The handler should
// only post a message; it must not call shutdown() from inside the editor's own code.
void setBackToMenuHandler(void (*handler)());

} // namespace gameovereditor
