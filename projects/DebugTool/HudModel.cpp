#include "HudModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <regex>

namespace hud
{

const char *Layout::kBeginMarker = "// HUDLAYOUT:BEGIN";
const char *Layout::kEndMarker = "// HUDLAYOUT:END";

// ---------------------------------------------------------------------------------------
// Anchors
// ---------------------------------------------------------------------------------------

void anchorRef(Anchor a, float w, float h, float &rx, float &ry)
{
	const int i = (int)a;
	const int col = i % 3; // 0 left, 1 center, 2 right
	const int row = i / 3; // 0 top, 1 middle, 2 bottom
	rx = col == 0 ? 0.0f : (col == 1 ? w / 2.0f : w);
	ry = row == 0 ? h : (row == 1 ? h / 2.0f : 0.0f);
}

static const char *const kAnchorCodes[9] = {
	"TopLeft", "TopCenter", "TopRight",
	"MiddleLeft", "MiddleCenter", "MiddleRight",
	"BottomLeft", "BottomCenter", "BottomRight"
};

static const char *const kAnchorNames[9] = {
	"Top left", "Top center", "Top right",
	"Middle left", "Center", "Middle right",
	"Bottom left", "Bottom center", "Bottom right"
};

const char *anchorCode(Anchor a) { return kAnchorCodes[(int)a]; }
const char *anchorName(Anchor a) { return kAnchorNames[(int)a]; }

bool anchorFromCode(const std::string &code, Anchor &out)
{
	for (int i = 0; i < 9; ++i)
	{
		if (code == kAnchorCodes[i])
		{
			out = (Anchor)i;
			return true;
		}
	}
	return false;
}

Anchor nearestAnchor(float x, float y, float w, float h)
{
	const int col = x < w / 3.0f ? 0 : (x > w * 2.0f / 3.0f ? 2 : 1);
	const int row = y > h * 2.0f / 3.0f ? 0 : (y < h / 3.0f ? 2 : 1); // Y up: high y is the top
	return (Anchor)(row * 3 + col);
}

// ---------------------------------------------------------------------------------------
// Catalog
// ---------------------------------------------------------------------------------------

namespace
{

using A = Anchor;

Place P(Anchor a, float x, float y, float s = 1.0f)
{
	Place p;
	p.anchor = a;
	p.x = x;
	p.y = y;
	p.scale = s;
	return p;
}

// Small builder so the catalog below stays readable.
struct B
{
	ElemDef d;

	B(const char *id, const char *title, const char *group, Kind kind)
	{
		d.id = id;
		d.title = title;
		d.group = group;
		d.kind = kind;
	}
	B &frame(const char *f) { d.frame = f; return *this; }
	B &overlay(const char *f) { d.overlay = f; return *this; }
	B &font(const char *f) { d.font = f; return *this; }
	B &pivot(float x, float y) { d.pivotX = x; d.pivotY = y; return *this; }
	B &flip() { d.flipX = true; return *this; }
	B &alpha(float a) { d.alpha = a; return *this; }
	B &z(int v) { d.z = v; return *this; }
	B &batched() { d.batched = true; return *this; }
	B &size(float w, float h) { d.w = w; d.h = h; return *this; }
	B &noScale() { d.canScale = false; return *this; }
	B &normalOnly() { d.inDuel = false; return *this; }
	B &duelOnly() { d.inNormal = false; return *this; }
	B &normal(Place desktop, Place mobile) { d.defNormal[0] = desktop; d.defNormal[1] = mobile; return *this; }
	B &normal(Place both) { return normal(both, both); }
	B &duel(Place desktop, Place mobile) { d.defDuel[0] = desktop; d.defDuel[1] = mobile; return *this; }
	B &duel(Place both) { return duel(both, both); }
};

std::vector<ElemDef> buildCatalog()
{
	std::vector<ElemDef> v;
	auto add = [&v](const B &b) { v.push_back(b.d); };

	const char *kFontDefault = "Fonts/1.fnt";
	const char *kFontArial = "Fonts/arial.fnt";
	const char *kFontBlue = "Fonts/blue.fnt";
	const char *kFontRed = "Fonts/red.fnt";

	// --- Player status (top left) ---------------------------------------------------------
	const char *g = "Player status";
	add(B("StatusBar", "Status bar background", g, Kind::Sprite).frame("status_bar_bg.png").pivot(0, 0).z(0).batched()
			.normal(P(A::TopLeft, 0, -106)));
	add(B("HpBar", "HP half ring", g, Kind::Sprite).frame("status_hpbar.png").z(40)
			.normal(P(A::TopLeft, 53, -54)));
	add(B("HpMark", "HP ring backdrop", g, Kind::Sprite).frame("status_hpMark.png").pivot(0, 0).z(45)
			.normal(P(A::TopLeft, 54, -105)));
	add(B("ExpBar", "Chakra / EXP ring (empty in game)", g, Kind::Sprite).frame("status_ckrbar.png").z(50).alpha(0.55f)
			.normal(P(A::TopLeft, 54, -54)));
	add(B("Avatar", "Character avatar", g, Kind::Sprite).frame("{P}_avator.png").pivot(0, 1).z(100)
			.normal(P(A::TopLeft, 0, 0)));
	add(B("HpLabel", "HP number", g, Kind::Label).frame("2500").font(kFontDefault).pivot(0, 0).z(5000)
			.normal(P(A::TopLeft, 0, -54, 0.35f)));
	add(B("ExpLabel", "EXP percent / chakra bars", g, Kind::Label).frame("0%").font(kFontDefault).pivot(0.5f, 0).z(5000)
			.normal(P(A::TopLeft, 94, -54, 0.35f)));
	add(B("CoinLabel", "Coins", g, Kind::Label).frame("0").font(kFontArial).pivot(0, 0).z(5000)
			.normal(P(A::TopLeft, 121, -61, 1.0f)));
	add(B("Gear1", "Gear slot 1", g, Kind::Sprite).frame("gearbg.png").pivot(0, 0).z(200)
			.normal(P(A::TopLeft, 0, -92)));
	add(B("Gear2", "Gear slot 2", g, Kind::Sprite).frame("gearbg.png").pivot(0, 0).z(200)
			.normal(P(A::TopLeft, 35, -112)));
	add(B("Gear3", "Gear slot 3", g, Kind::Sprite).frame("gearbg.png").pivot(0, 0).z(200)
			.normal(P(A::TopLeft, 70, -92)));
	add(B("GameClock", "Game clock", g, Kind::Label).frame("00:00").font(kFontDefault).pivot(0.5f, 0).z(5000)
			.normal(P(A::BottomLeft, 25, 0, 0.4f)));

	// --- Controls --------------------------------------------------------------------------
	g = "Controls";
	add(B("Joystick", "Joystick (mobile, and Debug builds)", g, Kind::Sprite).frame("JoyStickBg.png").overlay("JoyStick.png")
			.pivot(0, 0).z(0).batched().noScale().normal(P(A::BottomLeft, 28, 16)));
	add(B("AttackButton", "Attack button (off screen on desktop)", g, Kind::Sprite).frame("n_attack.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomRight, 100, -100), P(A::BottomRight, -60, 8)));

	add(B("Skill1", "Skill 1", g, Kind::Sprite).frame("{P}_skill1.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomCenter, -104, 2, 0.8f), P(A::BottomRight, -108, 2)));
	add(B("Skill2", "Skill 2", g, Kind::Sprite).frame("{P}_skill2.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomCenter, -52, 2, 0.8f), P(A::BottomRight, -95, 50)));
	add(B("Skill3", "Skill 3", g, Kind::Sprite).frame("{P}_skill3.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomCenter, 0, 2, 0.8f), P(A::BottomRight, -44, 71)));
	add(B("Skill4", "Skill 4 (ougi 1)", g, Kind::Sprite).frame("{P}_skill4.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomCenter, 52, 2, 0.8f), P(A::BottomRight, -160, 2)));
	add(B("Skill5", "Skill 5 (ougi 2)", g, Kind::Sprite).frame("{P}_skill5.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomCenter, 104, 2, 0.8f), P(A::BottomRight, -212, 2)));

	add(B("Item1", "Item 1 (ramen)", g, Kind::Sprite).frame("item1.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomLeft, 8, 107, 0.8f), P(A::BottomLeft, 8, 115)));
	add(B("Item2", "Item 2 (gear item: trap)", g, Kind::Sprite).frame("item2.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomRight, -44, 71, 0.8f), P(A::BottomRight, -44, 123)));
	add(B("Item3", "Item 3 (gear item: speed up / stealth)", g, Kind::Sprite).frame("item3.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomRight, -108, 2, 0.8f), P(A::BottomRight, -264, 2)));
	add(B("Item4", "Item 4 (gear item: substitution)", g, Kind::Sprite).frame("item4.png").pivot(0, 0).z(0).batched()
			.normal(P(A::BottomRight, -95, 50, 0.8f), P(A::BottomRight, -147, 50)));

	// --- Top right: minimap and score ------------------------------------------------------
	g = "Minimap and score";
	add(B("Minimap", "Minimap frame / pause button", g, Kind::Sprite).frame("minimap_bg.png").pivot(0.5f, 1).z(0)
			.normal(P(A::TopRight, -60.5f, 0))
			.duel(P(A::TopCenter, 0, 0))); // the corner belongs to the enemy's status bar
	add(B("MinimapIcons", "Minimap icon area (origin, bottom left)", g, Kind::Region).frame("Minimap icons").pivot(0, 0).z(500)
			.size(110, 22).normalOnly().normal(P(A::TopRight, -112, -38)));
	add(B("KillIcon", "Kill icon", g, Kind::Sprite).frame("kill_icon.png").pivot(0, 1).z(5000).normalOnly()
			.normal(P(A::TopRight, -114, -46)));
	add(B("KillLabel", "Kill count", g, Kind::Label).frame("0").font(kFontDefault).pivot(0, 1).z(5001).normalOnly()
			.normal(P(A::TopRight, -98.5f, -56, 0.26f)));
	add(B("DeadIcon", "Death icon", g, Kind::Sprite).frame("dead_icon.png").pivot(0, 1).z(5000).normalOnly()
			.normal(P(A::TopRight, -88, -47)));
	add(B("DeadLabel", "Death count", g, Kind::Label).frame("0").font(kFontDefault).pivot(0, 1).z(5001).normalOnly()
			.normal(P(A::TopRight, -75, -56, 0.26f)));
	add(B("ScoreLeft", "Team score, own team", g, Kind::Label).frame("0").font(kFontBlue).pivot(1, 1).z(5000).normalOnly()
			.normal(P(A::TopRight, -42, -46, 0.35f)));
	add(B("ScoreColon", "Team score separator", g, Kind::Label).frame(":").font(kFontDefault).pivot(0.5f, 1).z(5000).normalOnly()
			.normal(P(A::TopRight, -37, -44, 0.5f)));
	add(B("ScoreRight", "Team score, enemy team", g, Kind::Label).frame("0").font(kFontRed).pivot(0, 1).z(5000).normalOnly()
			.normal(P(A::TopRight, -32, -46, 0.35f)));

	// --- Pop-ups ----------------------------------------------------------------------------
	g = "Pop-ups";
	add(B("ReportFeed", "Kill feed row (centered on this point)", g, Kind::Report).pivot(0.5f, 0.5f).z(500).noScale()
			.normal(P(A::TopCenter, 0, -80)));
	add(B("SpcReport", "Multi-kill banner", g, Kind::Sprite).frame("DoubleKill_rpf.png").z(500).noScale()
			.normal(P(A::TopCenter, 0, -105)));

	// --- Duels / Arcade only -----------------------------------------------------------------
	g = "Duels: player bench";
	add(B("AllySwitch1", "Swap button, bench hero 1", g, Kind::Sprite).frame("{A1}_rp.png").pivot(0, 0).z(200).duelOnly()
			.duel(P(A::TopLeft, 0, -92)));
	add(B("AllySwitch2", "Swap button, bench hero 2", g, Kind::Sprite).frame("{A2}_rp.png").pivot(0, 0).z(200).duelOnly()
			.duel(P(A::TopLeft, 70, -92)));

	g = "Duels: enemy status";
	add(B("EnemyStatusBar", "Enemy status bar background", g, Kind::Sprite).frame("status_bar_bg.png").pivot(1, 0).flip().z(0).batched().duelOnly()
			.duel(P(A::TopRight, 0, -106)));
	add(B("EnemyHpBar", "Enemy HP half ring", g, Kind::Sprite).frame("status_hpbar2.png|status_hpbar.png").flip().z(40).duelOnly()
			.duel(P(A::TopRight, -53, -54)));
	add(B("EnemyHpMark", "Enemy HP ring backdrop", g, Kind::Sprite).frame("status_hpMark.png").pivot(1, 0).flip().z(45).duelOnly()
			.duel(P(A::TopRight, -54, -105)));
	add(B("EnemyExpBar", "Enemy chakra ring (empty in game)", g, Kind::Sprite).frame("status_ckrbar.png").flip().z(50).alpha(0.55f).duelOnly()
			.duel(P(A::TopRight, -54, -54)));
	add(B("EnemyAvatar", "Enemy avatar", g, Kind::Sprite).frame("{E}_avator.png").pivot(1, 1).flip().z(100).duelOnly()
			.duel(P(A::TopRight, 0, 0)));
	add(B("EnemyHpLabel", "Enemy HP number", g, Kind::Label).frame("2500").font(kFontDefault).pivot(1, 0).z(5000).duelOnly()
			.duel(P(A::TopRight, 0, -54, 0.35f)));
	add(B("EnemyExpLabel", "Enemy chakra bars", g, Kind::Label).frame("0 BARS").font(kFontDefault).pivot(0.5f, 0).z(5000).duelOnly()
			.duel(P(A::TopRight, -94, -54, 0.35f)));
	add(B("EnemyGear1", "Enemy gear frame 1", g, Kind::Sprite).frame("gearbg.png").pivot(1, 0).flip().z(200).duelOnly()
			.duel(P(A::TopRight, 0, -92)));
	add(B("EnemyGear2", "Enemy gear frame 2", g, Kind::Sprite).frame("gearbg.png").pivot(1, 0).flip().z(200).duelOnly()
			.duel(P(A::TopRight, -35, -112)));
	add(B("EnemyGear3", "Enemy gear frame 3", g, Kind::Sprite).frame("gearbg.png").pivot(1, 0).flip().z(200).duelOnly()
			.duel(P(A::TopRight, -70, -92)));
	add(B("EnemyAllyIcon1", "Enemy bench icon 1", g, Kind::Sprite).frame("{E1}_rp.png").pivot(1, 0).flip().z(200).duelOnly()
			.duel(P(A::TopRight, 0, -92)));
	add(B("EnemyAllyIcon2", "Enemy bench icon 2", g, Kind::Sprite).frame("{E2}_rp.png").pivot(1, 0).flip().z(200).duelOnly()
			.duel(P(A::TopRight, -70, -92)));

	// Sprites whose image can be replaced (SpriteSkins). Only elements the game creates once and
	// never re-skins: avatars, skill / bench icons and gear slots change at runtime, so they are left out.
	static const char *const kSkinnable[] = {
		"StatusBar", "HpBar", "HpMark", "ExpBar", "AttackButton", "Item1", "Item2", "Item3", "Item4",
		"Minimap", "KillIcon", "DeadIcon", "EnemyStatusBar", "EnemyHpBar", "EnemyHpMark", "EnemyExpBar"
	};
	for (ElemDef &d : v)
		for (const char *id : kSkinnable)
			if (d.id == id)
				d.skinnable = true;

	return v;
}

} // namespace

const std::vector<ElemDef> &Layout::catalog()
{
	static const std::vector<ElemDef> cat = buildCatalog();
	return cat;
}

int Layout::indexOf(const std::string &id)
{
	const auto &cat = catalog();
	for (size_t i = 0; i < cat.size(); ++i)
		if (cat[i].id == id)
			return (int)i;
	return -1;
}

// ---------------------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------------------

Layout::Layout()
{
	const auto &cat = catalog();
	cells_.resize(cat.size());
	z_.resize(cat.size());
	for (size_t e = 0; e < cat.size(); ++e)
	{
		z_[e] = cat[e].z;
		for (int p = 0; p < 2; ++p)
		{
			cells_[e][p][0] = cat[e].inNormal ? cat[e].defNormal[p] : std::nullopt;
			cells_[e][p][1] = cat[e].defDuel[p];
		}
	}
}

int Layout::builtinZ(int elem) const { return def(elem).z; }

void Layout::setZ(int elem, int z)
{
	z_[elem] = std::max(-100000, std::min(100000, z));
	if (isCustom(elem))
		rebuildDef(elem - catalogCount());
}

bool Layout::exists(int elem, Mode m) const
{
	const auto &d = def(elem);
	return m == Mode::Normal ? d.inNormal : d.inDuel;
}

Place Layout::get(int elem, Platform p, Mode m) const
{
	const Cell &c = cells_[elem][(int)p];
	if (m == Mode::Duel && c[1])
		return *c[1];
	if (c[0])
		return *c[0];
	if (c[1])
		return *c[1];
	return Place();
}

bool Layout::isOverride(int elem, Platform p, Mode m) const
{
	return !isCustom(elem) && m == Mode::Duel && catalog()[elem].inNormal && cells_[elem][(int)p][1].has_value();
}

Place Layout::builtin(int elem, Platform p, Mode m) const
{
	if (isCustom(elem))
		return Place{ Anchor::MiddleCenter, 0, 0, 1 };
	const auto &d = catalog()[elem];
	if (m == Mode::Duel && d.defDuel[(int)p])
		return *d.defDuel[(int)p];
	if (d.defNormal[(int)p])
		return *d.defNormal[(int)p];
	if (d.defDuel[(int)p])
		return *d.defDuel[(int)p];
	return Place();
}

void Layout::set(int elem, Platform p, Mode m, const Place &place)
{
	Cell &c = cells_[elem][(int)p];
	if (isCustom(elem))
	{
		c[0] = place; // one placement per platform, the mode only decides whether it is shown
		return;
	}
	const auto &d = catalog()[elem];
	if (m == Mode::Normal)
	{
		if (d.inNormal)
			c[0] = place;
		return;
	}

	if (!d.inDuel)
		return;
	if (d.inNormal && c[0] && *c[0] == place)
		c[1].reset(); // same as the normal layout: no override needed
	else
		c[1] = place;
}

void Layout::resetElem(int elem, Platform p, Mode m)
{
	if (isCustom(elem))
	{
		z_[elem] = 5000;
		cells_[elem][(int)p][0] = Place{ Anchor::MiddleCenter, 0, 0, 1 };
		return;
	}
	const auto &d = catalog()[elem];
	z_[elem] = d.z;
	Cell &c = cells_[elem][(int)p];
	if (m == Mode::Normal)
	{
		if (d.inNormal)
			c[0] = d.defNormal[(int)p];
	}
	else if (d.inDuel)
	{
		c[1] = d.defDuel[(int)p];
	}
}

void Layout::resetAll(Platform p, Mode m)
{
	for (int e = 0; e < catalogCount(); ++e) // custom sprites keep their place
		if (exists(e, m))
			resetElem(e, p, m);
}

void Layout::clearOverride(int elem, Platform p)
{
	if (!isCustom(elem) && catalog()[elem].inNormal)
		cells_[elem][(int)p][1].reset();
}

// ---------------------------------------------------------------------------------------
// Text generation / parsing
// ---------------------------------------------------------------------------------------

std::string formatFloat(float v)
{
	v = std::round(v * 1000.0f) / 1000.0f;
	if (v == 0.0f)
		v = 0.0f; // no negative zero

	char buf[48];
	if (std::fabs(v - std::round(v)) < 0.0005f)
	{
		std::snprintf(buf, sizeof(buf), "%.1f", v);
	}
	else
	{
		std::snprintf(buf, sizeof(buf), "%.3f", v);
		std::string s(buf);
		while (s.size() > 1 && s.back() == '0' && s[s.size() - 2] != '.')
			s.pop_back();
		return s + "f";
	}
	return std::string(buf) + "f";
}

std::string Layout::generate(const std::string &eol) const
{
	const auto &cat = catalog();
	std::string out;
	auto line = [&](const std::string &s) { out += s; out += eol; };

	line(kBeginMarker);
	line("// Generated by DebugTool.exe (HUD editor). Edit the layout there: changes made by hand inside this");
	line("// block are overwritten on the next save. Positions are design units, Y up:");
	line("//   position = screen anchor point + (x, y), see HudLayout::position().");
	line("enum class Elem");
	line("{");
	for (const auto &d : cat)
		line("\t" + d.id + ",");
	line("\tCount");
	line("};");
	line("");
	line("struct Row");
	line("{");
	line("\tElem elem;");
	line("\tPlatform platform;");
	line("\tMode mode;");
	line("\tAnchor anchor;");
	line("\tfloat x, y, scale;");
	line("};");
	line("");
	line("static const Row kRows[] = {");

	for (size_t e = 0; e < cat.size(); ++e)
	{
		line("\t// " + cat[e].title);
		for (int p = 0; p < 2; ++p)
		{
			for (int m = 0; m < 2; ++m)
			{
				const auto &cell = cells_[e][p][m];
				if (!cell)
					continue;
				line(std::string("\t{ Elem::") + cat[e].id + ", Platform::" + (p == 0 ? "Desktop" : "Mobile") +
					 ", Mode::" + (m == 0 ? "Normal" : "Duel") + ", Anchor::" + anchorCode(cell->anchor) + ", " +
					 formatFloat(cell->x) + ", " + formatFloat(cell->y) + ", " + formatFloat(cell->scale) + " },");
			}
		}
	}

	line("};");
	line("");
	line("// Z order of every element, in the order of enum class Elem (HudLayout::z()).");
	line("static const int kZ[] = {");
	for (size_t e = 0; e < cat.size(); ++e)
		line("\t" + std::to_string(z_[e]) + ", // " + cat[e].id);
	line("};");
	out += kEndMarker;
	return out;
}

namespace
{
bool findBlock(const std::string &text, size_t &begin, size_t &end)
{
	const size_t b = text.find(Layout::kBeginMarker);
	if (b == std::string::npos)
		return false;
	const size_t e = text.find(Layout::kEndMarker, b);
	if (e == std::string::npos)
		return false;
	begin = text.rfind('\n', b);
	begin = begin == std::string::npos ? 0 : begin + 1; // start of the BEGIN line
	end = e + std::string(Layout::kEndMarker).size();   // just after the END marker
	return true;
}
} // namespace

bool Layout::parse(const std::string &fileText, std::vector<std::string> &warnings)
{
	size_t b = 0, e = 0;
	if (!findBlock(fileText, b, e))
	{
		warnings.push_back("HudLayer.cpp has no HUDLAYOUT:BEGIN / HUDLAYOUT:END block.");
		return false;
	}
	const std::string block = fileText.substr(b, e - b);

	static const std::regex rowRe(
		R"(\{\s*Elem::(\w+)\s*,\s*Platform::(\w+)\s*,\s*Mode::(\w+)\s*,\s*Anchor::(\w+)\s*,\s*(-?[0-9.]+)f?\s*,\s*(-?[0-9.]+)f?\s*,\s*(-?[0-9.]+)f?\s*\})");

	const auto &cat = catalog();
	Layout parsed;
	// Start empty: whatever the file does not list is filled with the defaults afterwards.
	for (auto &perElem : parsed.cells_)
		for (auto &perPlatform : perElem)
			for (auto &cell : perPlatform)
				cell.reset();

	std::vector<bool> seen(cat.size(), false);
	int rows = 0;
	for (auto it = std::sregex_iterator(block.begin(), block.end(), rowRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		const int elem = indexOf(m[1]);
		if (elem < 0)
		{
			warnings.push_back("Unknown element '" + m[1].str() + "' in HudLayer.cpp was dropped.");
			continue;
		}
		Anchor anchor;
		if (!anchorFromCode(m[4], anchor))
		{
			warnings.push_back("Unknown anchor '" + m[4].str() + "' for " + m[1].str() + ", row skipped.");
			continue;
		}
		const std::string plat = m[2], mode = m[3];
		if ((plat != "Desktop" && plat != "Mobile") || (mode != "Normal" && mode != "Duel"))
		{
			warnings.push_back("Bad platform/mode for " + m[1].str() + ", row skipped.");
			continue;
		}
		Place pl;
		pl.anchor = anchor;
		pl.x = (float)std::atof(m[5].str().c_str());
		pl.y = (float)std::atof(m[6].str().c_str());
		pl.scale = (float)std::atof(m[7].str().c_str());
		parsed.cells_[elem][plat == "Desktop" ? 0 : 1][mode == "Normal" ? 0 : 1] = pl;
		seen[elem] = true;
		++rows;
	}

	int missing = 0;
	for (size_t i = 0; i < cat.size(); ++i)
	{
		if (!seen[i])
		{
			// not in the file: use the built-in defaults for this element
			parsed.cells_[i] = Layout().cells_[i];
			++missing;
		}
		else
		{
			// the file may lack a platform: fill it from the defaults too
			const Layout defaults;
			for (int p = 0; p < 2; ++p)
			{
				if (!parsed.cells_[i][p][0] && !parsed.cells_[i][p][1])
					parsed.cells_[i][p] = defaults.cells_[i][p];
				if (cat[i].inNormal && !parsed.cells_[i][p][0])
					parsed.cells_[i][p][0] = defaults.cells_[i][p][0];
			}
		}
	}
	if (missing > 0)
		warnings.push_back(std::to_string(missing) + " element(s) are not in HudLayer.cpp yet and use the built-in defaults.");
	if (rows == 0)
		warnings.push_back("The HUDLAYOUT block has no rows, using the built-in defaults.");

	// Z orders: "<number>, // <Id>" lines. A file from before the Z editor has none: defaults.
	static const std::regex zRe(R"((-?[0-9]+)\s*,\s*// (\w+))");
	const size_t zBegin = block.find("kZ[]");
	if (zBegin != std::string::npos)
	{
		const std::string zText = block.substr(zBegin);
		for (auto it = std::sregex_iterator(zText.begin(), zText.end(), zRe); it != std::sregex_iterator(); ++it)
		{
			const int elem = indexOf((*it)[2]);
			if (elem >= 0)
				parsed.z_[elem] = std::atoi((*it)[1].str().c_str());
		}
	}

	*this = parsed;
	return true;
}

bool Layout::replaceBlock(std::string &fileText, const std::string &block)
{
	size_t b = 0, e = 0;
	if (!findBlock(fileText, b, e))
		return false;
	fileText.replace(b, e - b, block);
	return true;
}

std::string Layout::detectEol(const std::string &fileText)
{
	const size_t b = fileText.find(kBeginMarker);
	const size_t nl = fileText.find('\n', b == std::string::npos ? 0 : b);
	if (nl != std::string::npos && nl > 0 && fileText[nl - 1] == '\r')
		return "\r\n";
	if (nl == std::string::npos && fileText.find("\r\n") != std::string::npos)
		return "\r\n";
	return "\n";
}

} // namespace hud
