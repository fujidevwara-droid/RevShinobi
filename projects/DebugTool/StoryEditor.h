// StoryEditor - the Story screen editor of DebugTool.exe: a preview of StoryLayer.lua's screen (background, menu bars,
// title, label, return button) where every part can be moved, re-ordered and given another image (an image file or a
// frame of a plist the game loads), and where more sprites can be added. The result is written into the
// STORYEDIT:BEGIN ... STORYEDIT:END block of StoryLayer.lua as plain Lua.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <filesystem>

namespace storyeditor
{

// startPath: StoryLayer.lua, or any folder / file inside the repository; empty: look next to the exe.
bool init(HWND hwnd, const std::filesystem::path &startPath);
void shutdown();
bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result);

// "Main menu" (button in the top bar): asks about unsaved changes, then calls the handler. The handler should only
// post a message; it must not call shutdown() from inside the editor's own code.
void setBackToMenuHandler(void (*handler)());

} // namespace storyeditor
