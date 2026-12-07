// HudModel - data model of the HUD editor (pure C++17, no Windows code).
//
// Describes every positionable HUD element of HudLayer.cpp (the catalog), keeps the
// layout of each element per platform (Desktop / Mobile) and per game mode (Normal /
// Duel), and reads/writes the generated HUDLAYOUT block inside HudLayer.cpp.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace hud
{

enum class Platform : int
{
	Desktop = 0,
	Mobile = 1
};

enum class Mode : int
{
	Normal = 0,
	Duel = 1 // Duels and Arcade (isDuelMode())
};

// Screen reference point an element is positioned from.
enum class Anchor : int
{
	TopLeft,
	TopCenter,
	TopRight,
	MiddleLeft,
	MiddleCenter,
	MiddleRight,
	BottomLeft,
	BottomCenter,
	BottomRight
};

constexpr float kDesignHeight = 320.0f; // CONFIG_SCREEN_HEIGHT, the width follows the aspect ratio

// position = screen anchor point + (x, y), design units, Y up (same as cocos2d-x).
struct Place
{
	Anchor anchor = Anchor::TopLeft;
	float x = 0;
	float y = 0;
	float scale = 1;

	bool operator==(const Place &o) const { return anchor == o.anchor && x == o.x && y == o.y && scale == o.scale; }
	bool operator!=(const Place &o) const { return !(*this == o); }
};

// Position of an anchor on a screen of w x h design units (Y up).
void anchorRef(Anchor a, float w, float h, float &rx, float &ry);
const char *anchorCode(Anchor a); // "TopLeft", used in the generated C++
const char *anchorName(Anchor a); // "Top left", used in the UI
bool anchorFromCode(const std::string &code, Anchor &out);
// The anchor whose screen region contains the point (x, y).
Anchor nearestAnchor(float x, float y, float w, float h);

enum class Kind
{
	Sprite, // one sprite frame
	Label,  // bitmap font label
	Region, // a plain rectangle (the minimap icon area)
	Report  // the kill feed row: several frames laid out left to right
};

struct ElemDef
{
	std::string id;    // name in the generated enum (HudLayout::Elem::<id>)
	std::string title; // shown in the editor
	std::string group;
	Kind kind = Kind::Sprite;

	// Sprite: frame name. Placeholders {P} player, {A1} {A2} player's bench, {E} enemy,
	// {E1} {E2} enemy's bench are replaced by the editor's preview characters.
	// Label: the sample text.
	std::string frame;
	std::string overlay; // Sprite: frame drawn centred on top (joystick knob)
	std::string font;    // Label: "Fonts/1.fnt"

	float pivotX = 0.5f; // anchor point of the node in the game
	float pivotY = 0.5f;
	bool flipX = false;
	float alpha = 1.0f; // preview opacity (the radial bars are empty in the game)
	int z = 0;          // built-in z order, the value HudLayer.cpp used before it became data
	bool batched = false; // child of HudLayer::uiBatch: only ordered against the other batch children
	float w = 0;        // Region size
	float h = 0;

	bool inNormal = true; // exists in the normal game modes
	bool inDuel = true;   // exists in the Duels / Arcade arena
	bool canScale = true; // the game applies the scale value to this element
	bool skinnable = false; // its image can be replaced per game mode (see SpriteSkins.h)
	bool atlasFrame = false; // custom sprites: `frame` is a frame of a plist the game loads, not an image file
	bool custom = false;    // a sprite added in the editor (CustomSprite), not part of the built-in catalog
	float rotation = 0;     // custom sprites: degrees, clockwise
	bool flipY = false;     // custom sprites

	// Built-in defaults: identical to the layout that used to be hard coded in HudLayer.cpp.
	std::array<std::optional<Place>, 2> defNormal; // [platform]
	std::array<std::optional<Place>, 2> defDuel;   // [platform] (override of, or only layout in, duel mode)
};

// A UI sprite added in the editor: a plain image placed on the HUD (never a button). Its placement
// (anchor, x, y, scale) is stored per platform in the Layout like the built-in elements, its z order too;
// the mode only decides whether it is shown. Written to the HUDSPRITES block of HudLayer.cpp.
struct CustomSprite
{
	std::string id;    // "Custom1": unique, used in the generated code comments
	std::string name;  // letters, digits, '_' and '-': shown in the editor
	std::string image; // an image file relative to the Resources folder ('/' separated), or the name of an atlas frame
	bool atlasFrame = false; // image is the name of a frame of a plist the game loads (UI.plist, ...)
	bool inNormal = true;
	bool inDuel = true;
	bool flipX = false;
	bool flipY = false;
	float rotation = 0;  // degrees, clockwise (like Node::setRotation)
	float opacity = 100; // percent

	bool operator==(const CustomSprite &o) const
	{
		return id == o.id && name == o.name && image == o.image && atlasFrame == o.atlasFrame && inNormal == o.inNormal && inDuel == o.inDuel &&
			   flipX == o.flipX && flipY == o.flipY && rotation == o.rotation && opacity == o.opacity;
	}
};

// An atlas frame name the generated code can carry (printable ASCII, no spaces, quotes or backslashes).
bool validFrameName(const std::string &name);

class Layout
{
public:
	static const char *kBeginMarker; // "// HUDLAYOUT:BEGIN"
	static const char *kEndMarker;   // "// HUDLAYOUT:END"

	static const std::vector<ElemDef> &catalog();
	static int indexOf(const std::string &id); // -1 if unknown

	Layout(); // built-in defaults

	int count() const { return (int)cells_.size(); } // catalog elements, then the custom sprites

	// --- custom sprites (elements catalogCount() ... count() - 1) ---
	static int catalogCount();
	bool isCustom(int elem) const { return elem >= catalogCount(); }
	// Definition of any element: the catalog entry, or the one built from the custom sprite.
	const ElemDef &def(int elem) const;
	const CustomSprite &custom(int elem) const { return custom_[elem - catalogCount()]; }
	// Adds a sprite (id is assigned here); returns its element index.
	int addCustom(CustomSprite c, const Place &place, int z);
	void setCustom(int elem, const CustomSprite &c);
	void removeCustom(int elem);

	static const char *kCustomBegin; // "// HUDSPRITES:BEGIN"
	static const char *kCustomEnd;   // "// HUDSPRITES:END"
	std::string generateCustom(const std::string &eol) const;
	// Reads the custom sprites out of the text of HudLayer.cpp and appends them (call on a fresh Layout,
	// after parse()). False when the markers are missing.
	bool parseCustom(const std::string &fileText, std::vector<std::string> &warnings);
	static bool replaceCustomBlock(std::string &fileText, const std::string &block);
	static bool hasCustomBlock(const std::string &fileText);
	bool exists(int elem, Mode m) const;

	// Effective placement: the duel override when there is one, otherwise the normal one.
	Place get(int elem, Platform p, Mode m) const;
	bool isOverride(int elem, Platform p, Mode m) const; // duel mode only: has its own placement
	Place builtin(int elem, Platform p, Mode m) const;

	// Z order of an element (one value for every platform and mode).
	int z(int elem) const { return z_[elem]; }
	int builtinZ(int elem) const;
	void setZ(int elem, int z);

	void set(int elem, Platform p, Mode m, const Place &place);
	void resetElem(int elem, Platform p, Mode m);
	void resetAll(Platform p, Mode m);
	// Drop the duel override so the element follows its normal placement again.
	void clearOverride(int elem, Platform p);

	bool operator==(const Layout &o) const { return cells_ == o.cells_ && z_ == o.z_ && custom_ == o.custom_; }
	bool operator!=(const Layout &o) const { return !(*this == o); }

	// The complete block, from the BEGIN marker line to the END marker line (no trailing newline).
	std::string generate(const std::string &eol) const;

	// Reads the block out of the text of HudLayer.cpp. Returns false (and a message in
	// warnings) when the markers are missing; other problems only add warnings.
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);

	// Replaces the block in the text of HudLayer.cpp. Returns false when the markers are missing.
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static std::string detectEol(const std::string &fileText);

private:
	using Cell = std::array<std::optional<Place>, 2>; // [mode]
	std::vector<std::array<Cell, 2>> cells_;          // [elem][platform][mode]
	std::vector<int> z_;                              // [elem]
	std::vector<CustomSprite> custom_;
	std::vector<ElemDef> customDefs_; // built from custom_ (def())
	void rebuildDef(int customIndex);
};

std::string formatFloat(float v); // "-106.0f", "98.5f"

} // namespace hud
