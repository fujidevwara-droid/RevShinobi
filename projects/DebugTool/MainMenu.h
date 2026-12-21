// MainMenu - the start screen of DebugTool.exe: one big button per editor.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace mainmenu
{

enum class Choice
{
	None,
	Hud,    // HUD editor (HudLayer.cpp)
	Select, // Select screen editor (SelectLayer.lua)
	GameOver, // Game over screen editor (GameOver.cpp)
	Story,  // Story screen editor (StoryLayer.lua)
};

void init(HWND hwnd);
void shutdown();

// Offer every message of the main window while the menu is showing. Returns true when handled; `chosen`
// is set (not None) when the user picked an editor.
bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result, Choice &chosen);

} // namespace mainmenu
