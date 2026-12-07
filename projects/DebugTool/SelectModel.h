// SelectModel - the model of the Select screen editor (pure C++17, no Windows code).
//
// The character select screen is SelectLayer.lua. Its grid of hero buttons follows
//
//     Column = idx % columns            Row = toint(idx / columns)       Page = toint(idx / (columns * rows))
//     x = width / 2 + offsetX + (Column - 1) * padX + toint(Column / groupSize) * groupPad
//     y = height + offsetY - padY * (Row - rows * Page)
//
// where `columns` (n) is the number of buttons in a row and `rows` (x) the number of rows on a page. The
// values are kept per game mode (Normal, Duels / Arcade, 1 vs 1) and written by DebugTool.exe into the
// SELECTGRID:BEGIN ... SELECTGRID:END block of SelectLayer.lua as plain Lua statements.
#pragma once

#include <array>
#include <string>
#include <vector>

namespace sel
{

enum class Mode
{
	Normal = 0, // team modes and everything else
	Duel = 1,   // Duels / Arcade
	OneVsOne = 2,
};
constexpr int kModeCount = 3;

struct Grid
{
	int columns = 7;       // n: buttons per row
	int rows = 3;          // x: rows per page
	float padX = 27.0f;    // distance between two columns
	float padY = 72.0f;    // distance between two rows
	int groupSize = 4;     // a gap opens before every groupSize-th column
	float groupPad = 10.0f; // size of that gap
	float offsetX = -36.0f; // added to the middle of the screen
	float offsetY = -112.0f; // added to the top of the screen

	bool operator==(const Grid &o) const
	{
		return columns == o.columns && rows == o.rows && padX == o.padX && padY == o.padY && groupSize == o.groupSize &&
			   groupPad == o.groupPad && offsetX == o.offsetX && offsetY == o.offsetY;
	}
	bool operator!=(const Grid &o) const { return !(*this == o); }
	// Brings every value into the range the game can use.
	void clamp();
};

struct CellPos
{
	int column = 0, row = 0, page = 0;
	float x = 0, y = 0; // Cocos coordinates: origin bottom left, y up
};

// Where the button of character `idx` (0 based) sits on a screen of the given design size.
CellPos cellPos(const Grid &g, int idx, float width, float height);

class GridSet
{
public:
	static const char *kBeginMarker; // "-- SELECTGRID:BEGIN"
	static const char *kEndMarker;   // "-- SELECTGRID:END"

	const Grid &get(Mode m) const { return g_[(int)m]; }
	void set(Mode m, Grid g)
	{
		g.clamp();
		g_[(int)m] = g;
	}
	bool isDefault() const { return g_[0] == Grid() && g_[1] == Grid() && g_[2] == Grid(); }
	bool operator==(const GridSet &o) const { return g_ == o.g_; }

	// The block, BEGIN marker line to END marker line (no trailing newline), indented for the body of
	// SelectLayer:init().
	std::string generate(const std::string &eol) const;
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

private:
	std::array<Grid, kModeCount> g_;
};

// The names of ns.CharactersLayout (lua/class/basic.lua) in order; "None" marks an empty slot.
std::vector<std::string> parseCharacters(const std::string &luaText);

std::string detectEol(const std::string &text);

} // namespace sel
