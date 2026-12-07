// SpriteSkins - replacement images of HUD sprites, per game mode (pure C++17, no Windows code).
//
// A skinned element uses an image file of the game's Resources folder instead of its atlas frame.
// Normal and Duel are separate settings: replacing a sprite in Duels never changes it in the normal
// game modes, and the other way round.
//
// The choice is not a runtime option: DebugTool.exe writes it into the HUDSKINS:BEGIN ... HUDSKINS:END
// block of HudLayer.cpp as plain code (a function with one `case` per replaced sprite), exactly like it
// writes the HUDLAYOUT and HUDBARS blocks. Without any replacement the function returns nullptr and the
// game keeps its own images.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "HudModel.h"

namespace hud
{

class SpriteSkins
{
public:
	static const char *kBeginMarker; // "// HUDSKINS:BEGIN"
	static const char *kEndMarker;   // "// HUDSKINS:END"

	SpriteSkins();

	// Image of an element in a game mode, relative to the Resources folder, '/' separated.
	// Empty: the element keeps the game's own image. "@name": a frame of a game atlas, see isFrame().
	const std::string &image(int elem, Mode m) const { static const std::string none; return elem >= 0 && elem < (int)img_.size() ? img_[elem][(int)m] : none; }
	bool has(int elem, Mode m) const { return elem >= 0 && elem < (int)img_.size() && !img_[elem][(int)m].empty(); }

	// Only for catalog elements that are skinnable and exist in that mode; returns false otherwise.
	bool set(int elem, Mode m, const std::string &relPath);
	void clear(int elem, Mode m);
	bool isDefault() const; // nothing replaced

	bool operator==(const SpriteSkins &o) const { return img_ == o.img_; }
	bool operator!=(const SpriteSkins &o) const { return !(*this == o); }

	// Every image file in use (atlas frames are not files), sorted, without duplicates.
	std::vector<std::string> usedImages() const;

	// The complete block, BEGIN marker line to END marker line (no trailing newline).
	std::string generate(const std::string &eol) const;

	// Reads the replacements back out of the text of HudLayer.cpp. False when the markers are missing.
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);

	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

	// File name safe to put in the generated code: letters, digits, '.', '_' and '-' only.
	static std::string sanitizeFileName(const std::string &name);
	// A path the generated code can carry: sanitized segments separated by '/', no "..", not absolute.
	static bool validRelPath(const std::string &path);
	// An entry that starts with '@' is the name of a frame of a plist the game loads ("@status_bar.png"),
	// anything else is an image file.
	static bool isFrame(const std::string &image) { return !image.empty() && image[0] == '@'; }

private:
	std::vector<std::array<std::string, 2>> img_; // [elem][mode]
};

} // namespace hud
