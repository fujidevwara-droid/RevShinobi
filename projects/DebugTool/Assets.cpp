#include "Assets.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

#include "tinyxml2.h"

namespace fs = std::filesystem;
using namespace tinyxml2;

namespace hud
{

std::string readTextFile(const fs::path &path, bool *ok)
{
	std::ifstream f(path, std::ios::binary);
	if (!f)
	{
		if (ok)
			*ok = false;
		return std::string();
	}
	std::ostringstream ss;
	ss << f.rdbuf();
	if (ok)
		*ok = true;
	return ss.str();
}

namespace
{

// Numbers of a cocos string such as "{{918,1},{106,89}}" or "{0.26,0.5}".
std::vector<float> numbersIn(const char *s)
{
	std::vector<float> out;
	if (!s)
		return out;
	const char *p = s;
	while (*p)
	{
		if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '.')
		{
			char *end = nullptr;
			const float v = std::strtof(p, &end);
			if (end == p)
			{
				++p;
				continue;
			}
			out.push_back(v);
			p = end;
		}
		else
		{
			++p;
		}
	}
	return out;
}

// plist <dict>: the value element that follows <key>name</key>.
const XMLElement *dictValue(const XMLElement *dict, const char *name)
{
	if (!dict)
		return nullptr;
	for (const XMLElement *e = dict->FirstChildElement(); e; e = e->NextSiblingElement())
	{
		if (std::string(e->Name()) == "key" && e->GetText() && std::string(e->GetText()) == name)
			return e->NextSiblingElement();
	}
	return nullptr;
}

std::vector<float> dictNumbers(const XMLElement *dict, const char *name)
{
	const XMLElement *v = dictValue(dict, name);
	return v ? numbersIn(v->GetText()) : std::vector<float>();
}

bool dictBool(const XMLElement *dict, const char *name)
{
	const XMLElement *v = dictValue(dict, name);
	return v && std::string(v->Name()) == "true";
}

} // namespace

bool Atlases::loadPlist(const fs::path &plist, std::string &error)
{
	bool ok = false;
	const std::string text = readTextFile(plist, &ok);
	if (!ok)
	{
		error = "cannot read " + plist.string();
		return false;
	}
	XMLDocument doc;
	if (doc.Parse(text.c_str(), text.size()) != XML_SUCCESS)
	{
		error = "cannot parse " + plist.string();
		return false;
	}
	const XMLElement *root = doc.FirstChildElement("plist");
	const XMLElement *top = root ? root->FirstChildElement("dict") : nullptr;
	const XMLElement *frames = dictValue(top, "frames");
	if (!frames)
	{
		error = "no frames in " + plist.string();
		return false;
	}

	int format = 0;
	if (const XMLElement *meta = dictValue(top, "metadata"))
		if (const XMLElement *f = dictValue(meta, "format"))
			format = f->GetText() ? std::atoi(f->GetText()) : 0;

	// The texture has the name of the plist (the engine derives it the same way).
	fs::path image = plist;
	image.replace_extension(".png");
	if (!fs::exists(image))
	{
		if (const XMLElement *meta = dictValue(top, "metadata"))
		{
			for (const char *key : { "realTextureFileName", "textureFileName" })
			{
				if (const XMLElement *t = dictValue(meta, key))
				{
					if (t->GetText())
					{
						fs::path alt = plist.parent_path() / t->GetText();
						if (fs::exists(alt))
						{
							image = alt;
							break;
						}
					}
				}
			}
		}
	}
	const int atlas = (int)images_.size();
	images_.push_back(image);

	// Frames are <key>name</key><dict>...</dict> pairs.
	for (const XMLElement *k = frames->FirstChildElement(); k; k = k->NextSiblingElement())
	{
		if (std::string(k->Name()) != "key" || !k->GetText())
			continue;
		const XMLElement *d = k->NextSiblingElement();
		if (!d)
			break;

		Frame f;
		f.name = k->GetText();
		f.atlas = atlas;

		if (format == 3)
		{
			// Same reading as CCSpriteFrameCache::addSpriteFramesWithDictionary. This engine
			// reinterprets the TexturePacker "anchor" as a pixel offset: (anchor - 0.5) * 100.
			const auto size = dictNumbers(d, "spriteSize");
			const auto off = dictNumbers(d, "spriteOffset");
			const auto src = dictNumbers(d, "spriteSourceSize");
			const auto rect = dictNumbers(d, "textureRect");
			const auto anchor = dictNumbers(d, "anchor");
			if (size.size() < 2 || src.size() < 2 || rect.size() < 2)
				continue;
			f.x = rect[0];
			f.y = rect[1];
			f.w = size[0];
			f.h = size[1];
			f.rotated = dictBool(d, "textureRotated");
			f.srcW = src[0];
			f.srcH = src[1];
			if (anchor.size() >= 2)
			{
				f.offX = (anchor[0] - 0.5f) * 100.0f;
				f.offY = (anchor[1] - 0.5f) * 100.0f;
			}
			else if (off.size() >= 2)
			{
				f.offX = off[0];
				f.offY = off[1];
			}
		}
		else if (format == 1 || format == 2)
		{
			const auto rect = dictNumbers(d, "frame");
			const auto off = dictNumbers(d, "offset");
			const auto src = dictNumbers(d, "sourceSize");
			if (rect.size() < 4 || src.size() < 2)
				continue;
			f.x = rect[0];
			f.y = rect[1];
			f.w = rect[2];
			f.h = rect[3];
			f.rotated = format == 2 && dictBool(d, "rotated");
			f.srcW = src[0];
			f.srcH = src[1];
			if (off.size() >= 2)
			{
				f.offX = off[0];
				f.offY = off[1];
			}
		}
		else
		{
			continue; // format 0 is not used by this game
		}

		frames_.emplace(f.name, f); // first loaded wins
	}
	return true;
}

bool Atlases::load(const fs::path &resourceDir, std::string &error)
{
	std::vector<fs::path> plists;
	for (const char *name : { "UI.plist", "Map.plist", "Report.plist" })
		plists.push_back(resourceDir / name);

	std::error_code ec;
	std::vector<fs::path> others;
	for (const auto &entry : fs::directory_iterator(resourceDir, ec))
	{
		if (entry.path().extension() != ".plist")
			continue;
		const std::string n = entry.path().filename().string();
		if (n == "UI.plist" || n == "Map.plist" || n == "Report.plist")
			continue;
		others.push_back(entry.path());
	}
	std::sort(others.begin(), others.end());
	plists.insert(plists.end(), others.begin(), others.end());

	int loaded = 0;
	std::string firstError;
	for (const auto &p : plists)
	{
		std::string e;
		if (!fs::exists(p) || !fs::exists(fs::path(p).replace_extension(".png")))
			continue; // e.g. atlases shipped as .pvr.ccz are not needed by the HUD
		if (loadPlist(p, e))
			++loaded;
		else if (firstError.empty())
			firstError = e;
	}
	if (loaded == 0)
	{
		error = firstError.empty() ? "no sprite atlases found in " + resourceDir.string() : firstError;
		return false;
	}
	return true;
}

const Frame *Atlases::find(const std::string &name) const
{
	auto it = frames_.find(name);
	return it == frames_.end() ? nullptr : &it->second;
}

std::vector<const Frame *> Atlases::allFrames() const
{
	std::vector<const Frame *> v;
	for (const auto &kv : frames_)
		v.push_back(&kv.second);
	std::sort(v.begin(), v.end(), [](const Frame *a, const Frame *b) {
		return a->atlas != b->atlas ? a->atlas < b->atlas : a->name < b->name;
	});
	return v;
}

const Frame *Atlases::findAny(const std::string &alternatives) const
{
	size_t start = 0;
	while (start <= alternatives.size())
	{
		size_t bar = alternatives.find('|', start);
		if (bar == std::string::npos)
			bar = alternatives.size();
		if (const Frame *f = find(alternatives.substr(start, bar - start)))
			return f;
		start = bar + 1;
	}
	return nullptr;
}

std::vector<std::string> Atlases::characters() const
{
	std::set<std::string> out;
	const std::string suffix = "_avator.png";
	for (const auto &kv : frames_)
	{
		const std::string &n = kv.first;
		if (n.size() > suffix.size() && n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0)
		{
			const std::string c = n.substr(0, n.size() - suffix.size());
			if (find(c + "_skill1.png") && find(c + "_rp.png") && find(c + "_rpf.png"))
				out.insert(c);
		}
	}
	return std::vector<std::string>(out.begin(), out.end());
}

// ---------------------------------------------------------------------------------------
// BMFont (text format)
// ---------------------------------------------------------------------------------------

namespace
{
// value of key=value in a .fnt line, or fallback
int fntInt(const std::string &line, const char *key, int fallback = 0)
{
	const std::string k = std::string(" ") + key + "=";
	const size_t p = line.find(k);
	if (p == std::string::npos)
		return fallback;
	return std::atoi(line.c_str() + p + k.size());
}
} // namespace

bool BmFont::load(const fs::path &fntFile)
{
	bool ok = false;
	const std::string text = readTextFile(fntFile, &ok);
	if (!ok)
		return false;

	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.rfind("common ", 0) == 0)
		{
			lineHeight_ = fntInt(line, "lineHeight");
		}
		else if (line.rfind("page ", 0) == 0)
		{
			const size_t q1 = line.find("file=\"");
			if (q1 != std::string::npos)
			{
				const size_t s = q1 + 6;
				const size_t q2 = line.find('"', s);
				if (q2 != std::string::npos)
					image_ = fntFile.parent_path() / line.substr(s, q2 - s);
			}
		}
		else if (line.rfind("char ", 0) == 0)
		{
			BmGlyph g;
			const int id = fntInt(line, "id", -1);
			g.x = fntInt(line, "x");
			g.y = fntInt(line, "y");
			g.w = fntInt(line, "width");
			g.h = fntInt(line, "height");
			g.xoff = fntInt(line, "xoffset");
			g.yoff = fntInt(line, "yoffset");
			g.xadvance = fntInt(line, "xadvance");
			if (id >= 0)
				glyphs_[id] = g;
		}
	}
	return !glyphs_.empty() && !image_.empty();
}

const BmGlyph *BmFont::glyph(int code) const
{
	auto it = glyphs_.find(code);
	return it == glyphs_.end() ? nullptr : &it->second;
}

float BmFont::textWidth(const std::string &text) const
{
	float w = 0;
	for (unsigned char c : text)
		if (const BmGlyph *g = glyph(c))
			w += (float)g->xadvance;
	return w;
}

} // namespace hud
