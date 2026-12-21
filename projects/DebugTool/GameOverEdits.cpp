#include "GameOverEdits.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <regex>
#include <set>

#include "SpriteSkins.h"

namespace gov
{

const char *EditSet::kBeginMarker = "// GAMEOVERLAYOUT:BEGIN";
const char *EditSet::kEndMarker = "// GAMEOVERLAYOUT:END";

const std::vector<PartDef> &parts()
{
	static const std::vector<PartDef> v = {
		// id             title                        image               z  skin   scale  arcade
		{ "menu_bar_b", "Bottom bar", "menu_bar2.png", 2, true, true, false, true },
		{ "menu_bar_t", "Top bar", "menu_bar3.png", 2, true, true, false, true },
		{ "result_title", "Title", "#result_title.png", 3, true, true, false, true },
		{ "result_bg", "Result window (moves everything on it)", "", 4, false, false, false, true },
		{ "hero_half", "Hero portrait", "", 5, false, true, false, true },
		{ "list_bg", "List panel", "#list_bg.png", 5, true, true, false, true },
		{ "ally_list", "Your team list", "", 7, false, false, false, true },
		{ "enemy_list", "Enemy team list", "", 7, false, false, false, true },
		{ "time_bg", "Time box", "#time_bg.png", 6, true, true, false, true },
		{ "game_clock", "Time text", "", 7, false, true, false, true },
		{ "coin_bg", "Coin box", "#coin_bg.png", 6, true, true, false, true },
		{ "coin_ad", "Coin bonus icon", "#adExtra.png", 7, true, true, false, true },
		{ "coin_extra", "Coin bonus text", "", 7, false, true, false, true },
		{ "coin_reward", "Coin reward text", "", 7, false, true, false, true },
		{ "rank", "Rank", "", 7, false, true, false, true },
		{ "version", "Version text", "", 5, false, true, false, true },
	};
	return v;
}

int partIndex(const std::string &id)
{
	const auto &v = parts();
	for (size_t i = 0; i < v.size(); ++i)
		if (id == v[i].id)
			return (int)i;
	return -1;
}

bool partIsList(int p)
{
	if (p < 0 || p >= (int)parts().size())
		return false;
	const std::string id = parts()[p].id;
	return id == "ally_list" || id == "enemy_list";
}

bool validImage(const std::string &image)
{
	if (isFrameImage(image))
		return hud::validFrameName(image.substr(1));
	return hud::SpriteSkins::validRelPath(image);
}

namespace
{

std::string num(float v)
{
	char buf[48];
	std::snprintf(buf, sizeof(buf), "%.3f", v);
	std::string s = buf;
	if (s.find('.') != std::string::npos)
	{
		while (s.back() == '0')
			s.pop_back();
		if (s.back() == '.')
			s.pop_back();
	}
	return s.empty() || s == "-0" ? "0" : s;
}

// A C++ float literal: 5 -> 5.0f, 1.5 -> 1.5f
std::string fnum(float v)
{
	std::string s = num(v);
	if (s.find('.') == std::string::npos)
		s += ".0";
	return s + "f";
}

const char *outcomeName(int o) { return o == 0 ? "Victory" : "Defeat"; }

const char *modeName(int m) { return m == 0 ? "Normal" : (m == 1 ? "Duels" : (m == 2 ? "Arcade" : "OneVsOne")); }

int clampInt(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

bool findBlock(const std::string &text, size_t &begin, size_t &end)
{
	const size_t b = text.find(EditSet::kBeginMarker);
	if (b == std::string::npos)
		return false;
	const size_t e = text.find(EditSet::kEndMarker, b);
	if (e == std::string::npos)
		return false;
	begin = text.rfind('\n', b);
	begin = begin == std::string::npos ? 0 : begin + 1;
	end = e + std::string(EditSet::kEndMarker).size();
	return true;
}

} // namespace

EditSet::EditSet() : e_(parts().size()) {}

int EditSet::addCustom(CustomSprite c)
{
	std::set<std::string> used;
	for (const auto &o : custom_)
		used.insert(o.id);
	int n = 1;
	while (used.count("Custom" + std::to_string(n)))
		++n;
	c.id = "Custom" + std::to_string(n);
	custom_.push_back(c);
	return (int)custom_.size() - 1;
}

void EditSet::setCustom(int i, const CustomSprite &c)
{
	const std::string id = custom_[i].id;
	custom_[i] = c;
	custom_[i].id = id;
	for (Placement &p : custom_[i].place)
	{
		p.scale = std::max(0.01f, std::min(50.0f, p.scale));
		p.z = clampInt(p.z, -10000, 10000);
	}
}

void EditSet::useEverywhere(int i, Mode m, Outcome o)
{
	const Placement from = custom_[i].at(m, o);
	for (Placement &p : custom_[i].place)
		p = from;
}

void EditSet::setRows(int p, Mode m, Outcome o, const Rows &rows)
{
	if (!partIsList(p))
		return;
	Rows r = rows;
	r.kill = clampInt(r.kill, -200, 400);
	r.death = clampInt(r.death, -200, 400);
	r.flog = clampInt(r.flog, -200, 400);
	r.gear = clampInt(r.gear, -200, 400);
	r.gearStep = clampInt(r.gearStep, -200, 400);
	r.gap = clampInt(r.gap, -100, 200);
	r.bg = clampInt(r.bg, -200, 400);
	r.bgAlly = clampInt(r.bgAlly, -200, 400);
	e_[p][slot(m, o)].rows = r;
}

int EditSet::effectiveZ(int p, Mode m, Outcome o) const
{
	const PartEdit &e = e_[p][slot(m, o)];
	return e.hasZ ? e.z : parts()[p].z;
}

void EditSet::setOffset(int p, Mode m, Outcome o, float dx, float dy)
{
	e_[p][slot(m, o)].dx = dx;
	e_[p][slot(m, o)].dy = dy;
}

void EditSet::setScale(int p, Mode m, Outcome o, float scale)
{
	if (!parts()[p].scalable)
		return;
	e_[p][slot(m, o)].scale = std::max(0.01f, std::min(50.0f, scale));
}

void EditSet::setHidden(int p, Mode m, Outcome o, bool hidden)
{
	if (!parts()[p].hideable)
		return;
	e_[p][slot(m, o)].hidden = hidden;
}

void EditSet::setZ(int p, Mode m, Outcome o, int z)
{
	PartEdit &e = e_[p][slot(m, o)];
	e.hasZ = z != parts()[p].z;
	e.z = z;
}

bool EditSet::setImage(int p, Mode m, Outcome o, const std::string &image)
{
	if (!parts()[p].skinnable || !validImage(image))
		return false;
	e_[p][slot(m, o)].image = image;
	return true;
}

void EditSet::copyLayout(Mode fromMode, Outcome fromOutcome, Mode toMode, Outcome toOutcome)
{
	const bool bothArcade = fromMode == Mode::Arcade && toMode == Mode::Arcade;
	for (size_t i = 0; i < e_.size(); ++i)
	{
		if (parts()[i].arcadeOnly && !bothArcade) // the next stage button only exists in Arcade
			continue;
		e_[i][slot(toMode, toOutcome)] = e_[i][slot(fromMode, fromOutcome)];
	}
	for (CustomSprite &c : custom_)
	{
		// a sprite the source does not show has no meaningful placement to copy
		if (!c.inMode[(int)fromMode] || !c.onOutcome[(int)fromOutcome])
			continue;
		c.at(toMode, toOutcome) = c.at(fromMode, fromOutcome);
		// A sprite shown in the source has to be shown in the target too, or the copy would not be seen. The
		// switches belong to the whole sprite (not to one mode + outcome), so this can also show it elsewhere.
		if (c.inMode[(int)fromMode] && c.onOutcome[(int)fromOutcome])
		{
			c.inMode[(int)toMode] = true;
			c.onOutcome[(int)toOutcome] = true;
		}
	}
}

void EditSet::copyOutcome(Mode m, Outcome from, Outcome to)
{
	copyLayout(m, from, m, to);
}

void EditSet::copyMode(Outcome o, Mode from, Mode to)
{
	copyLayout(from, o, to, o);
}

bool EditSet::hasEdits(Mode m, Outcome o) const
{
	for (const auto &p : e_)
		if (!p[slot(m, o)].isDefault())
			return true;
	for (const auto &c : custom_)
		if (c.inMode[(int)m] && c.onOutcome[(int)o])
			return true;
	return false;
}

bool EditSet::isDefault() const
{
	for (const auto &p : e_)
		for (const auto &e : p)
			if (!e.isDefault())
				return false;
	return custom_.empty();
}

std::vector<std::string> EditSet::usedFiles() const
{
	std::set<std::string> s;
	for (const auto &p : e_)
		for (const auto &e : p)
			if (!e.image.empty() && !isFrameImage(e.image))
				s.insert(e.image);
	for (const auto &c : custom_)
		if (!isFrameImage(c.image))
			s.insert(c.image);
	return std::vector<std::string>(s.begin(), s.end());
}

std::string EditSet::generate(const std::string &eol) const
{
	std::string out;
	auto line = [&](const std::string &s) { out += s + eol; };

	line(kBeginMarker);
	line("// Generated by DebugTool.exe (game over editor). Edit the screen there: changes made by hand inside this");
	line("// block are overwritten on the next save. Moves are design units, Y up, from where the code puts the part.");
	line("// The \"// edit\" and \"// sprite\" lines are what the editor reads back; the tables below are what the game reads.");

	const auto &ps = parts();
	std::vector<std::string> rows;
	for (size_t p = 0; p < ps.size(); ++p)
		for (int o = 0; o < kOutcomeCount; ++o)
		for (int m = 0; m < kModeCount; ++m)
		{
			const PartEdit &e = e_[p][slot((Mode)m, (Outcome)o)];
			if (e.isDefault())
				continue;
			const Rows &r = e.rows;
			line(std::string("// edit ") + ps[p].id + " mode=" + modeName(m) + " outcome=" + outcomeName(o) + " dx=" + num(e.dx) + " dy=" + num(e.dy) + " z=" +
				 (e.hasZ ? std::to_string(e.z) : "-") + " image=" + (e.image.empty() ? "-" : e.image) + " scale=" + num(e.scale) +
				 " rows=" + std::to_string(r.kill) + "," + std::to_string(r.death) + "," + std::to_string(r.flog) + "," +
				 std::to_string(r.gear) + "," + std::to_string(r.gearStep) + "," + (r.hasGap ? std::to_string(r.gap) : "-") + "," +
				 std::to_string(r.bg) + "," + std::to_string(r.bgAlly) + " hidden=" + (e.hidden ? "1" : "0"));
			rows.push_back(std::string("\t{ \"") + ps[p].id + "\", " + std::to_string(m) + ", " + std::to_string(o) + ", " + fnum(e.dx) + ", " + fnum(e.dy) + ", " +
						   fnum(e.scale) + ", " + (e.hasZ ? "true" : "false") + ", " + std::to_string(e.z) + ", \"" + e.image + "\", " +
						   std::to_string(r.kill) + ", " + std::to_string(r.death) + ", " + std::to_string(r.flog) + ", " +
						   std::to_string(r.gear) + ", " + std::to_string(r.gearStep) + ", " + (r.hasGap ? "true" : "false") + ", " +
						   std::to_string(r.gap) + ", " + std::to_string(r.bg) + ", " + std::to_string(r.bgAlly) + ", " + (e.hidden ? "true" : "false") + " },");
		}

	std::vector<std::string> sprites;
	for (const CustomSprite &c : custom_)
	{
		std::string modes;
		for (int m = 0; m < kModeCount; ++m)
			modes += c.inMode[m] ? '1' : '0';
		std::string outcomes;
		for (int o = 0; o < kOutcomeCount; ++o)
			outcomes += c.onOutcome[o] ? '1' : '0';

		auto placement = [&](const Placement &p) -> std::string
		{
			return std::string(" anchor=") + hud::anchorCode(p.anchor) + " x=" + num(p.x) + " y=" + num(p.y) + " scale=" + num(p.scale) +
				   " z=" + std::to_string(p.z) + " flipx=" + (p.flipX ? "1" : "0") + " flipy=" + (p.flipY ? "1" : "0");
		};
		const Placement &base = c.at(Mode::Normal, Outcome::Victory);
		line("// sprite " + c.id + " name=" + c.name + " image=" + c.image + " modes=" + modes + " outcomes=" + outcomes + placement(base));
		for (int o = 0; o < kOutcomeCount; ++o)
			for (int m = 0; m < kModeCount; ++m)
			{
				const Placement &p = c.at((Mode)m, (Outcome)o);
				if (!(p == base)) // the sprite line above says it for every mode and outcome that is not listed here
					line("// place " + c.id + " mode=" + modeName(m) + " outcome=" + outcomeName(o) + placement(p));
				if (!c.inMode[m] || !c.onOutcome[o])
					continue;
				const int ai = (int)p.anchor;
				const float fx = ai % 3 == 0 ? 0.0f : (ai % 3 == 1 ? 0.5f : 1.0f);
				const float fy = ai / 3 == 0 ? 1.0f : (ai / 3 == 1 ? 0.5f : 0.0f); // Cocos: y up
				sprites.push_back(std::string("\t{ \"") + c.name + "\", \"" + c.image + "\", " + std::to_string(m) + ", " + std::to_string(o) + ", " + fnum(fx) +
								  ", " + fnum(fy) + ", " + fnum(p.x) + ", " + fnum(p.y) + ", " + fnum(p.scale) + ", " + std::to_string(p.z) + ", " +
								  (p.flipX ? "true" : "false") + ", " + (p.flipY ? "true" : "false") + " },");
			}
	}

	line("namespace GameOverLayout");
	line("{");
	line("struct Edit");
	line("{");
	line("\tconst char *id;");
	line("\tint mode;    // 0 Normal, 1 Duels, 2 Arcade, 3 OneVsOne");
	line("\tint outcome; // 0 victory, 1 defeat");
	line("\tfloat dx, dy, scale;");
	line("\tbool hasZ;");
	line("\tint z;");
	line("\tconst char *image; // \"\": the original");
	line("\tint kill, death, flog, gear, gearStep; // the team lists: distances inside a row");
	line("\tbool hasRowGap;                         // the team lists: pixels between two rows' pictures instead of the art's 25");
	line("\tint rowGap;");
	line("\tint rowBg, rowBgAlly;                 // the team lists: x of the row backgrounds (you / enemies, allies)");
	line("\tbool hidden; // the part is not shown");
	line("};");
	line("");
	line("static const Edit kEdits[] = {");
	for (const std::string &r : rows)
		line(r);
	line("\t{ nullptr, 0, 0, 0.0f, 0.0f, 1.0f, false, 0, \"\", 44, 24, 26, 22, 19, false, 1, 1, 1, false } // end of the table");
	line("};");
	line("");
	line("struct Sprite");
	line("{");
	line("\tconst char *name;");
	line("\tconst char *image; // \"#frame.png\" or an image file");
	line("\tint mode;          // 0 Normal, 1 Duels, 2 Arcade, 3 OneVsOne: one row per mode and outcome the sprite is shown in");
	line("\tint outcome;       // 0 victory, 1 defeat");
	line("\tfloat fx, fy;      // where on the screen x / y are measured from: 0, 0.5 or 1 of its width / height");
	line("\tfloat x, y, scale;");
	line("\tint z;");
	line("\tbool flipX, flipY;");
	line("};");
	line("");
	line("static const Sprite kSprites[] = {");
	for (const std::string &r : sprites)
		line(r);
	line("\t{ nullptr, \"\", 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0, false, false } // end of the table");
	line("};");
	line("} // namespace GameOverLayout");
	out += kEndMarker;
	return out;
}

bool EditSet::parse(const std::string &fileText, std::vector<std::string> &warnings)
{
	size_t b = 0, e = 0;
	if (!findBlock(fileText, b, e))
	{
		warnings.push_back("GameOver.cpp has no GAMEOVERLAYOUT:BEGIN / GAMEOVERLAYOUT:END block.");
		return false;
	}
	const std::string block = fileText.substr(b, e - b);
	EditSet parsed;

	// "rows=" is new: blocks written before it still load
	static const std::regex editRe(
		R"(//\s*edit\s+(\w+)\s+mode=(Normal|Duels|Arcade|OneVsOne)(?:\s+outcome=(Victory|Defeat))?\s+dx=(-?[0-9.]+)\s+dy=(-?[0-9.]+)\s+z=(-?\d+|-)\s+image=(\S+)\s+scale=([0-9.]+)(?:\s+rows=(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+|-)(?:,(-?\d+),(-?\d+))?)?(?:\s+hidden=([01]))?)");
	for (auto it = std::sregex_iterator(block.begin(), block.end(), editRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		const int p = partIndex(m[1]);
		if (p < 0 && (m[1] == "close_btn" || m[1] == "start_btn"))
			continue; // replaced by the exit / continue button sprites
		if (p < 0)
		{
			warnings.push_back("GAMEOVERLAYOUT block: unknown part '" + m[1].str() + "' was dropped.");
			continue;
		}
		const Mode mode = m[2] == "Normal" ? Mode::Normal : (m[2] == "Duels" ? Mode::Duel : (m[2] == "Arcade" ? Mode::Arcade : Mode::OneVsOne));
		// blocks written before victory / defeat had their own layouts have no outcome=: the line counts for both
		for (int o = 0; o < kOutcomeCount; ++o)
		{
			if (m[3].matched && m[3] != outcomeName(o))
				continue;
			const Outcome oc = (Outcome)o;
			parsed.setOffset(p, mode, oc, std::strtof(m[4].str().c_str(), nullptr), std::strtof(m[5].str().c_str(), nullptr));
			if (m[6] != "-")
				parsed.setZ(p, mode, oc, std::atoi(m[6].str().c_str()));
			parsed.setScale(p, mode, oc, std::strtof(m[8].str().c_str(), nullptr));
			if (m[9].matched)
			{
				Rows r;
				r.kill = std::atoi(m[9].str().c_str());
				r.death = std::atoi(m[10].str().c_str());
				r.flog = std::atoi(m[11].str().c_str());
				r.gear = std::atoi(m[12].str().c_str());
				r.gearStep = std::atoi(m[13].str().c_str());
				r.hasGap = m[14] != "-";
				r.gap = r.hasGap ? std::atoi(m[14].str().c_str()) : 1;
				if (m[15].matched) // blocks from before the row backgrounds keep the default
				{
					r.bg = std::atoi(m[15].str().c_str());
					r.bgAlly = std::atoi(m[16].str().c_str());
				}
				parsed.setRows(p, mode, oc, r);
			}
			if (m[17].matched)
				parsed.setHidden(p, mode, oc, m[17] == "1");
			if (m[7] != "-" && !parsed.setImage(p, mode, oc, m[7]))
				warnings.push_back("GAMEOVERLAYOUT block: the image of '" + m[1].str() + "' was dropped.");
		}
	}

	// modes= has 4 digits now; the 3 digit lines of the first version (Normal, Duels, Arcade) load as well. The
	// anchor / x / y ... on the sprite line are its placement everywhere; "// place" lines (below) give another one to a
	// single mode and outcome.
	static const std::regex spriteRe(
		R"(//\s*sprite\s+(\w+)\s+name=(\S+)\s+image=(\S+)\s+modes=([01]{3,4})(?:\s+outcomes=([01]{2}))?\s+anchor=(\w+)\s+x=(-?[0-9.]+)\s+y=(-?[0-9.]+)\s+scale=([0-9.]+)\s+z=(-?\d+)\s+flipx=([01])\s+flipy=([01]))");
	for (auto it = std::sregex_iterator(block.begin(), block.end(), spriteRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		CustomSprite c;
		c.name = m[2];
		c.image = m[3];
		const std::string modes = m[4];
		for (int k = 0; k < kModeCount; ++k)
			c.inMode[k] = k < (int)modes.size() ? modes[k] == '1' : true;
		if (m[5].matched)
			for (int k = 0; k < kOutcomeCount; ++k)
				c.onOutcome[k] = m[5].str()[k] == '1';
		Placement base;
		base.x = std::strtof(m[7].str().c_str(), nullptr);
		base.y = std::strtof(m[8].str().c_str(), nullptr);
		base.scale = std::strtof(m[9].str().c_str(), nullptr);
		base.z = std::atoi(m[10].str().c_str());
		base.flipX = m[11] == "1";
		base.flipY = m[12] == "1";
		if (!validImage(c.image) || !hud::anchorFromCode(m[6], base.anchor))
		{
			warnings.push_back("GAMEOVERLAYOUT block: the sprite '" + c.name + "' could not be read and was dropped.");
			continue;
		}
		c.place.fill(base);
		const int i = parsed.addCustom(c);
		parsed.setCustom(i, c);
		bool taken = false; // keep the id the file had when it is free
		for (int k = 0; k < parsed.customCount(); ++k)
			taken = taken || (k != i && parsed.custom_[k].id == m[1].str());
		if (!taken)
			parsed.custom_[i].id = m[1];
	}

	static const std::regex placeRe(
		R"(//\s*place\s+(\w+)\s+mode=(Normal|Duels|Arcade|OneVsOne)\s+outcome=(Victory|Defeat)\s+anchor=(\w+)\s+x=(-?[0-9.]+)\s+y=(-?[0-9.]+)\s+scale=([0-9.]+)\s+z=(-?\d+)\s+flipx=([01])\s+flipy=([01]))");
	for (auto it = std::sregex_iterator(block.begin(), block.end(), placeRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		CustomSprite *target = nullptr;
		for (CustomSprite &c : parsed.custom_)
			if (c.id == m[1].str())
				target = &c;
		Placement p;
		if (!target || !hud::anchorFromCode(m[4], p.anchor))
		{
			warnings.push_back("GAMEOVERLAYOUT block: a placement of the sprite '" + m[1].str() + "' was dropped.");
			continue;
		}
		p.x = std::strtof(m[5].str().c_str(), nullptr);
		p.y = std::strtof(m[6].str().c_str(), nullptr);
		p.scale = std::strtof(m[7].str().c_str(), nullptr);
		p.z = std::atoi(m[8].str().c_str());
		p.flipX = m[9] == "1";
		p.flipY = m[10] == "1";
		const Mode mode = m[2] == "Normal" ? Mode::Normal : (m[2] == "Duels" ? Mode::Duel : (m[2] == "Arcade" ? Mode::Arcade : Mode::OneVsOne));
		target->at(mode, m[3] == "Victory" ? Outcome::Victory : Outcome::Defeat) = p;
	}
	for (int i = 0; i < parsed.customCount(); ++i)
		parsed.setCustom(i, parsed.custom_[i]); // the same limits as an edit in the editor
	*this = parsed;
	return true;
}

bool EditSet::replaceBlock(std::string &fileText, const std::string &block)
{
	size_t b = 0, e = 0;
	if (!findBlock(fileText, b, e))
		return false;
	fileText.replace(b, e - b, block);
	return true;
}

bool EditSet::hasBlock(const std::string &fileText)
{
	size_t b = 0, e = 0;
	return findBlock(fileText, b, e);
}

} // namespace gov
