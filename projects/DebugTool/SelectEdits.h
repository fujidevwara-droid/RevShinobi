// SelectEdits - what the Select screen editor changes besides the button grid (pure C++17, no Windows code):
//
//  * for the parts of the screen SelectLayer.lua builds once (gold bars, clouds, title, buttons ...): a move
//    (dx, dy), a z order and a replacement image, each kept per game mode (Normal, Duels, 1 vs 1);
//  * sprites added in the editor (an image file or a frame of a plist the game loads), with their anchor,
//    position, scale, z order, flips and the game modes they are shown in.
//
// DebugTool.exe writes all of it into the SELECTEDIT:BEGIN ... SELECTEDIT:END block of SelectLayer.lua as three
// plain Lua methods: SelectLayer:skin(id, default) (the image), SelectLayer:adjust(id, node, z) (move and
// z order) and SelectLayer:addCustomSprites(). The original code calls them where it creates the parts; with an
// empty block they return the original values and add nothing.
//
// An image is "#frame_name.png" (a frame of a plist the game has loaded, the way display.newSprite writes it)
// or the path of an image file relative to the Resources folder.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "HudModel.h"
#include "SelectModel.h"

namespace sel
{

struct PartDef
{
	const char *id;     // used in the Lua code
	const char *title;  // shown in the editor
	const char *image;  // the original image ("" when the part has none or it is not replaceable)
	int z;              // the original z order
	bool movable;       // dx / dy can be edited
	bool skinnable;     // the image can be replaced
	bool zEditable;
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
	std::array<bool, kModeCount> inMode = { true, true, true };
	hud::Anchor anchor = hud::Anchor::MiddleCenter; // the point of the screen x / y are measured from
	float x = 0, y = 0;                              // position of the sprite's centre, Cocos: y up
	float scale = 1;
	int z = 100;
	bool flipX = false, flipY = false;

	bool operator==(const CustomSprite &o) const
	{
		return id == o.id && name == o.name && image == o.image && inMode == o.inMode && anchor == o.anchor && x == o.x &&
			   y == o.y && scale == o.scale && z == o.z && flipX == o.flipX && flipY == o.flipY;
	}
};

// "#frame.png" or a relative image path the generated code can carry.
bool validImage(const std::string &image);
inline bool isFrameImage(const std::string &image) { return !image.empty() && image[0] == '#'; }

class EditSet
{
public:
	static const char *kBeginMarker; // "-- SELECTEDIT:BEGIN"
	static const char *kEndMarker;   // "-- SELECTEDIT:END"

	EditSet();

	// --- the parts ---
	const PartEdit &part(int p, Mode m) const { return e_[p][(int)m]; }
	int effectiveZ(int p, Mode m) const;
	void setOffset(int p, Mode m, float dx, float dy);
	void setZ(int p, Mode m, int z);   // the original z clears the override
	bool setImage(int p, Mode m, const std::string &image);
	void clearImage(int p, Mode m) { e_[p][(int)m].image.clear(); }
	void resetPart(int p, Mode m) { e_[p][(int)m] = PartEdit(); }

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

	// The block, BEGIN marker line to END marker line (no trailing newline); module level of SelectLayer.lua.
	std::string generate(const std::string &eol) const;
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

private:
	std::vector<std::array<PartEdit, kModeCount>> e_;
	std::vector<CustomSprite> custom_;
};

} // namespace sel
