// Assets - sprite atlases (.plist) and bitmap fonts (.fnt) of NarutoSenki, read the way the
// game's engine reads them. Pure C++17 (tinyxml2), no Windows code.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace hud
{

struct Frame
{
	std::string name;
	int atlas = -1;       // index into Atlases::image()
	float x = 0, y = 0;   // trimmed rectangle in the atlas, as the sprite looks (not rotated)
	float w = 0, h = 0;
	bool rotated = false; // stored rotated by 90 degrees (a w x h sprite takes h x w in the atlas)
	float offX = 0;       // trimmed image centre relative to the source centre, Y up
	float offY = 0;
	float srcW = 0;       // content size of the sprite node (untrimmed size)
	float srcH = 0;
};

class Atlases
{
public:
	// Loads the plists of the resource directory. UI, Map and Report come first because the
	// HUD uses them; for a name present in several atlases the first one loaded wins, as
	// in the engine's sprite frame cache.
	bool load(const std::filesystem::path &resourceDir, std::string &error);

	const Frame *find(const std::string &name) const;
	// "a.png|b.png": the first alternative that exists.
	const Frame *findAny(const std::string &alternatives) const;
	const std::filesystem::path &image(int atlas) const { return images_[atlas]; }
	// Characters that have an avatar, skill icons and a report icon, sorted.
	std::vector<std::string> characters() const;
	size_t frameCount() const { return frames_.size(); }
	// Every frame, atlas by atlas (UI first), then by name.
	std::vector<const Frame *> allFrames() const;
	// Name of the plist an atlas came from, e.g. "UI".
	std::string atlasName(int atlas) const { return images_[atlas].stem().string(); }

private:
	bool loadPlist(const std::filesystem::path &plist, std::string &error);

	std::vector<std::filesystem::path> images_;
	std::map<std::string, Frame> frames_;
};

struct BmGlyph
{
	int x = 0, y = 0, w = 0, h = 0;
	int xoff = 0, yoff = 0, xadvance = 0;
};

class BmFont
{
public:
	bool load(const std::filesystem::path &fntFile);

	const std::filesystem::path &image() const { return image_; }
	int lineHeight() const { return lineHeight_; }
	const BmGlyph *glyph(int code) const;
	// Width of the text in font pixels (sum of advances).
	float textWidth(const std::string &text) const;

private:
	std::filesystem::path image_;
	int lineHeight_ = 0;
	std::map<int, BmGlyph> glyphs_;
};

std::string readTextFile(const std::filesystem::path &path, bool *ok = nullptr);

} // namespace hud
