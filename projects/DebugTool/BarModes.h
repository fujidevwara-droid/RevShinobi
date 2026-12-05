// BarModes - how the HP and CKR bars of HudLayer.cpp are updated (pure C++17, no Windows code).
//
// Rotate (default) is the game's own update: the HP half ring is rotated, the chakra ring is a
// radial ProgressTimer. Scale shrinks the bar along one axis, towards a chosen edge.
//
// The choice is not a runtime option: DebugTool.exe writes the update code itself into the
// HUDBARS:BEGIN ... HUDBARS:END block of HudLayer.cpp (only the chosen branch of each bar is
// emitted), exactly like it writes the HUDLAYOUT block.
#pragma once

#include <array>
#include <string>
#include <vector>

namespace hud
{

enum class BarId : int
{
	PlayerHp = 0,
	PlayerCkr,
	EnemyHp,
	EnemyCkr,
	Count
};

enum class BarMode : int
{
	Rotate = 0, // the game's existing behavior (default)
	Scale
};

enum class BarAxis : int
{
	X = 0,
	Y
};

struct BarSetting
{
	BarMode mode = BarMode::Rotate;
	BarAxis axis = BarAxis::X;
	// Edge that stays put. X: 0 Left, 1 Center, 2 Right.  Y: 0 Top, 1 Center, 2 Bottom.
	int anchor = 0;

	bool operator==(const BarSetting &o) const { return mode == o.mode && axis == o.axis && anchor == o.anchor; }
	bool operator!=(const BarSetting &o) const { return !(*this == o); }
};

constexpr int kBarCount = (int)BarId::Count;

const char *barTitle(BarId b);           // "Player HP"
const char *barCode(BarId b);            // "PlayerHp"
const char *barAnchorName(BarAxis a, int anchor); // "Left", "Top", "Center" ...

class BarModes
{
public:
	static const char *kBeginMarker; // "// HUDBARS:BEGIN"
	static const char *kEndMarker;   // "// HUDBARS:END"

	const BarSetting &get(BarId b) const { return s_[(int)b]; }
	void set(BarId b, const BarSetting &v);
	bool isDefault() const; // every bar on Rotate

	bool operator==(const BarModes &o) const { return s_ == o.s_; }
	bool operator!=(const BarModes &o) const { return !(*this == o); }

	// The complete block, BEGIN marker line to END marker line (no trailing newline).
	std::string generate(const std::string &eol) const;

	// Reads the settings back out of the text of HudLayer.cpp. False when the markers are missing.
	bool parse(const std::string &fileText, std::vector<std::string> &warnings);

	// Replaces the block in the text of HudLayer.cpp. False when the markers are missing.
	static bool replaceBlock(std::string &fileText, const std::string &block);
	static bool hasBlock(const std::string &fileText);

private:
	std::array<BarSetting, kBarCount> s_{};
};

} // namespace hud
