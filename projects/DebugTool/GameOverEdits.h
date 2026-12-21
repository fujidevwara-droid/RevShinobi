// GameOverEdits - what the game over editor changes on the result screen of GameOver.cpp (pure C++17, no
// Windows code).
//
// For every part of the screen GameOver::init() / listResult() build (title, result window, list panel,
// time and coin boxes, buttons ...): a move (dx, dy), a scale, a z order and a replacement image, each kept per
// game mode (Normal, 1 vs 1, Duels, Arcade) and for a victory and a defeat. The two team lists also keep the gaps between the picture, the
// numbers and the gears of a row, and an optional gap between two rows. On top of that the editor can add
// sprites of its own (an image file or a plist frame), placed from a corner / edge / centre of the screen.
//
// DebugTool.exe writes all of it into the GAMEOVERLAYOUT:BEGIN ... GAMEOVERLAYOUT:END block of GameOver.cpp
// as two tables (GameOverLayout::kEdits and kSprites). GameOver.cpp looks them up where it creates each part
// (makePartSprite() / placePart() / addCustomSprites()); with empty tables every part stays where the code
// puts it.
//
// A part that other parts are measured from (the result window, the list panel, the time and coin boxes)
// carries those with it, like in the game: the clock follows the time box, the coin texts follow the coin box,
// everything follows the result window.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "HudModel.h" // hud::Anchor

namespace gov
{

// The numbers are stored in the generated table: do not renumber (old tables would change their meaning).
enum class Mode : int
{
	Normal = 0, // 3 vs 3, 4 vs 4, boss, clone ... every team mode
	Duel = 1,   // Duels
	Arcade = 2, // has the "next stage" button
	OneVsOne = 3
};
constexpr int kModeCount = 4;

// Every mode has a layout for a victory and one for a defeat (kept apart in the generated table).
enum class Outcome : int
{
	Victory = 0,
	Defeat = 1
};
constexpr int kOutcomeCount = 2;

struct PartDef
{
	const char *id;    // used in the generated table and in GameOver.cpp
	const char *title; // shown in the editor
	const char *image; // the original image (\"\" when the part has none or it is not replaceable); \"#name\" = atlas frame
	int z;             // the original z order
	bool skinnable;    // the image can be replaced
	bool scalable;     // the scale can be edited
	bool arcadeOnly;   // only exists in Arcade
	bool hideable;     // can be taken off the screen (not the close button: it is the way out)
};

const std::vector<PartDef> &parts();
int partIndex(const std::string &id); // -1 when unknown
bool partIsList(int p);               // "Your team list" / "Enemy team list": they have a Rows layout

// Distances inside one row of a team list, in design units, each measured from the previous thing in the row
// (the defaults are what the game always did).
struct Rows
{
	int kill = 44;    // picture -> kills
	int death = 24;   // kills -> deaths
	int flog = 26;    // deaths -> flogs
	int gear = 22;    // flogs -> first gear
	int gearStep = 19; // gear -> next gear
	bool hasGap = false; // false: the rows are 25 apart, like the art; true: `gap` pixels between two pictures
	int gap = 1;
	// Every row has a background picture of its own (result_bg1.png: you, result_bg2.png: your allies,
	// result_bg3.png: the enemies); these are its distances from the list's left edge.
	int bg = 1;     // your row on your list, every row on the enemy list
	int bgAlly = 1; // the allies' rows on your list

	bool isDefault() const
	{
		return kill == 44 && death == 24 && flog == 26 && gear == 22 && gearStep == 19 && !hasGap && gap == 1 && bg == 1 && bgAlly == 1;
	}
	bool operator==(const Rows &o) const
	{
		return kill == o.kill && death == o.death && flog == o.flog && gear == o.gear && gearStep == o.gearStep && hasGap == o.hasGap && gap == o.gap &&
			   bg == o.bg && bgAlly == o.bgAlly;
	}
};

struct PartEdit
{
	float dx = 0, dy = 0; // Cocos: y up
	float scale = 1;      // multiplies the scale the game gave the part
	bool hasZ = false;
	int z = 0;
	std::string image; // empty: the original
	Rows rows;         // the team lists only
	bool hidden = false; // not shown at all (the game does not draw the part)

	bool isDefault() const { return dx == 0 && dy == 0 && scale == 1 && !hasZ && image.empty() && rows.isDefault() && !hidden; }
	bool operator==(const PartEdit &o) const
	{
		return dx == o.dx && dy == o.dy && scale == o.scale && hasZ == o.hasZ && z == o.z && image == o.image && rows == o.rows && hidden == o.hidden;
	}
};

// Where a sprite of its own is in one game mode and outcome. Every mode and outcome has its own, so the same sprite
// can sit somewhere else (or be bigger, flipped, in front of something else) in a duel than in a team match.
struct Placement
{
	hud::Anchor anchor = hud::Anchor::MiddleCenter; // the point of the screen x / y are measured from
	float x = 0, y = 0;                              // position of the sprite's centre, Cocos: y up
	float scale = 1;
	int z = 100;
	bool flipX = false, flipY = false;

	bool operator==(const Placement &o) const
	{
		return anchor == o.anchor && x == o.x && y == o.y && scale == o.scale && z == o.z && flipX == o.flipX && flipY == o.flipY;
	}
};

struct CustomSprite
{
	std::string id;    // "Custom1"
	std::string name;  // letters, digits, '_' and '-'
	std::string image; // "#frame.png" (plist frame) or an image file under Resources
	std::array<bool, kModeCount> inMode = { true, true, true, true }; // by Mode number
	std::array<bool, kOutcomeCount> onOutcome = { true, true };        // victory, defeat
	std::array<Placement, kModeCount * kOutcomeCount> place;           // by mode and outcome: see at()

	Placement &at(Mode m, Outcome o) { return place[(int)m + kModeCount * (int)o]; }
	const Placement &at(Mode m, Outcome o) const { return place[(int)m + kModeCount * (int)o]; }

	bool operator==(const CustomSprite &o) const
	{
		return id == o.id && name == o.name && image == o.image && inMode == o.inMode && onOutcome == o.onOutcome && place == o.place;
	}
};

class EditSet
{
public:
	static const char *kBeginMarker; // "// GAMEOVERLAYOUT:BEGIN"
	static const char *kEndMarker;   // "// GAMEOVERLAYOUT:END"

	EditSet();

	// --- the parts ---
	const PartEdit &part(int p, Mode m, Outcome o) const { return e_[p][slot(m, o)]; }
	int effectiveZ(int p, Mode m, Outcome o) const;
	void setOffset(int p, Mode m, Outcome o, float dx, float dy);
	void setScale(int p, Mode m, Outcome o, float scale); // 1 = the original; ignored for parts that can not be scaled
	void setZ(int p, Mode m, Outcome o, int z);           // the original z clears the override
	bool setImage(int p, Mode m, Outcome o, const std::string &image);
	void clearImage(int p, Mode m, Outcome o) { e_[p][slot(m, o)].image.clear(); }
	void setRows(int p, Mode m, Outcome o, const Rows &rows); // the team lists only
	void setHidden(int p, Mode m, Outcome o, bool hidden);    // ignored for parts that can not be hidden
	void resetPart(int p, Mode m, Outcome o) { e_[p][slot(m, o)] = PartEdit(); }

	// The whole layout of one mode: copy the victory one over the defeat one or the other way round. The sprites of
	// its own go along (their placement for this mode and outcome; they are switched on for the target when they
	// are shown for the source).
	void copyOutcome(Mode m, Outcome from, Outcome to);
	// The same for one outcome across two modes (Duels <-> Arcade): the Arcade-only parts are left alone.
	void copyMode(Outcome o, Mode from, Mode to);
	bool hasEdits(Mode m, Outcome o) const;

	// --- sprites of its own ---
	int customCount() const { return (int)custom_.size(); }
	const CustomSprite &custom(int i) const { return custom_[i]; }
	int addCustom(CustomSprite c); // the id is assigned here; returns the index
	void setCustom(int i, const CustomSprite &c);
	void removeCustom(int i) { custom_.erase(custom_.begin() + i); }
	void useEverywhere(int i, Mode m, Outcome o); // this mode's and outcome's placement becomes every mode's and outcome's

	bool isDefault() const;
	bool operator==(const EditSet &o) const { return e_ == o.e_ && custom_ == o.custom_; }

	// Image files (not atlas frames) in use, sorted, without duplicates.
	std::vector<std::string> usedFiles() const;

	// The block, BEGIN marker line to END marker line (no trailing newline); namespace level of GameOver.cpp.
	std::string generate(const std::string &eol) const;
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

private:
	void copyLayout(Mode fromMode, Outcome fromOutcome, Mode toMode, Outcome toOutcome);
	static int slot(Mode m, Outcome o) { return (int)m + kModeCount * (int)o; }

	std::vector<std::array<PartEdit, kModeCount * kOutcomeCount>> e_;
	std::vector<CustomSprite> custom_;
};

// Sprites GameOver.cpp builds itself and finds by name (see isActionButtonSprite() / isAllyPortraitSprite()).
// A button's art is always "<name>.png" from the atlases; an ally portrait is found by its z (5 front, 4 back).
inline bool isButtonSprite(const std::string &n) { return n == "exit_btn" || n == "select_btn" || n == "gamemode_btn" || n == "continue_btn"; }
inline bool isAllySprite(const std::string &n) { return n == "Asuma_half"; }
// The ways off the screen: never deleted or switched off. Continue is Arcade only, so it stays editable.
inline bool isRequiredSprite(const std::string &n) { return isButtonSprite(n) && n != "continue_btn"; }

// "#frame.png" or a relative image path the generated code can carry.
bool validImage(const std::string &image);
inline bool isFrameImage(const std::string &image) { return !image.empty() && image[0] == '#'; }

} // namespace gov
