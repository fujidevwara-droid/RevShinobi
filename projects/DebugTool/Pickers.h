// Pickers - the two "choose an image" dialogs of the Select screen editor (the HUD editor has its own copies):
// an image file, and a frame of a plist the game loads (filter box, list, preview).
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <filesystem>
#include <map>
#include <string>

#include "Assets.h"

namespace pickers
{

// Modal window listing every frame of the loaded atlases (UI first). GDI+ must be running.
bool pickFrame(HWND owner, const hud::Atlases &atlases, std::string &frameName);

// Open file dialog for an image (png / jpg / bmp / gif), checked to be readable as an image.
bool pickImageFile(HWND owner, const std::filesystem::path &startDir, std::filesystem::path &file);

// The path (relative to the Resources folder, '/' separated) a picked file is used under. A file inside Resources
// is used where it is; any other file is to be copied to Resources/HudSkins/ (needsCopy), under a safe, unused
// name. `pending` holds the files already picked but not copied yet (relative path -> source file).
bool relPathFor(const std::filesystem::path &file, const std::filesystem::path &resDir,
				const std::map<std::string, std::filesystem::path> &pending, std::string &rel, bool &needsCopy);

} // namespace pickers
