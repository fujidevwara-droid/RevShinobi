#include "SelectEdits.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <regex>
#include <set>

#include "SpriteSkins.h"

namespace sel
{

const char *EditSet::kBeginMarker = "-- SELECTEDIT:BEGIN";
const char *EditSet::kEndMarker = "-- SELECTEDIT:END";

const std::vector<PartDef> &parts()
{
	static const std::vector<PartDef> v = {
		// id            title                  image                  z    move   skin   z
		{ "bg", "Background", "blue_bg.png", -5, false, true, true },
		{ "gold_left", "Gold bar (left)", "#gold_left.png", 1, true, true, true },
		{ "gold_right", "Gold bar (right)", "#gold_right.png", 1, true, true, true },
		{ "cloud_left", "Cloud (left)", "#cloud.png", 2, true, true, true },
		{ "cloud_right", "Cloud (right)", "#cloud.png", 2, true, true, true },
		{ "cloud_top", "Cloud (top)", "#cloud_top.png", 1, true, true, true },
		{ "menu_bar_b", "Menu bar (bottom)", "menu_bar2.png", 2, false, true, true },
		{ "menu_bar_t", "Menu bar (top)", "menu_bar3.png", 2, false, true, true },
		{ "title", "Title", "#hcmode_title.png", 3, true, true, true },
		{ "page_menu", "Page buttons", "", 10, true, false, true },
		{ "ranking", "Ranking button", "#ranking_btn.png", 5, true, true, true },
		{ "start", "Start button", "#start_btn.png", 5, true, true, true },
		{ "skill", "Skill button", "#skill_btn.png", 5, true, true, true },
		{ "switch", "Skin switch button", "#switch_btn.png", 5, true, true, true },
		{ "team_slots", "Team slots", "", 50, true, false, true },
		{ "team_bg", "Team background", "#team_bg.png", 0, false, true, false },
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

bool validImage(const std::string &image)
{
	if (isFrameImage(image))
		return hud::validFrameName(image.substr(1));
	return hud::SpriteSkins::validRelPath(image);
}

EditSet::EditSet() { e_.resize(parts().size()); }

int EditSet::effectiveZ(int p, Mode m) const
{
	const PartEdit &e = e_[p][(int)m];
	return e.hasZ ? e.z : parts()[p].z;
}

void EditSet::setOffset(int p, Mode m, float dx, float dy)
{
	if (!parts()[p].movable)
		return;
	PartEdit &e = e_[p][(int)m];
	e.dx = std::max(-3000.0f, std::min(3000.0f, dx));
	e.dy = std::max(-3000.0f, std::min(3000.0f, dy));
}

void EditSet::setZ(int p, Mode m, int z)
{
	if (!parts()[p].zEditable)
		return;
	PartEdit &e = e_[p][(int)m];
	z = std::max(-10000, std::min(10000, z));
	e.hasZ = z != parts()[p].z;
	e.z = e.hasZ ? z : 0;
}

bool EditSet::setImage(int p, Mode m, const std::string &image)
{
	if (!parts()[p].skinnable || !validImage(image))
		return false;
	e_[p][(int)m].image = image;
	return true;
}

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
	custom_[i].scale = std::max(0.01f, std::min(50.0f, custom_[i].scale));
	custom_[i].z = std::max(-10000, std::min(10000, custom_[i].z));
}

bool EditSet::isDefault() const
{
	if (!custom_.empty())
		return false;
	for (const auto &p : e_)
		for (const auto &e : p)
			if (!e.isDefault())
				return false;
	return true;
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

const char *modeCode(int m) { return m == 0 ? "Normal" : (m == 1 ? "Duels" : "OneVsOne"); }

// the Lua condition of a game mode
const char *modeCond(int m)
{
	return m == 0 ? "not self.isArenaMode and not self.is1v1Mode" : (m == 1 ? "self.isArenaMode" : "self.is1v1Mode");
}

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

float fracX(hud::Anchor a)
{
	const int i = (int)a % 3;
	return i == 0 ? 0.0f : (i == 1 ? 0.5f : 1.0f);
}
float fracY(hud::Anchor a)
{
	const int i = (int)a / 3;
	return i == 0 ? 1.0f : (i == 1 ? 0.5f : 0.0f);
}

} // namespace

std::string EditSet::generate(const std::string &eol) const
{
	std::string out;
	auto line = [&](const std::string &s) { out += s; out += eol; };
	const auto &ps = parts();

	line(kBeginMarker);
	line("-- Generated by DebugTool.exe (Select screen editor). Do not edit by hand: the block is rewritten on every save.");
	line("-- Normal, Duels / Arcade and 1 vs 1 are separate. An image is '#frame.png' (a frame of a plist the game loads)");
	line("-- or an image file of the Resources folder. With nothing edited the three methods below change nothing.");
	for (int m = 0; m < kModeCount; ++m)
		for (size_t p = 0; p < ps.size(); ++p)
		{
			const PartEdit &e = e_[p][m];
			if (e.isDefault())
				continue;
			line(std::string("-- edit ") + ps[p].id + " mode=" + modeCode(m) + " dx=" + num(e.dx) + " dy=" + num(e.dy) +
				 " z=" + (e.hasZ ? std::to_string(e.z) : "-") + " image=" + (e.image.empty() ? "-" : e.image));
		}
	for (const CustomSprite &c : custom_)
		line("-- sprite " + c.id + " name=" + c.name + " image=" + c.image + " modes=" + (c.inMode[0] ? "1" : "0") +
			 (c.inMode[1] ? "1" : "0") + (c.inMode[2] ? "1" : "0") + " anchor=" + hud::anchorCode(c.anchor) + " x=" + num(c.x) +
			 " y=" + num(c.y) + " scale=" + num(c.scale) + " z=" + std::to_string(c.z) + " flipx=" + (c.flipX ? "1" : "0") +
			 " flipy=" + (c.flipY ? "1" : "0"));
	line("");

	// SelectLayer:skin(id, default): the image of a part
	line("function SelectLayer:skin(id, default)");
	for (int m : { 1, 2, 0 })
	{
		line(std::string(m == 1 ? "    if " : (m == 2 ? "    elseif " : "    else")) + (m == 0 ? "" : (m == 1 ? "self.isArenaMode then" : "self.is1v1Mode then")));
		for (size_t p = 0; p < ps.size(); ++p)
			if (!e_[p][m].image.empty())
				line(std::string("        if id == '") + ps[p].id + "' then return '" + e_[p][m].image + "' end");
	}
	line("    end");
	line("    return default");
	line("end");
	line("");

	// SelectLayer:adjust(id, node, z): move and z order of a part; returns the z order
	line("function SelectLayer:adjust(id, node, z)");
	line("    local dx, dy = 0, 0");
	for (int m : { 1, 2, 0 })
	{
		line(std::string(m == 1 ? "    if " : (m == 2 ? "    elseif " : "    else")) + (m == 0 ? "" : (m == 1 ? "self.isArenaMode then" : "self.is1v1Mode then")));
		for (size_t p = 0; p < ps.size(); ++p)
		{
			const PartEdit &e = e_[p][m];
			const bool move = e.dx != 0 || e.dy != 0;
			if (!move && !e.hasZ)
				continue;
			std::string body;
			if (move && e.hasZ)
				body = "dx, dy, z = " + num(e.dx) + ", " + num(e.dy) + ", " + std::to_string(e.z);
			else if (move)
				body = "dx, dy = " + num(e.dx) + ", " + num(e.dy);
			else
				body = "z = " + std::to_string(e.z);
			line(std::string("        if id == '") + ps[p].id + "' then " + body + " end");
		}
	}
	line("    end");
	line("    if dx ~= 0 or dy ~= 0 then");
	line("        node:setPosition(node:getPositionX() + dx, node:getPositionY() + dy)");
	line("    end");
	line("    return z");
	line("end");
	line("");

	// SelectLayer:addCustomSprites(): the sprites added in the editor
	line("function SelectLayer:addCustomSprites()");
	if (!custom_.empty())
		line("    local width, height = display.width, display.height");
	for (const CustomSprite &c : custom_)
	{
		if (!c.inMode[0] && !c.inMode[1] && !c.inMode[2])
			continue;
		line("    -- " + c.name + " (" + c.id + ")");
		std::string cond;
		if (!(c.inMode[0] && c.inMode[1] && c.inMode[2]))
			for (int m = 0; m < kModeCount; ++m)
				if (c.inMode[m])
					cond += (cond.empty() ? "" : " or ") + std::string("(") + modeCond(m) + ")";
		const std::string in = cond.empty() ? "    " : "        ";
		if (!cond.empty())
			line("    if " + cond + " then");
		line(in + "local sprite = display.newSprite('" + c.image + "')");
		line(in + "if sprite then");
		line(in + "    sprite:setPosition(width * " + num(fracX(c.anchor)) + " + " + num(c.x) + ", height * " + num(fracY(c.anchor)) + " + " + num(c.y) + ")");
		if (c.scale != 1)
			line(in + "    sprite:setScale(" + num(c.scale) + ")");
		if (c.flipX)
			line(in + "    sprite:setFlipX(true)");
		if (c.flipY)
			line(in + "    sprite:setFlipY(true)");
		line(in + "    self:addChild(sprite, " + std::to_string(c.z) + ")");
		line(in + "end");
		if (!cond.empty())
			line("    end");
	}
	if (custom_.empty())
		line("    -- no sprites added");
	line("end");
	out += kEndMarker;
	return out;
}

bool EditSet::parse(const std::string &fileText, std::vector<std::string> &warnings)
{
	size_t b = 0, e = 0;
	if (!findBlock(fileText, b, e))
	{
		warnings.push_back("SelectLayer.lua has no SELECTEDIT:BEGIN / SELECTEDIT:END block.");
		return false;
	}
	const std::string block = fileText.substr(b, e - b);
	EditSet parsed;

	static const std::regex editRe(
		R"(--\s*edit\s+(\w+)\s+mode=(Normal|Duels|OneVsOne)\s+dx=(-?[0-9.]+)\s+dy=(-?[0-9.]+)\s+z=(-?\d+|-)\s+image=(\S+))");
	for (auto it = std::sregex_iterator(block.begin(), block.end(), editRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		const int p = partIndex(m[1]);
		if (p < 0)
		{
			warnings.push_back("SELECTEDIT block: unknown part '" + m[1].str() + "' was dropped.");
			continue;
		}
		const Mode mode = m[2] == "Normal" ? Mode::Normal : (m[2] == "Duels" ? Mode::Duel : Mode::OneVsOne);
		parsed.setOffset(p, mode, std::strtof(m[3].str().c_str(), nullptr), std::strtof(m[4].str().c_str(), nullptr));
		if (m[5] != "-")
			parsed.setZ(p, mode, std::atoi(m[5].str().c_str()));
		if (m[6] != "-" && !parsed.setImage(p, mode, m[6]))
			warnings.push_back("SELECTEDIT block: the image of '" + m[1].str() + "' was dropped.");
	}

	static const std::regex spriteRe(
		R"(--\s*sprite\s+(\w+)\s+name=(\S+)\s+image=(\S+)\s+modes=([01])([01])([01])\s+anchor=(\w+)\s+x=(-?[0-9.]+)\s+y=(-?[0-9.]+)\s+scale=([0-9.]+)\s+z=(-?\d+)\s+flipx=([01])\s+flipy=([01]))");
	for (auto it = std::sregex_iterator(block.begin(), block.end(), spriteRe); it != std::sregex_iterator(); ++it)
	{
		const std::smatch &m = *it;
		CustomSprite c;
		c.name = m[2];
		c.image = m[3];
		c.inMode = { m[4] == "1", m[5] == "1", m[6] == "1" };
		c.x = std::strtof(m[8].str().c_str(), nullptr);
		c.y = std::strtof(m[9].str().c_str(), nullptr);
		c.scale = std::strtof(m[10].str().c_str(), nullptr);
		c.z = std::atoi(m[11].str().c_str());
		c.flipX = m[12] == "1";
		c.flipY = m[13] == "1";
		if (!validImage(c.image) || !hud::anchorFromCode(m[7], c.anchor))
		{
			warnings.push_back("SELECTEDIT block: the sprite '" + c.name + "' could not be read and was dropped.");
			continue;
		}
		const int i = parsed.addCustom(c);
		parsed.setCustom(i, c);
		bool taken = false; // keep the id the file had when it is free
		for (int k = 0; k < parsed.customCount(); ++k)
			taken = taken || (k != i && parsed.custom_[k].id == m[1].str());
		if (!taken)
			parsed.custom_[i].id = m[1];
	}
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

} // namespace sel
