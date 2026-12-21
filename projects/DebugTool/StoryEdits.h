// StoryEdits - the model of the Story screen editor (pure C++17, no Windows code).
//
// The story screen is StoryLayer.lua. Unlike the select screen it has a single layout (no game modes), so the editor keeps:
//
//  * for the parts of the screen StoryLayer:init() builds (background, menu bars, title, label, return button): a move
//    (dx, dy), a z order and a replacement image;
//  * sprites added in the editor (an image file or a frame of a plist the game loads), with their anchor, position,
//    scale, z order and flips.
//
// DebugTool.exe writes all of it into the STORYEDIT:BEGIN ... STORYEDIT:END block of StoryLayer.lua as three plain
// Lua methods: StoryLayer:skin(id, default) (the image), StoryLayer:adjust(id, node, z) (move and z order) and
// StoryLayer:addCustomSprites(). init() calls them where it creates the parts; with an empty block they return the
// original values and add nothing.
//
// An image is "#frame_name.png" (a frame of a plist the game has loaded, the way display.newSprite writes it) or the
// path of an image file relative to the Resources folder.
#pragma once

#include <string>
#include <vector>

#include "HudModel.h"

namespace story
{

struct PartDef
{
	const char *id;    // used in the Lua code
	const char *title; // shown in the editor
	const char *image; // the original image ("" when the part has none)
	int z;             // the original z order
	bool skinnable;    // the image can be replaced
};

const std::vector<PartDef> &parts();
int partIndex(const std::string &id); // -1 when unknown

struct PartEdit
{
	float dx = 0, dy = 0; // Cocos: y up
	bool hasZ = false;
	int z = 0;
	std::string image; // empty: the original

	bool isDefault() const { return dx == 0 && dy == 0 && !hasZ && image.empty(); }
	bool operator==(const PartEdit &o) const { return dx == o.dx && dy == o.dy && hasZ == o.hasZ && z == o.z && image == o.image; }
};

struct CustomSprite
{
	std::string id;    // "Custom1"
	std::string name;  // letters, digits, '_' and '-'
	std::string image; // see the top of the file
	hud::Anchor anchor = hud::Anchor::MiddleCenter; // the point of the screen x / y are measured from
	float x = 0, y = 0;                              // position of the sprite's centre, Cocos: y up
	float scale = 1;
	int z = 100;
	bool flipX = false, flipY = false;

	bool operator==(const CustomSprite &o) const
	{
		return id == o.id && name == o.name && image == o.image && anchor == o.anchor && x == o.x && y == o.y &&
			   scale == o.scale && z == o.z && flipX == o.flipX && flipY == o.flipY;
	}
};

// "#frame.png" or a relative image path the generated code can carry.
bool validImage(const std::string &image);
inline bool isFrameImage(const std::string &image) { return !image.empty() && image[0] == '#'; }

std::string detectEol(const std::string &text);

class EditSet
{
public:
	static const char *kBeginMarker; // "-- STORYEDIT:BEGIN"
	static const char *kEndMarker;   // "-- STORYEDIT:END"

	EditSet();

	// --- the parts ---
	const PartEdit &part(int p) const { return e_[p]; }
	int effectiveZ(int p) const;
	void setOffset(int p, float dx, float dy);
	void setZ(int p, int z); // the original z clears the override
	bool setImage(int p, const std::string &image);
	void resetPart(int p) { e_[p] = PartEdit(); }

	// --- custom sprites ---
	int customCount() const { return (int)custom_.size(); }
	const CustomSprite &custom(int i) const { return custom_[i]; }
	int addCustom(CustomSprite c); // the id is assigned here; returns the index
	void setCustom(int i, const CustomSprite &c);
	void removeCustom(int i) { custom_.erase(custom_.begin() + i); }

	bool isDefault() const;
	bool operator==(const EditSet &o) const { return e_ == o.e_ && custom_ == o.custom_; }

	// Image files (not atlas frames) in use, sorted, without duplicates.
	std::vector<std::string> usedFiles() const;

	// The block, BEGIN marker line to END marker line (no trailing newline); module level of StoryLayer.lua.
	std::string generate(const std::string &eol) const;
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

private:
	std::vector<PartEdit> e_;
	std::vector<CustomSprite> custom_;
};

} // namespace story
