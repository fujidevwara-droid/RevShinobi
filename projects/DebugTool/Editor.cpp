// Editor.cpp - HUD layout editor. See Editor.h.
//
// What it does: shows the in-game HUD (sprites, fonts and positions read from the game's own
// resources) for a chosen platform / game mode / screen shape, lets you drag every element
// around, and writes the result into the HUDLAYOUT block of HudLayer.cpp.

#define NOMINMAX
#include <algorithm>
using std::max; // GDI+ headers call min/max unqualified
using std::min;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commdlg.h>

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Assets.h"
#include "PanelScroll.h"
#include <set>
#include "BarModes.h"
#include "Editor.h"
#include "HudModel.h"
#include "SpriteSkins.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")

namespace fs = std::filesystem;
namespace gp = Gdiplus;

namespace editor
{
namespace
{

// ---------------------------------------------------------------------------------------
// Constants and state
// ---------------------------------------------------------------------------------------

constexpr float kTopBar = 46.0f;
constexpr float kStatusBar = 26.0f;
constexpr float kPreviewH = 36.0f; // bar preview strip under the canvas
constexpr int kPrevCount = 6;      // HP, CKR, enemy HP, enemy CKR, max HP, chakra bars
constexpr float kPanelW = 320.0f;
constexpr float kRowH = 22.0f;
constexpr float kCanvasMargin = 24.0f;

struct AspectPreset
{
	const wchar_t *name;
	float ratio;
};
const AspectPreset kAspects[] = {
	{ L"4:3", 4.0f / 3.0f },
	{ L"16:10", 16.0f / 10.0f },
	{ L"16:9", 16.0f / 9.0f },
	{ L"2:1 (18:9)", 2.0f },
	{ L"19.5:9", 19.5f / 9.0f },
	{ L"20:9", 20.0f / 9.0f },
	{ L"21:9", 21.0f / 9.0f },
};
constexpr int kAspectCount = (int)(sizeof(kAspects) / sizeof(kAspects[0]));

const int kSnapSteps[] = { 0, 1, 2, 4, 5, 10 };
constexpr int kSnapCount = (int)(sizeof(kSnapSteps) / sizeof(kSnapSteps[0]));

// Characters used to fill the {P} {A1} ... placeholders of the catalog.
struct Preview
{
	std::string player = "Naruto", bench1 = "Sakura", bench2 = "Kakashi";
	std::string enemy = "Sasuke", ebench1 = "Itachi", ebench2 = "Deidara";
};

enum MenuId
{
	ID_PLATFORM = 1000, // +0 desktop, +1 mobile
	ID_MODE = 1010,     // +0 normal, +1 duel
	ID_ASPECT = 1100,   // + index
	ID_SNAP = 1200,     // + index
	ID_GRID = 1300,
	ID_LABELS = 1301,
	ID_ANCHORS = 1302,
	ID_AUTOANCHOR = 1303,
	ID_RESET_ELEM = 1310,
	ID_RESET_ALL = 1311,
	ID_OPEN_FILE = 1320,
	ID_MAIN_MENU = 1330,
	ID_BAR = 1400, // + bar * 16 + BarItem
};

enum BarItem
{
	BARI_ROTATE = 0,
	BARI_SCALE,
	BARI_AXIS_X,
	BARI_AXIS_Y,
	BARI_ANCHOR0, // + 0..2
};

enum Button
{
	BTN_NONE = -1,
	BTN_CONFIG = 0,
	BTN_SAVE,
	BTN_RELOAD,
	BTN_UNDO,
	BTN_REDO,
	BTN_RESET,
	BTN_FOLLOW,
	BTN_SKIN_PICK,  // Sprite image: choose a replacement image
	BTN_SKIN_RESET, // Sprite image: back to the game's own image
	BTN_SKIN_FRAME, // Sprite image: use a frame of a game atlas
	BTN_ADD_SPRITE, // top bar: add a custom sprite
	BTN_SPR_FLIPX,  // custom sprite buttons
	BTN_SPR_FLIPY,
	BTN_SPR_NORMAL, // shown in the normal modes
	BTN_SPR_DUEL,   // shown in Duels / Arcade
	BTN_SPR_IMAGE,
	BTN_SPR_DELETE,
	BTN_SPR_FRAME,  // custom sprite: use a frame of a game atlas
	BTN_ADD_FRAME,  // top bar: add a custom sprite from a game atlas
	BTN_COUNT
};

struct ListRow
{
	bool header = false;
	int elem = -1;
	std::wstring text;
	std::string group; // headers: the group a click opens / closes
};

struct Geo
{
	float posX = 0, posY = 0; // node position, design units, Y up
	float cw = 0, ch = 0;     // content size (unscaled)
	float scale = 1;
	float pivX = 0, pivY = 0;
};

struct Editor
{
	HWND hwnd = nullptr;
	ULONG_PTR gdiToken = 0;
	int cw = 0, ch = 0;

	// files
	fs::path hudCpp;
	fs::path resDir;
	hud::Atlases atlases;
	bool atlasesOk = false;
	Preview preview;

	// model
	hud::Layout layout;
	std::string savedBlock;
	std::vector<hud::Layout> undo, redo;
	bool fileHasBlock = false;

	// HP / CKR bar update modes (HUDBARS block of HudLayer.cpp)
	hud::BarModes bars;
	std::string savedBars;
	bool fileHasBars = false;

	// Sprite image replacements per game mode (HUDSKINS block of HudLayer.cpp). skinSources holds the
	// images picked in this session that are not in the Resources folder yet (relative path -> the file
	// chosen); they are copied there on save.
	hud::SpriteSkins skins;
	std::string savedSkins;
	bool fileHasSkins = false;
	std::map<std::string, fs::path> skinSources;
	// Custom sprites (HUDSPRITES block): they live in `layout` (so undo covers them); this is the saved state.
	std::string savedCustom;
	bool fileHasCustom = false;
	std::map<std::string, std::unique_ptr<gp::Bitmap>> skinBmp;

	// Bar preview values (editor only, never saved): percent of HP / CKR / enemy HP / enemy CKR,
	// the max HP shown in the HP numbers and the whole chakra bars shown in Duels.
	float prevPct[4] = { 100, 100, 100, 100 };
	float prevMaxHp = 2500;
	int prevBars = 0;
	HWND edPrev[kPrevCount] = {};

	// view state
	hud::Platform platform = hud::Platform::Desktop;
	hud::Mode mode = hud::Mode::Normal;
	int aspect = 2;
	int snap = 1;
	bool showGrid = true, showLabels = true, showAnchors = true, autoAnchor = false;
	int selected = -1, hover = -1;
	int listScroll = 0;
	PanelScroll props;
	int propsKey = -1;
	std::set<std::string> collapsed; // closed groups of the element list
	int hoverButton = BTN_NONE;

	// drag state
	bool dragging = false, dragMoved = false;
	POINT dragStart{};
	hud::Place dragOrig;

	// status line
	std::wstring status;
	DWORD statusTick = 0;

	// caches
	std::map<int, std::unique_ptr<gp::Bitmap>> atlasBmp;
	std::map<std::string, std::unique_ptr<gp::Bitmap>> frameBmp;
	std::map<std::string, std::unique_ptr<hud::BmFont>> fonts;
	std::map<std::wstring, std::unique_ptr<gp::Bitmap>> fontBmp;

	// resources
	std::unique_ptr<gp::FontFamily> family;
	std::unique_ptr<gp::Font> fontSmall, fontNormal, fontBold, fontTag;
	HFONT editFont = nullptr;

	// back buffer
	HDC memDC = nullptr;
	HBITMAP memBmp = nullptr, oldBmp = nullptr;
	int memW = 0, memH = 0;

	// child controls
	HWND edX = nullptr, edY = nullptr, edScale = nullptr, edZ = nullptr;
	HWND edRot = nullptr, edAlpha = nullptr; // custom sprites: rotation (degrees), opacity (percent)
	bool syncing = false;
};

Editor *g = nullptr;

// ---------------------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------------------

std::wstring W(const std::string &s)
{
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring out(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
	return out;
}

std::string replaceAll(std::string s, const std::string &from, const std::string &to)
{
	size_t p = 0;
	while ((p = s.find(from, p)) != std::string::npos)
	{
		s.replace(p, from.size(), to);
		p += to.size();
	}
	return s;
}

std::wstring numText(float v)
{
	wchar_t buf[48];
	std::swprintf(buf, 48, L"%.3f", v);
	std::wstring s(buf);
	while (s.size() > 1 && s.back() == L'0')
		s.pop_back();
	if (!s.empty() && s.back() == L'.')
		s.pop_back();
	return s;
}

gp::Color C(int r, int gr, int b, int a = 255) { return gp::Color((BYTE)a, (BYTE)r, (BYTE)gr, (BYTE)b); }

float designW() { return hud::kDesignHeight * kAspects[g->aspect].ratio; }
float designH() { return hud::kDesignHeight; }

void setStatus(const std::wstring &s)
{
	g->status = s;
	g->statusTick = GetTickCount();
}

void redraw() { InvalidateRect(g->hwnd, nullptr, FALSE); }

bool isDirty() { return g->layout.generate("\n") != g->savedBlock || g->bars.generate("\n") != g->savedBars || g->skins.generate("\n") != g->savedSkins || g->layout.generateCustom("\n") != g->savedCustom; }

// ---------------------------------------------------------------------------------------
// Preview content: frames, fonts
// ---------------------------------------------------------------------------------------

std::string expandFrame(const std::string &name)
{
	std::string f = name;
	f = replaceAll(f, "{A1}", g->preview.bench1);
	f = replaceAll(f, "{A2}", g->preview.bench2);
	f = replaceAll(f, "{E1}", g->preview.ebench1);
	f = replaceAll(f, "{E2}", g->preview.ebench2);
	f = replaceAll(f, "{P}", g->preview.player);
	f = replaceAll(f, "{E}", g->preview.enemy);
	return f;
}

gp::Bitmap *atlasBitmap(int atlas)
{
	auto it = g->atlasBmp.find(atlas);
	if (it != g->atlasBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> bmp(new gp::Bitmap(g->atlases.image(atlas).c_str()));
	if (bmp->GetLastStatus() != gp::Ok)
		bmp.reset();
	gp::Bitmap *raw = bmp.get();
	g->atlasBmp[atlas] = std::move(bmp);
	return raw;
}

// The trimmed image of a frame, upright (rotated frames turned back).
gp::Bitmap *frameBitmap(const hud::Frame &f)
{
	auto it = g->frameBmp.find(f.name);
	if (it != g->frameBmp.end())
		return it->second.get();

	std::unique_ptr<gp::Bitmap> out;
	if (gp::Bitmap *atlas = atlasBitmap(f.atlas))
	{
		// A rotated sprite of w x h is stored as h x w in the atlas, turned 90 degrees clockwise.
		const int rw = (int)(f.rotated ? f.h : f.w);
		const int rh = (int)(f.rotated ? f.w : f.h);
		out.reset(atlas->Clone((INT)f.x, (INT)f.y, rw, rh, PixelFormat32bppPARGB));
		if (out && out->GetLastStatus() != gp::Ok)
			out.reset();
		else if (out && f.rotated)
			out->RotateFlip(gp::Rotate270FlipNone);
	}
	gp::Bitmap *raw = out.get();
	g->frameBmp[f.name] = std::move(out);
	return raw;
}

hud::BmFont *fontFor(const std::string &rel)
{
	auto it = g->fonts.find(rel);
	if (it != g->fonts.end())
		return it->second.get();
	std::unique_ptr<hud::BmFont> f(new hud::BmFont());
	if (!f->load(g->resDir / rel))
		f.reset();
	hud::BmFont *raw = f.get();
	g->fonts[rel] = std::move(f);
	return raw;
}

gp::Bitmap *fontPage(const hud::BmFont &font)
{
	const std::wstring key = font.image().wstring();
	auto it = g->fontBmp.find(key);
	if (it != g->fontBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> bmp(new gp::Bitmap(key.c_str()));
	if (bmp->GetLastStatus() != gp::Ok)
		bmp.reset();
	gp::Bitmap *raw = bmp.get();
	g->fontBmp[key] = std::move(bmp);
	return raw;
}

// The file of a replacement image: the one picked in this session, else the Resources folder.
fs::path skinPath(const std::string &rel)
{
	const auto it = g->skinSources.find(rel);
	if (it != g->skinSources.end())
		return it->second;
	return g->resDir / fs::path(rel);
}

void drawFrame(gp::Graphics &gr, const hud::Frame &f, float x0, float y0, float pxScale, bool flipX, float alpha);

// A replacement image as a bitmap of its own (a copy: the file is not kept open). "@name": the whole
// (untrimmed) frame of a game atlas, drawn into a bitmap.
gp::Bitmap *skinBitmap(const std::string &rel)
{
	const auto it = g->skinBmp.find(rel);
	if (it != g->skinBmp.end())
		return it->second.get();

	std::unique_ptr<gp::Bitmap> out;
	if (hud::SpriteSkins::isFrame(rel))
	{
		if (const hud::Frame *f = g->atlases.find(rel.substr(1)))
			if (f->srcW >= 1 && f->srcH >= 1)
			{
				out.reset(new gp::Bitmap((INT)f->srcW, (INT)f->srcH, PixelFormat32bppPARGB));
				gp::Graphics cg(out.get());
				drawFrame(cg, *f, 0.0f, 0.0f, 1.0f, false, 1.0f);
			}
		gp::Bitmap *rawFrame = out.get();
		g->skinBmp[rel] = std::move(out);
		return rawFrame;
	}
	gp::Bitmap src(skinPath(rel).c_str());
	if (src.GetLastStatus() == gp::Ok && src.GetWidth() > 0 && src.GetHeight() > 0)
	{
		const INT w = (INT)src.GetWidth(), h = (INT)src.GetHeight();
		out.reset(new gp::Bitmap(w, h, PixelFormat32bppPARGB));
		gp::Graphics cg(out.get());
		cg.SetCompositingMode(gp::CompositingModeSourceCopy);
		cg.DrawImage(&src, gp::Rect(0, 0, w, h), 0, 0, w, h, gp::UnitPixel);
	}
	gp::Bitmap *raw = out.get();
	g->skinBmp[rel] = std::move(out);
	return raw;
}

void drawFrame(gp::Graphics &gr, const hud::Frame &f, float x0, float y0, float pxScale, bool flipX, float alpha);

// The picture of a custom sprite: its image file, or the whole (untrimmed) atlas frame drawn into a bitmap of its own.
gp::Bitmap *customBitmap(const hud::ElemDef &d)
{
	return skinBitmap(d.atlasFrame ? "@" + d.frame : d.frame);
}

// The replacement image of an element in the current game mode, or null (also when its file is missing).
gp::Bitmap *skinBitmapOf(int e)
{
	if (!g->skins.has(e, g->mode))
		return nullptr;
	return skinBitmap(g->skins.image(e, g->mode));
}

// ---------------------------------------------------------------------------------------
// View transform: design units (Y up) <-> client pixels
// ---------------------------------------------------------------------------------------

gp::RectF canvasRect()
{
	return gp::RectF(0, kTopBar, (float)g->cw - kPanelW, (float)g->ch - kTopBar - kStatusBar - kPreviewH);
}

gp::RectF previewStripRect()
{
	return gp::RectF(0, (float)g->ch - kStatusBar - kPreviewH, (float)g->cw - kPanelW, kPreviewH);
}

// Slot i of the strip: a label on the left, the edit box on the right.
gp::RectF previewSlotRect(int i)
{
	const gp::RectF s = previewStripRect();
	const float w = std::min(150.0f, (s.Width - 8.0f) / (float)kPrevCount);
	return gp::RectF(s.X + 8.0f + w * (float)i, s.Y, w, s.Height);
}

gp::RectF previewEditRect(int i)
{
	const gp::RectF r = previewSlotRect(i);
	const float ew = std::max(34.0f, r.Width * 0.38f);
	return gp::RectF(r.GetRight() - ew - 6.0f, r.Y + 6.0f, ew, 24.0f);
}

// Text of a label element in the preview: the HP and chakra numbers follow the preview values.
std::string labelText(int e)
{
	const hud::ElemDef &d = g->layout.def(e);
	auto hp = [&](float pct) { return std::to_string((int)std::lround(g->prevMaxHp * pct / 100.0f)); };
	auto bars = [&]() { return std::to_string(g->prevBars) + (g->prevBars == 1 ? " BAR" : " BARS"); };
	if (d.id == "HpLabel")
		return hp(g->prevPct[0]);
	if (d.id == "EnemyHpLabel")
		return hp(g->prevPct[2]);
	if (d.id == "ExpLabel")
		return g->mode == hud::Mode::Duel ? bars() : std::to_string((int)std::lround(g->prevPct[1])) + "%";
	if (d.id == "EnemyExpLabel")
		return bars();
	return d.frame;
}

bool barOfElem(const hud::ElemDef &d, hud::BarId &out)
{
	if (d.id == "HpBar")
		out = hud::BarId::PlayerHp;
	else if (d.id == "ExpBar")
		out = hud::BarId::PlayerCkr;
	else if (d.id == "EnemyHpBar")
		out = hud::BarId::EnemyHp;
	else if (d.id == "EnemyExpBar")
		out = hud::BarId::EnemyCkr;
	else
		return false;
	return true;
}

float zoom()
{
	const gp::RectF c = canvasRect();
	const float zx = (c.Width - 2 * kCanvasMargin) / designW();
	const float zy = (c.Height - 2 * kCanvasMargin) / designH();
	return std::max(0.2f, std::min(zx, zy));
}

gp::RectF screenRect()
{
	const gp::RectF c = canvasRect();
	const float z = zoom();
	const float w = designW() * z, h = designH() * z;
	return gp::RectF(c.X + (c.Width - w) / 2, c.Y + (c.Height - h) / 2, w, h);
}

gp::PointF toPx(float x, float yUp)
{
	const gp::RectF s = screenRect();
	const float z = zoom();
	return gp::PointF(s.X + x * z, s.Y + (designH() - yUp) * z);
}

// ---------------------------------------------------------------------------------------
// Element geometry
// ---------------------------------------------------------------------------------------

struct ReportPart
{
	std::string frame;
};

std::vector<const hud::Frame *> reportFrames()
{
	std::vector<const hud::Frame *> v;
	for (const std::string &n : { g->preview.player + "_rp.png", g->preview.player + "_rpf.png", std::string("slain.png"),
								  g->preview.enemy + "_rpf.png", g->preview.enemy + "_rp.png" })
		if (const hud::Frame *f = g->atlases.find(n))
			v.push_back(f);
	return v;
}

bool elementGeo(int e, hud::Platform p, hud::Mode m, Geo &out)
{
	const hud::ElemDef &d = g->layout.def(e);
	const hud::Place pl = g->layout.get(e, p, m);
	float rx, ry;
	hud::anchorRef(pl.anchor, designW(), designH(), rx, ry);

	out.posX = rx + pl.x;
	out.posY = ry + pl.y;
	out.scale = d.canScale ? pl.scale : 1.0f;
	out.pivX = d.pivotX;
	out.pivY = d.pivotY;

	switch (d.kind)
	{
	case hud::Kind::Sprite:
	{
		if (d.custom)
		{
			gp::Bitmap *sk = customBitmap(d);
			out.cw = sk ? (float)sk->GetWidth() : 36.0f;
			out.ch = sk ? (float)sk->GetHeight() : 36.0f;
			break;
		}
		if (m == g->mode)
			if (gp::Bitmap *sk = skinBitmapOf(e))
			{
				out.cw = (float)sk->GetWidth();
				out.ch = (float)sk->GetHeight();
				break;
			}
		const hud::Frame *f = g->atlases.findAny(expandFrame(d.frame));
		out.cw = f ? f->srcW : 36.0f;
		out.ch = f ? f->srcH : 36.0f;
		break;
	}
	case hud::Kind::Label:
	{
		hud::BmFont *font = fontFor(d.font);
		out.cw = font ? font->textWidth(labelText(e)) : 40.0f;
		out.ch = font ? (float)font->lineHeight() : 20.0f;
		break;
	}
	case hud::Kind::Region:
		out.cw = d.w;
		out.ch = d.h;
		break;
	case hud::Kind::Report:
	{
		float len = 0, rowH = 0;
		for (const hud::Frame *f : reportFrames())
		{
			len += f->srcW;
			rowH = std::max(rowH, f->srcH);
		}
		out.cw = len > 0 ? len : 160.0f;
		out.ch = rowH > 0 ? rowH : 34.0f;
		break;
	}
	}
	return true;
}

// Bounding box of the element on screen, in client pixels.
gp::RectF elementRectPx(const Geo &geo)
{
	const float left = geo.posX - geo.pivX * geo.cw * geo.scale;
	const float bottom = geo.posY - geo.pivY * geo.ch * geo.scale;
	const float w = geo.cw * geo.scale, h = geo.ch * geo.scale;
	const gp::PointF tl = toPx(left, bottom + h);
	const float z = zoom();
	return gp::RectF(tl.X, tl.Y, w * z, h * z);
}

// ---------------------------------------------------------------------------------------
// Drawing primitives
// ---------------------------------------------------------------------------------------

// Draws a frame. (x0, y0) is the top left of the sprite's untrimmed source box in pixels and
// pxScale the size of one source pixel on screen.
void drawFrame(gp::Graphics &gr, const hud::Frame &f, float x0, float y0, float pxScale, bool flipX, float alpha)
{
	gp::Bitmap *bmp = frameBitmap(f);
	if (!bmp)
		return;

	// Same as CCSprite::setTextureRect: the trimmed image sits at the source centre plus the
	// offset (Y up); a flipped sprite mirrors that offset too.
	const float offX = flipX ? -f.offX : f.offX;
	const float tx = f.srcW / 2 + offX - f.w / 2;
	const float ty = f.srcH / 2 - f.offY - f.h / 2;

	const float dx = x0 + tx * pxScale, dy = y0 + ty * pxScale;
	const float dw = f.w * pxScale, dh = f.h * pxScale;

	gp::PointF pts[3];
	if (!flipX)
	{
		pts[0] = gp::PointF(dx, dy);
		pts[1] = gp::PointF(dx + dw, dy);
		pts[2] = gp::PointF(dx, dy + dh);
	}
	else
	{
		pts[0] = gp::PointF(dx + dw, dy);
		pts[1] = gp::PointF(dx, dy);
		pts[2] = gp::PointF(dx + dw, dy + dh);
	}

	gp::ImageAttributes ia;
	ia.SetWrapMode(gp::WrapModeTileFlipXY);
	if (alpha < 0.999f)
	{
		gp::ColorMatrix cm = { 1, 0, 0, 0, 0,
							   0, 1, 0, 0, 0,
							   0, 0, 1, 0, 0,
							   0, 0, 0, alpha, 0,
							   0, 0, 0, 0, 1 };
		ia.SetColorMatrix(&cm);
	}
	gr.DrawImage(bmp, pts, 3, 0, 0, (gp::REAL)bmp->GetWidth(), (gp::REAL)bmp->GetHeight(), gp::UnitPixel, &ia);
}

// Draws a replacement image whole: (x0, y0) is its top left corner in pixels, pxScale the size of one image pixel.
void drawBitmap(gp::Graphics &gr, gp::Bitmap *bmp, float x0, float y0, float pxScale, bool flipX, float alpha, bool flipY = false, float rotation = 0.0f)
{
	const float dw = (float)bmp->GetWidth() * pxScale, dh = (float)bmp->GetHeight() * pxScale;
	const gp::GraphicsState state = gr.Save();
	if (rotation != 0.0f) // clockwise around the centre, like Node::setRotation
	{
		gr.TranslateTransform(x0 + dw / 2, y0 + dh / 2);
		gr.RotateTransform(rotation);
		gr.TranslateTransform(-(x0 + dw / 2), -(y0 + dh / 2));
	}
	gp::PointF pts[3];
	if (!flipX)
	{
		pts[0] = gp::PointF(x0, y0);
		pts[1] = gp::PointF(x0 + dw, y0);
		pts[2] = gp::PointF(x0, y0 + dh);
	}
	else
	{
		pts[0] = gp::PointF(x0 + dw, y0);
		pts[1] = gp::PointF(x0, y0);
		pts[2] = gp::PointF(x0 + dw, y0 + dh);
	}
	gp::ImageAttributes ia;
	ia.SetWrapMode(gp::WrapModeTileFlipXY);
	if (alpha < 0.999f)
	{
		gp::ColorMatrix cm = { 1, 0, 0, 0, 0,
							   0, 1, 0, 0, 0,
							   0, 0, 1, 0, 0,
							   0, 0, 0, alpha, 0,
							   0, 0, 0, 0, 1 };
		ia.SetColorMatrix(&cm);
	}
	if (flipY)
	{
		std::swap(pts[0].Y, pts[2].Y);
		pts[1].Y = pts[0].Y;
		pts[2].Y = pts[2].Y;
	}
	gr.DrawImage(bmp, pts, 3, 0, 0, (gp::REAL)bmp->GetWidth(), (gp::REAL)bmp->GetHeight(), gp::UnitPixel, &ia);
	gr.Restore(state);
}

void drawMissing(gp::Graphics &gr, const gp::RectF &r, const std::string &what)
{
	gp::Pen pen(C(230, 90, 90), 1.0f);
	pen.SetDashStyle(gp::DashStyleDash);
	gr.DrawRectangle(&pen, r.X, r.Y, r.Width, r.Height);
	gp::SolidBrush br(C(230, 90, 90));
	gp::StringFormat sf;
	sf.SetAlignment(gp::StringAlignmentCenter);
	sf.SetLineAlignment(gp::StringAlignmentCenter);
	const std::wstring w = L"?";
	gr.DrawString(w.c_str(), -1, g->fontSmall.get(), r, &sf, &br);
	(void)what;
}

void drawLabelText(gp::Graphics &gr, const hud::BmFont &font, const std::string &text, float x0, float y0, float pxScale)
{
	gp::Bitmap *page = fontPage(font);
	if (!page)
		return;
	gp::ImageAttributes ia;
	ia.SetWrapMode(gp::WrapModeTileFlipXY);
	float pen = 0;
	for (unsigned char c : text)
	{
		const hud::BmGlyph *gl = font.glyph(c);
		if (!gl)
			continue;
		if (gl->w > 0 && gl->h > 0)
		{
			gp::RectF dst(x0 + (pen + gl->xoff) * pxScale, y0 + gl->yoff * pxScale, gl->w * pxScale, gl->h * pxScale);
			gr.DrawImage(page, dst, (gp::REAL)gl->x, (gp::REAL)gl->y, (gp::REAL)gl->w, (gp::REAL)gl->h, gp::UnitPixel, &ia);
		}
		pen += (float)gl->xadvance;
	}
}

// An HP / CKR bar at the preview percentage, updated the way HudLayer.cpp will update it.
// Rotate: the HP half ring is rotated, the chakra ring is a radial timer (what the game does).
// Scale: the full sprite is scaled along X or Y towards the chosen edge.
void drawBar(gp::Graphics &gr, const hud::ElemDef &d, const hud::Frame &f, const gp::RectF &box, float px, hud::BarId id)
{
	const hud::BarSetting s = g->bars.get(id);
	const float frac = std::max(0.0f, std::min(1.0f, g->prevPct[(int)id] / 100.0f));
	const bool ckr = id == hud::BarId::PlayerCkr || id == hud::BarId::EnemyCkr;
	const float cx = box.X + box.Width / 2.0f, cy = box.Y + box.Height / 2.0f;

	const gp::GraphicsState st = gr.Save();
	if (s.mode == hud::BarMode::Scale)
	{
		const bool alongX = s.axis == hud::BarAxis::X;
		float ax = cx, ay = cy; // the edge that stays put
		if (alongX)
			ax = s.anchor == 0 ? box.X : (s.anchor == 2 ? box.GetRight() : cx);
		else
			ay = s.anchor == 0 ? box.Y : (s.anchor == 2 ? box.GetBottom() : cy);
		const float k = std::max(0.0001f, frac);
		gr.TranslateTransform(ax, ay);
		gr.ScaleTransform(alongX ? k : 1.0f, alongX ? 1.0f : k);
		gr.TranslateTransform(-ax, -ay);
		if (frac > 0.0f)
			drawFrame(gr, f, box.X, box.Y, px, d.flipX, 1.0f);
	}
	else if (!ckr)
	{
		const float deg = (id == hud::BarId::PlayerHp ? -1.0f : 1.0f) * (1.0f - frac) * 180.0f;
		gr.TranslateTransform(cx, cy);
		gr.RotateTransform(deg);
		gr.TranslateTransform(-cx, -cy);
		drawFrame(gr, f, box.X, box.Y, px, d.flipX, 1.0f);
	}
	else
	{
		// ProgressTimer value as the game sets it: the player's level EXP bar maps 0..100% to 50..100.
		const float raw = (g->mode == hud::Mode::Normal && id == hud::BarId::PlayerCkr) ? (1.0f + frac) * 50.0f : frac * 100.0f;
		if (raw >= 100.0f)
			drawFrame(gr, f, box.X, box.Y, px, d.flipX, 1.0f);
		else if (raw > 0.0f)
		{
			// Radial from 12 o'clock, reversed (counter-clockwise); the enemy ring is mirrored in X.
			const float r = std::sqrt(box.Width * box.Width + box.Height * box.Height);
			const float sweep = raw * 3.6f * (id == hud::BarId::PlayerCkr ? -1.0f : 1.0f);
			gp::GraphicsPath pie;
			pie.AddPie(cx - r, cy - r, 2.0f * r, 2.0f * r, -90.0f, sweep);
			gr.SetClip(&pie, gp::CombineModeIntersect);
			drawFrame(gr, f, box.X, box.Y, px, d.flipX, 1.0f);
		}
	}
	gr.Restore(st);
}

void drawElement(gp::Graphics &gr, int e, const Geo &geo)
{
	const hud::ElemDef &d = g->layout.def(e);
	const gp::RectF box = elementRectPx(geo);
	const float px = zoom() * geo.scale; // screen size of one source pixel

	switch (d.kind)
	{
	case hud::Kind::Sprite:
	{
		if (d.custom)
		{
			if (gp::Bitmap *sk = customBitmap(d))
				drawBitmap(gr, sk, box.X, box.Y, px, d.flipX, d.alpha, d.flipY, d.rotation);
			else
				drawMissing(gr, box, d.frame);
			break;
		}
		if (g->skins.has(e, g->mode))
		{
			// Replaced image: shown whole (the bar update preview applies to the game's own images only).
			if (gp::Bitmap *sk = skinBitmapOf(e))
				drawBitmap(gr, sk, box.X, box.Y, px, d.flipX, d.alpha);
			else
				drawMissing(gr, box, g->skins.image(e, g->mode));
			break;
		}
		const hud::Frame *f = g->atlases.findAny(expandFrame(d.frame));
		if (!f)
		{
			drawMissing(gr, box, d.frame);
			break;
		}
		hud::BarId barId;
		if (barOfElem(d, barId))
		{
			drawBar(gr, d, *f, box, px, barId);
			break;
		}
		drawFrame(gr, *f, box.X, box.Y, px, d.flipX, d.alpha);
		if (!d.overlay.empty())
		{
			if (const hud::Frame *o = g->atlases.find(d.overlay))
				drawFrame(gr, *o, box.X + (f->srcW - o->srcW) / 2 * px, box.Y + (f->srcH - o->srcH) / 2 * px, px, false, 1.0f);
		}
		break;
	}
	case hud::Kind::Label:
	{
		if (hud::BmFont *font = fontFor(d.font))
			drawLabelText(gr, *font, labelText(e), box.X, box.Y, px);
		else
			drawMissing(gr, box, d.font);
		break;
	}
	case hud::Kind::Region:
	{
		gp::SolidBrush fill(C(80, 170, 220, 40));
		gr.FillRectangle(&fill, box);
		gp::Pen pen(C(110, 190, 230), 1.0f);
		pen.SetDashStyle(gp::DashStyleDash);
		gr.DrawRectangle(&pen, box.X, box.Y, box.Width, box.Height);
		// a few sample icons, positioned like MiniIcon::updatePosition (x / 32, y / 32 * 5)
		struct Icon
		{
			const char *name;
			float x, y;
		};
		const Icon icons[] = { { "tower_icon1.png", 6, 6 }, { "player_icon.png", 34, 8 }, { "com_icon.png", 52, 4 },
							   { "enemy_icon.png", 78, 10 }, { "tower_icon2.png", 102, 6 } };
		for (const Icon &ic : icons)
		{
			if (const hud::Frame *f = g->atlases.find(ic.name))
			{
				const gp::PointF c(box.X + ic.x * px, box.Y + box.Height - ic.y * px);
				drawFrame(gr, *f, c.X - f->srcW / 2 * px, c.Y - f->srcH / 2 * px, px, false, 1.0f);
			}
		}
		break;
	}
	case hud::Kind::Report:
	{
		float x = box.X;
		for (const hud::Frame *f : reportFrames())
		{
			drawFrame(gr, *f, x, box.Y + (geo.ch - f->srcH) / 2 * px, px, false, 1.0f);
			x += f->srcW * px;
		}
		break;
	}
	}
}

// ---------------------------------------------------------------------------------------
// Layout of the window
// ---------------------------------------------------------------------------------------

constexpr float kPropsH = 350.0f;

gp::RectF panelRect() { return gp::RectF((float)g->cw - kPanelW, kTopBar, kPanelW, (float)g->ch - kTopBar - kStatusBar); }

gp::RectF listRect()
{
	const gp::RectF p = panelRect();
	const float h = std::max(std::max(100.0f, p.Height * 0.3f), p.Height - 32.0f - kPropsH - 12.0f);
	return gp::RectF(p.X + 8, p.Y + 30, p.Width - 16, h);
}

// The properties under the list scroll on their own.
float propsTop()
{
	const gp::RectF p = panelRect();
	const float top = listRect().GetBottom() + 6.0f;
	float h = 40.0f;
	if (g->selected >= 0)
		h = g->layout.isCustom(g->selected) ? 356.0f : (g->layout.def(g->selected).kind == hud::Kind::Sprite ? 346.0f : 300.0f);
	g->props.layout(gp::RectF(p.X, top, p.Width, p.GetBottom() - top), h + 6.0f);
	return top + 6.0f - g->props.offset;
}

gp::RectF anchorCellRect(int i)
{
	const gp::RectF p = panelRect();
	const float gx = p.X + 14, gy = propsTop() + 52.0f, cell = 28.0f;
	return gp::RectF(gx + (i % 3) * cell, gy + (i / 3) * cell, cell - 2, cell - 2);
}

gp::RectF editRowRect(int row) // 0 X, 1 Y, 2 Scale, 3 Z order
{
	const gp::RectF p = panelRect();
	return gp::RectF(p.X + 168, propsTop() + 52.0f + row * 30.0f, 140, 24);
}

gp::RectF editRotRect() { return gp::RectF(panelRect().X + 76, propsTop() + 222.0f, 60, 24); }
gp::RectF editAlphaRect() { return gp::RectF(panelRect().X + 222, propsTop() + 222.0f, 86, 24); }

gp::RectF buttonRect(int b)
{
	const gp::RectF p = panelRect();
	switch (b)
	{
	case BTN_CONFIG: return gp::RectF(8, 7, 250, 32);
	case BTN_SAVE: return gp::RectF(268, 7, 80, 32);
	case BTN_RELOAD: return gp::RectF(354, 7, 84, 32);
	case BTN_UNDO: return gp::RectF(448, 7, 64, 32);
	case BTN_REDO: return gp::RectF(518, 7, 64, 32);
	case BTN_RESET: return gp::RectF(p.X + 14, propsTop() + 184.0f, 140, 28);
	case BTN_FOLLOW: return gp::RectF(p.X + 164, propsTop() + 184.0f, 144, 28);
	case BTN_SKIN_PICK: return gp::RectF(p.X + 14, propsTop() + 306.0f, 96, 28);
	case BTN_SKIN_FRAME: return gp::RectF(p.X + 112, propsTop() + 306.0f, 96, 28);
	case BTN_SKIN_RESET: return gp::RectF(p.X + 210, propsTop() + 306.0f, 98, 28);
	case BTN_ADD_SPRITE: return gp::RectF(592, 7, 100, 32);
	case BTN_SPR_FLIPX: return gp::RectF(p.X + 14, propsTop() + 254.0f, 66, 26);
	case BTN_SPR_FLIPY: return gp::RectF(p.X + 84, propsTop() + 254.0f, 66, 26);
	case BTN_SPR_NORMAL: return gp::RectF(p.X + 154, propsTop() + 254.0f, 70, 26);
	case BTN_SPR_DUEL: return gp::RectF(p.X + 228, propsTop() + 254.0f, 80, 26);
	case BTN_SPR_IMAGE: return gp::RectF(p.X + 14, propsTop() + 286.0f, 96, 28);
	case BTN_SPR_FRAME: return gp::RectF(p.X + 112, propsTop() + 286.0f, 96, 28);
	case BTN_SPR_DELETE: return gp::RectF(p.X + 210, propsTop() + 286.0f, 98, 28);
	case BTN_ADD_FRAME: return gp::RectF(696, 7, 140, 32);
	}
	return gp::RectF();
}

std::vector<ListRow> buildRows()
{
	std::vector<ListRow> rows;
	std::string lastGroup;
	for (int e = 0; e < g->layout.count(); ++e)
	{
		const hud::ElemDef &d = g->layout.def(e);
		const bool here = g->layout.exists(e, g->mode);
		if (!here && !d.custom)
			continue; // custom sprites are listed in every mode so they can be shown again
		if (d.group != lastGroup)
		{
			lastGroup = d.group;
			ListRow h;
			h.header = true;
			h.group = lastGroup;
			h.text = (g->collapsed.count(lastGroup) ? L"\u25B8 " : L"\u25BE ") + W(lastGroup);
			rows.push_back(h);
		}
		if (g->collapsed.count(d.group))
			continue;
		ListRow r;
		r.elem = e;
		r.text = W(d.title) + (here ? L"" : L"  (not shown here)");
		rows.push_back(r);
	}
	return rows;
}

void clampListScroll()
{
	const float total = (float)buildRows().size() * kRowH;
	const float maxScroll = std::max(0.0f, total - listRect().Height);
	g->listScroll = (int)std::max(0.0f, std::min((float)g->listScroll, maxScroll));
}

void ensureSelectedVisible()
{
	if (g->selected < 0)
		return;
	g->collapsed.erase(g->layout.def(g->selected).group); // never hide the selection
	const auto rows = buildRows();
	for (size_t i = 0; i < rows.size(); ++i)
	{
		if (rows[i].elem == g->selected)
		{
			const float top = (float)i * kRowH, bottom = top + kRowH;
			const float h = listRect().Height;
			if (top < g->listScroll)
				g->listScroll = (int)top;
			else if (bottom > g->listScroll + h)
				g->listScroll = (int)(bottom - h);
			break;
		}
	}
	clampListScroll();
}

// ---------------------------------------------------------------------------------------
// Editing actions
// ---------------------------------------------------------------------------------------

hud::Place curPlace(int e) { return g->layout.get(e, g->platform, g->mode); }

void pushUndo()
{
	g->undo.push_back(g->layout);
	if (g->undo.size() > 300)
		g->undo.erase(g->undo.begin());
	g->redo.clear();
}

void positionControls();

void positionControls();
void syncEditValues();

// Fills the number boxes, moves them with the scrolled properties and hides the ones scrolled out.
void syncEdits()
{
	if (g->selected != g->propsKey)
	{
		g->propsKey = g->selected;
		g->props.offset = 0.0f;
	}
	syncEditValues();
	positionControls();
	propsTop();
	for (HWND h : { g->edX, g->edY, g->edScale, g->edZ, g->edRot, g->edAlpha })
	{
		RECT r;
		if (!h || !GetWindowRect(h, &r))
			continue;
		MapWindowPoints(nullptr, g->hwnd, (POINT *)&r, 2);
		if (!g->props.shows(gp::RectF((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top))))
			ShowWindow(h, SW_HIDE);
	}
}

void syncEditValues()
{
	g->syncing = true;
	const bool any = g->selected >= 0;
	for (HWND h : { g->edX, g->edY, g->edScale, g->edZ })
		ShowWindow(h, any ? SW_SHOW : SW_HIDE);
	const bool isCustom = any && g->layout.isCustom(g->selected);
	for (HWND h : { g->edRot, g->edAlpha })
		ShowWindow(h, isCustom ? SW_SHOW : SW_HIDE);
	if (isCustom)
	{
		const hud::CustomSprite &c = g->layout.custom(g->selected);
		SetWindowTextW(g->edRot, numText(c.rotation).c_str());
		SetWindowTextW(g->edAlpha, numText(c.opacity).c_str());
	}
	if (any)
	{
		const hud::Place p = curPlace(g->selected);
		SetWindowTextW(g->edX, numText(p.x).c_str());
		SetWindowTextW(g->edY, numText(p.y).c_str());
		SetWindowTextW(g->edScale, numText(p.scale).c_str());
		SetWindowTextW(g->edZ, std::to_wstring(g->layout.z(g->selected)).c_str());
		EnableWindow(g->edScale, g->layout.def(g->selected).canScale ? TRUE : FALSE);
	}
	g->syncing = false;
}

void select(int e)
{
	g->selected = e;
	ensureSelectedVisible();
	syncEdits();
	redraw();
}

void setPlace(int e, const hud::Place &p)
{
	g->layout.set(e, g->platform, g->mode, p);
}

void doUndo()
{
	if (g->undo.empty())
		return;
	g->redo.push_back(g->layout);
	g->layout = g->undo.back();
	g->undo.pop_back();
	syncEdits();
	redraw();
}

void doRedo()
{
	if (g->redo.empty())
		return;
	g->undo.push_back(g->layout);
	g->layout = g->redo.back();
	g->redo.pop_back();
	syncEdits();
	redraw();
}

// Another anchor, same place on screen.
hud::Place withAnchor(const hud::Place &p, hud::Anchor a)
{
	float ox, oy, nx, ny;
	hud::anchorRef(p.anchor, designW(), designH(), ox, oy);
	hud::anchorRef(a, designW(), designH(), nx, ny);
	hud::Place q = p;
	q.anchor = a;
	q.x = (ox + p.x) - nx;
	q.y = (oy + p.y) - ny;
	return q;
}

float snapTo(float v, bool disable)
{
	const int step = kSnapSteps[g->snap];
	if (step <= 0 || disable)
		return std::round(v * 100.0f) / 100.0f;
	return std::round(v / (float)step) * (float)step;
}

void commitEdits()
{
	if (g->syncing || g->selected < 0)
		return;
	auto parse = [](HWND h, float &out) {
		wchar_t buf[64] = {};
		GetWindowTextW(h, buf, 64);
		wchar_t *end = nullptr;
		const double v = std::wcstod(buf, &end);
		if (end == buf)
			return false;
		out = (float)v;
		return true;
	};
	hud::Place p = curPlace(g->selected);
	float x = p.x, y = p.y, s = p.scale;
	float zf = (float)g->layout.z(g->selected);
	if (!parse(g->edX, x) || !parse(g->edY, y) || !parse(g->edScale, s) || !parse(g->edZ, zf))
	{
		syncEdits();
		return;
	}
	s = std::max(0.05f, std::min(10.0f, s));
	if (!g->layout.def(g->selected).canScale)
		s = p.scale;
	if (g->layout.isCustom(g->selected))
	{
		hud::CustomSprite c = g->layout.custom(g->selected);
		float rot = c.rotation, op = c.opacity;
		if (!parse(g->edRot, rot) || !parse(g->edAlpha, op))
		{
			syncEdits();
			return;
		}
		rot = std::max(-360.0f, std::min(360.0f, rot));
		op = std::max(0.0f, std::min(100.0f, op));
		if (rot != c.rotation || op != c.opacity)
		{
			pushUndo();
			c.rotation = rot;
			c.opacity = op;
			g->layout.setCustom(g->selected, c);
		}
	}
	hud::Place q = p;
	q.x = x;
	q.y = y;
	q.scale = s;
	const int newZ = (int)std::lround(zf);
	if (q != p || newZ != g->layout.z(g->selected))
	{
		pushUndo();
		if (q != p)
			setPlace(g->selected, q);
		g->layout.setZ(g->selected, newZ);
	}
	syncEdits();
	redraw();
}

int previewEditIndex(HWND h)
{
	for (int i = 0; i < kPrevCount; ++i)
		if (g->edPrev[i] && g->edPrev[i] == h)
			return i;
	return -1;
}

float previewValue(int i)
{
	return i < 4 ? g->prevPct[i] : (i == 4 ? g->prevMaxHp : (float)g->prevBars);
}

// Enemy values only exist in the Duels arena.
bool previewEditUsable(int i)
{
	return g->mode == hud::Mode::Duel || (i != 2 && i != 3 && i != 5);
}

void syncPreviewEdits()
{
	g->syncing = true;
	for (int i = 0; i < kPrevCount; ++i)
	{
		if (!g->edPrev[i])
			continue;
		SetWindowTextW(g->edPrev[i], numText(previewValue(i)).c_str());
		EnableWindow(g->edPrev[i], previewEditUsable(i) ? TRUE : FALSE);
	}
	g->syncing = false;
}

// Reads the text of one preview box; a bad number puts the old value back.
void commitPreview(int i)
{
	if (g->syncing || i < 0 || !g->edPrev[i])
		return;
	wchar_t buf[64] = {};
	GetWindowTextW(g->edPrev[i], buf, 64);
	wchar_t *end = nullptr;
	const double v = std::wcstod(buf, &end);
	if (end != buf)
	{
		if (i < 4)
			g->prevPct[i] = (float)std::max(0.0, std::min(100.0, v));
		else if (i == 4)
			g->prevMaxHp = (float)std::max(1.0, std::min(99999.0, v));
		else
			g->prevBars = (int)std::max(0.0, std::min(99.0, std::floor(v)));
	}
	syncPreviewEdits();
	redraw();
}

WNDPROC gOrigEdit = nullptr;

LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	const int pi = previewEditIndex(h);
	if (pi >= 0)
	{
		if (m == WM_KEYDOWN)
		{
			if (w == VK_RETURN || w == VK_ESCAPE)
			{
				if (w == VK_RETURN)
					commitPreview(pi);
				else
					syncPreviewEdits();
				SetFocus(g->hwnd);
				return 0;
			}
			if (w == VK_UP || w == VK_DOWN)
			{
				wchar_t buf[64] = {};
				GetWindowTextW(h, buf, 64);
				const float step = (pi == 4 ? 100.0f : 1.0f) * ((GetKeyState(VK_SHIFT) & 0x8000) ? 10.0f : 1.0f) * (w == VK_UP ? 1.0f : -1.0f);
				SetWindowTextW(h, numText((float)std::wcstod(buf, nullptr) + step).c_str());
				commitPreview(pi);
				return 0;
			}
			if (w == VK_TAB)
			{
				const bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
				int n = pi;
				for (int k = 0; k < kPrevCount; ++k)
				{
					n = (n + (back ? kPrevCount - 1 : 1)) % kPrevCount;
					if (previewEditUsable(n))
						break;
				}
				commitPreview(pi);
				SetFocus(g->edPrev[n]);
				SendMessageW(g->edPrev[n], EM_SETSEL, 0, -1);
				return 0;
			}
		}
		if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB))
			return 0;
		return CallWindowProcW(gOrigEdit, h, m, w, l);
	}
	if (m == WM_KEYDOWN)
	{
		if (w == VK_RETURN)
		{
			commitEdits();
			SetFocus(g->hwnd);
			return 0;
		}
		if (w == VK_ESCAPE)
		{
			syncEdits();
			SetFocus(g->hwnd);
			return 0;
		}
		if (w == VK_UP || w == VK_DOWN)
		{
			wchar_t buf[64] = {};
			GetWindowTextW(h, buf, 64);
			const float base = h == g->edScale ? 0.05f : 1.0f; // X, Y, Z, rotation and opacity step by 1
			const float step = base * ((GetKeyState(VK_SHIFT) & 0x8000) ? 10.0f : 1.0f) * (w == VK_UP ? 1.0f : -1.0f);
			const float v = (float)std::wcstod(buf, nullptr) + step;
			SetWindowTextW(h, numText(v).c_str());
			commitEdits();
			return 0;
		}
		if (w == VK_TAB)
		{
			const bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
			if (h == g->edRot || h == g->edAlpha)
			{
				HWND other = h == g->edRot ? g->edAlpha : g->edRot;
				commitEdits();
				SetFocus(other);
				SendMessageW(other, EM_SETSEL, 0, -1);
				return 0;
			}
			HWND order[4] = { g->edX, g->edY, g->edScale, g->edZ };
			int i = h == g->edX ? 0 : (h == g->edY ? 1 : (h == g->edScale ? 2 : 3));
			i = (i + (back ? 3 : 1)) % 4;
			if (!IsWindowEnabled(order[i]))
				i = (i + (back ? 3 : 1)) % 4;
			commitEdits();
			SetFocus(order[i]);
			SendMessageW(order[i], EM_SETSEL, 0, -1);
			return 0;
		}
	}
	if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB))
		return 0;
	return CallWindowProcW(gOrigEdit, h, m, w, l);
}

void positionControls()
{
	if (!g->edX)
		return;
	const gp::RectF rx = editRowRect(0), ry = editRowRect(1), rs = editRowRect(2), rz = editRowRect(3);
	MoveWindow(g->edX, (int)rx.X, (int)rx.Y, (int)rx.Width, (int)rx.Height, TRUE);
	MoveWindow(g->edY, (int)ry.X, (int)ry.Y, (int)ry.Width, (int)ry.Height, TRUE);
	MoveWindow(g->edScale, (int)rs.X, (int)rs.Y, (int)rs.Width, (int)rs.Height, TRUE);
	MoveWindow(g->edZ, (int)rz.X, (int)rz.Y, (int)rz.Width, (int)rz.Height, TRUE);
	const gp::RectF rr = editRotRect(), ra = editAlphaRect();
	MoveWindow(g->edRot, (int)rr.X, (int)rr.Y, (int)rr.Width, (int)rr.Height, TRUE);
	MoveWindow(g->edAlpha, (int)ra.X, (int)ra.Y, (int)ra.Width, (int)ra.Height, TRUE);
	for (int i = 0; i < kPrevCount; ++i)
	{
		const gp::RectF r = previewEditRect(i);
		if (g->edPrev[i])
			MoveWindow(g->edPrev[i], (int)r.X, (int)r.Y, (int)r.Width, (int)r.Height, TRUE);
	}
}

void createControls()
{
	g->editFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
							  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
	HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(g->hwnd, GWLP_HINSTANCE);
	HWND *targets[6] = { &g->edX, &g->edY, &g->edScale, &g->edZ, &g->edRot, &g->edAlpha };
	for (HWND *t : targets)
	{
		*t = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, g->hwnd, nullptr, inst, nullptr);
		SendMessageW(*t, WM_SETFONT, (WPARAM)g->editFont, TRUE);
		WNDPROC prev = (WNDPROC)SetWindowLongPtrW(*t, GWLP_WNDPROC, (LONG_PTR)editProc);
		if (!gOrigEdit)
			gOrigEdit = prev;
	}
	for (int i = 0; i < kPrevCount; ++i)
	{
		g->edPrev[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, g->hwnd, nullptr, inst, nullptr);
		SendMessageW(g->edPrev[i], WM_SETFONT, (WPARAM)g->editFont, TRUE);
		SetWindowLongPtrW(g->edPrev[i], GWLP_WNDPROC, (LONG_PTR)editProc);
	}
	positionControls();
	syncEdits();
	syncPreviewEdits();
}

// ---------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------

bool findHudCpp(fs::path start, fs::path &out)
{
	std::error_code ec;
	if (start.empty())
		return false;
	if (fs::is_regular_file(start, ec))
	{
		out = start;
		return true;
	}
	if (!fs::is_directory(start, ec))
		return false;
	start = fs::absolute(start, ec);
	for (int i = 0; i < 10 && !start.empty(); ++i)
	{
		const fs::path a = start / "projects" / "NarutoSenki" / "Classes" / "HudLayer.cpp";
		const fs::path b = start / "Classes" / "HudLayer.cpp";
		if (fs::is_regular_file(a, ec))
		{
			out = a;
			return true;
		}
		if (fs::is_regular_file(b, ec))
		{
			out = b;
			return true;
		}
		const fs::path parent = start.parent_path();
		if (parent == start)
			break;
		start = parent;
	}
	return false;
}

void resetCaches()
{
	g->atlasBmp.clear();
	g->frameBmp.clear();
	g->fonts.clear();
	g->fontBmp.clear();
}

void loadAtlases()
{
	resetCaches();
	g->atlases = hud::Atlases();
	std::string err;
	g->atlasesOk = !g->resDir.empty() && g->atlases.load(g->resDir, err);
	if (!g->atlasesOk)
	{
		setStatus(L"Could not load the game's sprites: " + W(err.empty() ? g->resDir.string() : err));
		return;
	}
	// keep the default preview characters when they exist, otherwise take the first available
	const auto chars = g->atlases.characters();
	auto has = [&](const std::string &c) { return std::find(chars.begin(), chars.end(), c) != chars.end(); };
	std::string *slots[6] = { &g->preview.player, &g->preview.bench1, &g->preview.bench2, &g->preview.enemy, &g->preview.ebench1, &g->preview.ebench2 };
	size_t next = 0;
	for (std::string *s : slots)
	{
		if (!has(*s) && !chars.empty())
			*s = chars[next++ % chars.size()];
	}
}

bool loadLayout()
{
	g->layout = hud::Layout();
	g->undo.clear();
	g->redo.clear();
	g->fileHasBlock = false;
	g->bars = hud::BarModes();
	g->fileHasBars = false;
	g->skins = hud::SpriteSkins();
	g->fileHasSkins = false;
	g->skinSources.clear();
	g->skinBmp.clear();
	g->fileHasCustom = false;

	std::vector<std::string> warnings;
	bool ok = false;
	const std::string text = g->hudCpp.empty() ? std::string() : hud::readTextFile(g->hudCpp, &ok);
	if (!ok)
	{
		setStatus(L"HudLayer.cpp not found: showing the built-in default layout. Use the Layout menu > Open HudLayer.cpp.");
	}
	else
	{
		g->fileHasBlock = g->layout.parse(text, warnings);
		std::vector<std::string> barWarnings;
		g->fileHasBars = g->bars.parse(text, barWarnings);
		std::vector<std::string> skinWarnings;
		g->fileHasSkins = g->skins.parse(text, skinWarnings);
		std::vector<std::string> customWarnings;
		g->fileHasCustom = g->layout.parseCustom(text, customWarnings);
		if (!g->fileHasBlock)
			setStatus(L"HudLayer.cpp has no HUDLAYOUT block yet: showing the defaults, saving will fail until it is added.");
		else if (!warnings.empty())
			setStatus(W(warnings.front()));
		else if (!g->fileHasBars)
			setStatus(L"Loaded the layout. HudLayer.cpp has no HUDBARS block: bar update modes can not be saved until it is added.");
		else if (!barWarnings.empty())
			setStatus(W(barWarnings.front()));
		else if (!g->fileHasSkins)
			setStatus(L"Loaded the layout. HudLayer.cpp has no HUDSKINS block: sprite images can not be replaced until it is added.");
		else if (!skinWarnings.empty())
			setStatus(W(skinWarnings.front()));
		else if (!g->fileHasCustom)
			setStatus(L"Loaded the layout. HudLayer.cpp has no HUDSPRITES block: custom sprites can not be saved until it is added.");
		else if (!customWarnings.empty())
			setStatus(W(customWarnings.front()));
		else
			setStatus(L"Loaded " + g->hudCpp.filename().wstring());
	}
	g->savedBlock = g->layout.generate("\n");
	g->savedBars = g->bars.generate("\n");
	g->savedSkins = g->skins.generate("\n");
	g->savedCustom = g->layout.generateCustom("\n");
	syncEdits();
	return ok && g->fileHasBlock;
}

bool openFileDialog()
{
	wchar_t buf[MAX_PATH * 2] = L"HudLayer.cpp";
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g->hwnd;
	ofn.lpstrFilter = L"HudLayer.cpp\0HudLayer.cpp\0C++ files\0*.cpp\0\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH * 2;
	ofn.lpstrTitle = L"Select HudLayer.cpp of the game";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;
	g->hudCpp = buf;
	g->resDir = g->hudCpp.parent_path().parent_path() / "Resources";
	loadAtlases();
	loadLayout();
	redraw();
	return true;
}

bool saveLayout()
{
	if (g->hudCpp.empty() && !openFileDialog())
		return false;

	bool ok = false;
	std::string text = hud::readTextFile(g->hudCpp, &ok);
	if (!ok)
	{
		MessageBoxW(g->hwnd, (L"Cannot read " + g->hudCpp.wstring()).c_str(), L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	const std::string block = g->layout.generate(hud::Layout::detectEol(text));
	if (!hud::Layout::replaceBlock(text, block))
	{
		MessageBoxW(g->hwnd,
					L"HudLayer.cpp has no HUDLAYOUT:BEGIN / HUDLAYOUT:END block, so there is nothing to replace.\n\n"
					L"Nothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}

	// The bar update code. A file without the HUDBARS block can still be saved as long as every
	// bar is on Rotate (nothing to write); otherwise stop before touching the file.
	if (hud::BarModes::hasBlock(text))
		hud::BarModes::replaceBlock(text, g->bars.generate(hud::Layout::detectEol(text)));
	else if (!g->bars.isDefault())
	{
		MessageBoxW(g->hwnd,
					L"HudLayer.cpp has no HUDBARS:BEGIN / HUDBARS:END block, so the bar update modes can not be written.\n\n"
					L"Nothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}

	// The sprite images. A file without the HUDSKINS block can still be saved as long as nothing is
	// replaced; otherwise stop before touching anything.
	if (hud::SpriteSkins::hasBlock(text))
		hud::SpriteSkins::replaceBlock(text, g->skins.generate(hud::Layout::detectEol(text)));
	else if (!g->skins.isDefault())
	{
		MessageBoxW(g->hwnd,
					L"HudLayer.cpp has no HUDSKINS:BEGIN / HUDSKINS:END block, so the replaced images can not be written.\n\n"
					L"Nothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}

	// The custom sprites. Same rule: no block is fine while there are no sprites.
	if (hud::Layout::hasCustomBlock(text))
		hud::Layout::replaceCustomBlock(text, g->layout.generateCustom(hud::Layout::detectEol(text)));
	else if (g->layout.count() > g->layout.catalogCount())
	{
		MessageBoxW(g->hwnd,
					L"HudLayer.cpp has no HUDSPRITES:BEGIN / HUDSPRITES:END block, so the custom sprites can not be written.\n\n"
					L"Nothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}

	// Images picked from outside the Resources folder are copied in first, so the game never refers to a missing file.
	std::vector<std::string> images = g->skins.usedImages();
	for (int e = g->layout.catalogCount(); e < g->layout.count(); ++e)
		if (!g->layout.custom(e).atlasFrame)
			images.push_back(g->layout.custom(e).image);
	{
		std::error_code cec;
		for (const std::string &rel : images)
		{
			const auto it = g->skinSources.find(rel);
			if (it == g->skinSources.end())
				continue;
			const fs::path dest = g->resDir / fs::path(rel);
			fs::create_directories(dest.parent_path(), cec);
			fs::copy_file(it->second, dest, fs::copy_options::overwrite_existing, cec);
			if (cec)
			{
				MessageBoxW(g->hwnd, (L"Cannot copy the image to " + dest.wstring() + L"\n\nNothing was written.").c_str(), L"DebugTool", MB_OK | MB_ICONERROR);
				return false;
			}
		}
	}

	std::error_code ec;
	fs::path bak = g->hudCpp;
	bak += ".bak";
	fs::copy_file(g->hudCpp, bak, fs::copy_options::overwrite_existing, ec);
	if (ec)
	{
		if (MessageBoxW(g->hwnd, L"The backup copy (HudLayer.cpp.bak) could not be written. Save anyway?", L"DebugTool",
						MB_YESNO | MB_ICONWARNING) != IDYES)
			return false;
	}

	FILE *f = _wfopen(g->hudCpp.c_str(), L"wb");
	if (!f || std::fwrite(text.data(), 1, text.size(), f) != text.size())
	{
		if (f)
			std::fclose(f);
		MessageBoxW(g->hwnd, (L"Cannot write " + g->hudCpp.wstring()).c_str(), L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	std::fclose(f);

	g->savedBlock = g->layout.generate("\n");
	g->savedBars = g->bars.generate("\n");
	g->savedSkins = g->skins.generate("\n");
	g->savedCustom = g->layout.generateCustom("\n");
	g->fileHasCustom = hud::Layout::hasCustomBlock(text);
	for (const std::string &rel : images)
		g->skinSources.erase(rel); // copied: from now on read from Resources
	g->skinBmp.clear();
	g->fileHasSkins = hud::SpriteSkins::hasBlock(text);
	g->fileHasBlock = true;
	g->fileHasBars = hud::BarModes::hasBlock(text);
	setStatus(L"Saved to " + g->hudCpp.filename().wstring() + L" (previous version: HudLayer.cpp.bak). Rebuild the game to see it.");
	redraw();
	return true;
}

void reloadLayout()
{
	if (isDirty() && MessageBoxW(g->hwnd, L"Discard your unsaved changes and reload HudLayer.cpp?", L"DebugTool", MB_YESNO | MB_ICONQUESTION) != IDYES)
		return;
	loadAtlases();
	loadLayout();
	redraw();
}

// ---------------------------------------------------------------------------------------
// Scene drawing
// ---------------------------------------------------------------------------------------

void drawText(gp::Graphics &gr, const std::wstring &s, const gp::RectF &r, gp::Font *font, const gp::Color &col,
			  gp::StringAlignment h = gp::StringAlignmentNear, gp::StringAlignment v = gp::StringAlignmentCenter)
{
	gp::StringFormat sf;
	sf.SetAlignment(h);
	sf.SetLineAlignment(v);
	sf.SetTrimming(gp::StringTrimmingEllipsisCharacter);
	sf.SetFormatFlags(gp::StringFormatFlagsNoWrap);
	gp::SolidBrush br(col);
	gr.DrawString(s.c_str(), -1, font, r, &sf, &br);
}

std::vector<int> drawOrder()
{
	std::vector<int> v;
	for (int e = 0; e < g->layout.count(); ++e)
		if (g->layout.exists(e, g->mode))
			v.push_back(e);
	// The game's order: the UI batch is one node at z 0 holding its own children, so its elements
	// sort as z 0 (before other z 0 elements, which are added after it) and among themselves by z.
	auto key = [&](int e) { return g->layout.def(e).batched ? 0 : g->layout.z(e); };
	std::stable_sort(v.begin(), v.end(), [&](int a, int b) {
		if (key(a) != key(b))
			return key(a) < key(b);
		const bool ba = g->layout.def(a).batched, bb = g->layout.def(b).batched;
		if (ba != bb)
			return ba;
		return ba ? g->layout.z(a) < g->layout.z(b) : false;
	});
	return v;
}

void drawSelection(gp::Graphics &gr, int e, const Geo &geo, bool selectedStyle)
{
	const gp::RectF box = elementRectPx(geo);
	if (!selectedStyle)
	{
		gp::Pen pen(C(255, 255, 255, 150), 1.0f);
		gr.DrawRectangle(&pen, box.X, box.Y, box.Width, box.Height);
		return;
	}

	const hud::Place pl = curPlace(e);
	gp::Pen pen(C(255, 190, 40), 2.0f);
	gr.DrawRectangle(&pen, box.X, box.Y, box.Width, box.Height);

	// pivot cross (the point the position refers to)
	const gp::PointF pv = toPx(geo.posX, geo.posY);
	gp::Pen cross(C(255, 190, 40), 1.0f);
	gr.DrawLine(&cross, pv.X - 6, pv.Y, pv.X + 6, pv.Y);
	gr.DrawLine(&cross, pv.X, pv.Y - 6, pv.X, pv.Y + 6);

	if (g->showAnchors)
	{
		float rx, ry;
		hud::anchorRef(pl.anchor, designW(), designH(), rx, ry);
		const gp::PointF a = toPx(rx, ry);
		gp::Pen link(C(90, 200, 255, 200), 1.0f);
		link.SetDashStyle(gp::DashStyleDash);
		gr.DrawLine(&link, a.X, a.Y, pv.X, pv.Y);
		gp::PointF dia[4] = { gp::PointF(a.X, a.Y - 6), gp::PointF(a.X + 6, a.Y), gp::PointF(a.X, a.Y + 6), gp::PointF(a.X - 6, a.Y) };
		gp::SolidBrush fill(C(90, 200, 255));
		gr.FillPolygon(&fill, dia, 4);
	}

	// tag above (or below) the box
	const hud::ElemDef &d = g->layout.def(e);
	const std::wstring tag = W(d.title) + L"   " + W(hud::anchorName(pl.anchor)) + L" (" + numText(pl.x) + L", " + numText(pl.y) + L")" +
							 (d.canScale ? L"   x" + numText(pl.scale) : L"");
	const float tw = 8.0f + (float)tag.size() * 6.6f;
	float ty = box.Y - 22.0f;
	if (ty < canvasRect().Y + 2)
		ty = box.GetBottom() + 4.0f;
	float tx = std::max(canvasRect().X + 2, std::min(box.X, canvasRect().GetRight() - tw - 2));
	gp::SolidBrush bg(C(20, 22, 28, 225));
	gr.FillRectangle(&bg, tx, ty, tw, 18.0f);
	drawText(gr, tag, gp::RectF(tx + 4, ty, tw, 18.0f), g->fontTag.get(), C(255, 210, 110));
}

void drawCanvas(gp::Graphics &gr)
{
	const gp::RectF c = canvasRect();
	gp::SolidBrush back(C(27, 29, 35));
	gr.FillRectangle(&back, c);
	gr.SetClip(c);

	const gp::RectF s = screenRect();
	gp::LinearGradientBrush grad(s, C(44, 54, 70), C(26, 31, 40), gp::LinearGradientModeVertical);
	gr.FillRectangle(&grad, s);

	const float z = zoom();
	const float dw = designW(), dh = designH();
	if (g->showGrid)
	{
		for (int x = 0; x <= (int)dw; x += 10)
		{
			gp::Pen p(C(255, 255, 255, x % 50 == 0 ? 34 : 13), 1.0f);
			gr.DrawLine(&p, s.X + x * z, s.Y, s.X + x * z, s.GetBottom());
		}
		for (int y = 0; y <= (int)dh; y += 10)
		{
			gp::Pen p(C(255, 255, 255, y % 50 == 0 ? 34 : 13), 1.0f);
			gr.DrawLine(&p, s.X, s.Y + y * z, s.GetRight(), s.Y + y * z);
		}
	}
	gp::Pen centre(C(255, 255, 255, 60), 1.0f);
	centre.SetDashStyle(gp::DashStyleDot);
	gr.DrawLine(&centre, s.X + s.Width / 2, s.Y, s.X + s.Width / 2, s.GetBottom());
	gr.DrawLine(&centre, s.X, s.Y + s.Height / 2, s.GetRight(), s.Y + s.Height / 2);

	if (!g->atlasesOk)
	{
		drawText(gr, L"Sprites not found. Use Layout > Open HudLayer.cpp and pick the file inside the game's repository.", s, g->fontNormal.get(),
				 C(230, 120, 120), gp::StringAlignmentCenter);
	}
	else
	{
		const auto order = drawOrder();
		for (int e : order)
		{
			Geo geo;
			elementGeo(e, g->platform, g->mode, geo);
			drawElement(gr, e, geo);
		}
		if (g->showLabels)
		{
			for (int e : order)
			{
				Geo geo;
				elementGeo(e, g->platform, g->mode, geo);
				const gp::RectF box = elementRectPx(geo);
				if (box.GetRight() < c.X || box.X > c.GetRight() || box.GetBottom() < c.Y || box.Y > c.GetBottom())
					continue;
				gp::Pen p(C(255, 255, 255, 40), 1.0f);
				gr.DrawRectangle(&p, box.X, box.Y, box.Width, box.Height);
				drawText(gr, W(g->layout.def(e).id), gp::RectF(box.X + 1, box.Y, 120, 14), g->fontTag.get(), C(255, 255, 255, 120));
			}
		}
		if (g->hover >= 0 && g->hover != g->selected && g->layout.exists(g->hover, g->mode))
		{
			Geo geo;
			elementGeo(g->hover, g->platform, g->mode, geo);
			drawSelection(gr, g->hover, geo, false);
		}
		if (g->selected >= 0 && g->layout.exists(g->selected, g->mode))
		{
			Geo geo;
			elementGeo(g->selected, g->platform, g->mode, geo);
			drawSelection(gr, g->selected, geo, true);
		}
	}

	gr.ResetClip();
	gp::Pen border(C(120, 140, 170), 1.0f);
	gr.DrawRectangle(&border, s.X, s.Y, s.Width, s.Height);

	wchar_t dim[160];
	std::swprintf(dim, 160, L"%ls  %ls  -  %.1f x %.0f design units  (x%.2f)", g->platform == hud::Platform::Desktop ? L"Desktop" : L"Mobile",
				  kAspects[g->aspect].name, designW(), designH(), zoom());
	drawText(gr, dim, gp::RectF(s.X, s.GetBottom() + 3, s.Width, 18), g->fontSmall.get(), C(150, 160, 180));
}

void drawButton(gp::Graphics &gr, int b, const std::wstring &text, bool enabled, bool accent)
{
	const gp::RectF r = buttonRect(b);
	const bool hot = g->hoverButton == b && enabled;
	gp::SolidBrush bg(accent ? (hot ? C(52, 130, 220) : C(40, 105, 190)) : (hot ? C(70, 80, 100) : C(48, 54, 66)));
	gr.FillRectangle(&bg, r);
	gp::Pen border(C(255, 255, 255, 30), 1.0f);
	gr.DrawRectangle(&border, r.X, r.Y, r.Width, r.Height);
	drawText(gr, text, r, g->fontNormal.get(), enabled ? C(235, 238, 245) : C(110, 116, 130), gp::StringAlignmentCenter);
}

void drawTopBar(gp::Graphics &gr)
{
	gp::SolidBrush bar(C(32, 36, 44));
	gr.FillRectangle(&bar, 0.0f, 0.0f, (float)g->cw, kTopBar);

	// Config button: hamburger icon, "Platform / Mode", dropdown arrow
	const gp::RectF cr = buttonRect(BTN_CONFIG);
	drawButton(gr, BTN_CONFIG, L"", true, false);
	gp::Pen icon(C(235, 238, 245), 2.0f);
	for (int i = 0; i < 3; ++i)
		gr.DrawLine(&icon, cr.X + 10, cr.Y + 10 + i * 6.0f, cr.X + 24, cr.Y + 10 + i * 6.0f);
	const std::wstring cfg = std::wstring(g->platform == hud::Platform::Desktop ? L"Desktop" : L"Mobile") + L"  /  " +
							 (g->mode == hud::Mode::Normal ? L"Normal" : L"Duels");
	drawText(gr, cfg, gp::RectF(cr.X + 34, cr.Y, cr.Width - 60, cr.Height), g->fontBold.get(), C(235, 238, 245));
	gp::PointF tri[3] = { gp::PointF(cr.GetRight() - 22, cr.Y + 13), gp::PointF(cr.GetRight() - 10, cr.Y + 13), gp::PointF(cr.GetRight() - 16, cr.Y + 20) };
	gp::SolidBrush tb(C(235, 238, 245));
	gr.FillPolygon(&tb, tri, 3);

	drawButton(gr, BTN_SAVE, isDirty() ? L"Save *" : L"Save", true, isDirty());
	drawButton(gr, BTN_RELOAD, L"Reload", true, false);
	drawButton(gr, BTN_UNDO, L"Undo", !g->undo.empty(), false);
	drawButton(gr, BTN_REDO, L"Redo", !g->redo.empty(), false);
	drawButton(gr, BTN_ADD_SPRITE, L"Add image...", true, false);
	drawButton(gr, BTN_ADD_FRAME, L"Add from atlas...", g->atlasesOk, false);

	drawText(gr, L"HUD editor", gp::RectF(850, 0, (float)g->cw - 850 - kPanelW - 12, kTopBar), g->fontBold.get(), C(150, 160, 180),
			 gp::StringAlignmentFar);
}

void drawPanelContent(gp::Graphics &gr)
{
	const gp::RectF p = panelRect();
	gp::SolidBrush bg(C(32, 36, 44));
	gr.FillRectangle(&bg, p);
	gp::Pen edge(C(255, 255, 255, 25), 1.0f);
	gr.DrawLine(&edge, p.X, p.Y, p.X, p.GetBottom());

	drawText(gr, L"Elements", gp::RectF(p.X + 10, p.Y + 4, 200, 22), g->fontBold.get(), C(200, 206, 220));
	drawText(gr, L"click, or Tab / Shift+Tab", gp::RectF(p.X + 10, p.Y + 4, p.Width - 20, 22), g->fontSmall.get(), C(120, 128, 146), gp::StringAlignmentFar);

	// list
	const gp::RectF lr = listRect();
	gp::SolidBrush lbg(C(24, 27, 34));
	gr.FillRectangle(&lbg, lr);
	gr.SetClip(lr);
	const auto rows = buildRows();
	for (size_t i = 0; i < rows.size(); ++i)
	{
		const float y = lr.Y + (float)i * kRowH - (float)g->listScroll;
		if (y + kRowH < lr.Y || y > lr.GetBottom())
			continue;
		const gp::RectF rr(lr.X, y, lr.Width, kRowH);
		if (rows[i].header)
		{
			gp::SolidBrush hb(C(40, 45, 57));
			gr.FillRectangle(&hb, rr);
			drawText(gr, rows[i].text, gp::RectF(rr.X + 8, rr.Y, rr.Width - 8, rr.Height), g->fontBold.get(), C(150, 160, 185));
		}
		else
		{
			const bool sel = rows[i].elem == g->selected;
			if (sel)
			{
				gp::SolidBrush sb(C(60, 100, 170));
				gr.FillRectangle(&sb, rr);
			}
			drawText(gr, rows[i].text, gp::RectF(rr.X + 18, rr.Y, rr.Width - 40, rr.Height), g->fontNormal.get(), sel ? C(255, 255, 255) : C(205, 210, 222));
			if (g->layout.isOverride(rows[i].elem, g->platform, g->mode))
			{
				gp::SolidBrush ob(C(255, 170, 60));
				gr.FillEllipse(&ob, rr.GetRight() - 16.0f, rr.Y + 7.0f, 8.0f, 8.0f);
			}
			if (g->skins.has(rows[i].elem, g->mode))
			{
				gp::SolidBrush ib(C(90, 200, 130)); // green dot: replaced image
				gr.FillEllipse(&ib, rr.GetRight() - 30.0f, rr.Y + 7.0f, 8.0f, 8.0f);
			}
		}
	}
	gr.ResetClip();

	// properties
	const float top = propsTop();
	gr.SetClip(g->props.view);
	gp::Pen sep(C(255, 255, 255, 25), 1.0f);
	gr.DrawLine(&sep, p.X + 8, g->props.view.Y, p.GetRight() - 8, g->props.view.Y);

	if (g->selected < 0)
	{
		drawText(gr, L"Nothing selected. Click an element in the preview or in the list.", gp::RectF(p.X + 12, top, p.Width - 24, 40), g->fontNormal.get(), C(140, 148, 166));
		return;
	}

	const hud::ElemDef &d = g->layout.def(g->selected);
	const hud::Place pl = curPlace(g->selected);
	drawText(gr, W(d.title), gp::RectF(p.X + 12, top, p.Width - 24, 24), g->fontBold.get(), C(235, 238, 245));
	drawText(gr, L"Anchor (screen point)", gp::RectF(p.X + 14, top + 26, 150, 20), g->fontSmall.get(), C(130, 140, 160));

	for (int i = 0; i < 9; ++i)
	{
		const gp::RectF cell = anchorCellRect(i);
		const bool on = (int)pl.anchor == i;
		gp::SolidBrush cb(on ? C(255, 190, 40) : C(52, 58, 72));
		gr.FillRectangle(&cb, cell);
		gp::Pen cp(C(255, 255, 255, 40), 1.0f);
		gr.DrawRectangle(&cp, cell.X, cell.Y, cell.Width, cell.Height);
	}

	drawText(gr, L"X", gp::RectF(p.X + 124, editRowRect(0).Y, 40, 24), g->fontNormal.get(), C(200, 206, 220));
	drawText(gr, L"Y", gp::RectF(p.X + 124, editRowRect(1).Y, 40, 24), g->fontNormal.get(), C(200, 206, 220));
	drawText(gr, L"Scale", gp::RectF(p.X + 124, editRowRect(2).Y, 44, 24), g->fontNormal.get(), d.canScale ? C(200, 206, 220) : C(100, 106, 120));
	drawText(gr, L"Z order", gp::RectF(p.X + 14, editRowRect(3).Y, 100, 24), g->fontNormal.get(), C(200, 206, 220));
	if (d.batched)
		drawText(gr, L"in the UI batch: only orders against other batch elements", gp::RectF(p.X + 14, editRowRect(3).Y + 22, p.Width - 28, 16), g->fontTag.get(), C(150, 160, 180));

	const bool canFollow = g->mode == hud::Mode::Duel && d.inNormal && g->layout.isOverride(g->selected, g->platform, g->mode);
	drawButton(gr, BTN_RESET, L"Reset to default", true, false);
	drawButton(gr, BTN_FOLLOW, L"Follow Normal layout", canFollow, false);

	Geo geo;
	elementGeo(g->selected, g->platform, g->mode, geo);
	const hud::Place def = g->layout.builtin(g->selected, g->platform, g->mode);
	wchar_t line[200];
	float y = top + 220;
	if (!d.custom)
	{
	std::swprintf(line, 200, L"On screen: (%.1f, %.1f)   size %.0f x %.0f", geo.posX, geo.posY, geo.cw * geo.scale, geo.ch * geo.scale);
	drawText(gr, line, gp::RectF(p.X + 12, y, p.Width - 24, 18), g->fontSmall.get(), C(150, 160, 180));
	const std::wstring defText = L"Default: " + W(hud::anchorName(def.anchor)) + L" (" + numText(def.x) + L", " + numText(def.y) + L")";
	drawText(gr, defText, gp::RectF(p.X + 12, y + 18, p.Width - 24, 18), g->fontSmall.get(), C(150, 160, 180));
	if (g->layout.isOverride(g->selected, g->platform, g->mode))
		drawText(gr, L"Duels use their own placement for this element.", gp::RectF(p.X + 12, y + 36, p.Width - 24, 18), g->fontSmall.get(), C(255, 170, 60));
	else if (g->mode == hud::Mode::Duel && d.inNormal && !d.custom)
		drawText(gr, L"Duels follow the Normal layout (move it to override).", gp::RectF(p.X + 12, y + 36, p.Width - 24, 18), g->fontSmall.get(), C(150, 160, 180));
	if (!d.canScale)
		drawText(gr, L"The game animates this element's scale, so scale is not used.", gp::RectF(p.X + 12, y + 54, p.Width - 24, 18), g->fontSmall.get(), C(150, 160, 180));
	}

	// Custom sprite properties
	if (d.custom)
	{
		const hud::CustomSprite &c = g->layout.custom(g->selected);
		gr.DrawLine(&sep, p.X + 8, top + 216.0f, p.GetRight() - 8, top + 216.0f);
		drawText(gr, L"Rotation", gp::RectF(p.X + 14, editRotRect().Y, 60, 24), g->fontNormal.get(), C(200, 206, 220));
		drawText(gr, L"Opacity %", gp::RectF(p.X + 146, editAlphaRect().Y, 72, 24), g->fontNormal.get(), C(200, 206, 220));
		drawButton(gr, BTN_SPR_FLIPX, c.flipX ? L"Flip X *" : L"Flip X", true, c.flipX);
		drawButton(gr, BTN_SPR_FLIPY, c.flipY ? L"Flip Y *" : L"Flip Y", true, c.flipY);
		drawButton(gr, BTN_SPR_NORMAL, c.inNormal ? L"Normal *" : L"Normal", true, c.inNormal);
		drawButton(gr, BTN_SPR_DUEL, c.inDuel ? L"Duels *" : L"Duels", true, c.inDuel);
		drawButton(gr, BTN_SPR_IMAGE, L"Image file...", true, false);
		drawButton(gr, BTN_SPR_FRAME, L"Atlas frame...", g->atlasesOk, false);
		drawButton(gr, BTN_SPR_DELETE, L"Delete", true, false);
		drawText(gr, (c.atlasFrame ? L"Atlas frame: " : L"Image file: ") + W(c.image), gp::RectF(p.X + 12, top + 318.0f, p.Width - 24, 28), g->fontTag.get(), C(130, 140, 160));
	}

	// Sprite image (replaced per game mode)
	if (d.kind == hud::Kind::Sprite && !d.custom)
	{
		const float iy = top + 278.0f;
		gr.DrawLine(&sep, p.X + 8, iy - 4, p.GetRight() - 8, iy - 4);
		if (d.skinnable)
		{
			const bool duel = g->mode == hud::Mode::Duel;
			const bool has = g->skins.has(g->selected, g->mode);
			const std::wstring head = std::wstring(duel ? L"Image in Duels: " : L"Image in Normal modes: ") +
									  (has ? (hud::SpriteSkins::isFrame(g->skins.image(g->selected, g->mode)) ? L"atlas " + W(g->skins.image(g->selected, g->mode).substr(1)) : W(g->skins.image(g->selected, g->mode))) : L"game default");
			drawText(gr, head, gp::RectF(p.X + 12, iy, p.Width - 24, 18), g->fontSmall.get(), has ? C(90, 200, 130) : C(150, 160, 180));
			drawText(gr, duel ? L"Only Duels / Arcade use it; the normal modes keep theirs." : L"Only the normal modes use it; Duels keep theirs.",
					 gp::RectF(p.X + 12, iy + 18, p.Width - 24, 18), g->fontTag.get(), C(130, 140, 160));
			drawButton(gr, BTN_SKIN_PICK, L"Image file...", true, false);
			drawButton(gr, BTN_SKIN_FRAME, L"Atlas frame...", g->atlasesOk, false);
			drawButton(gr, BTN_SKIN_RESET, L"Game image", has, false);
		}
		else
			drawText(gr, L"Image can not be replaced: the game swaps this sprite while playing.", gp::RectF(p.X + 12, iy, p.Width - 24, 32), g->fontTag.get(), C(130, 140, 160));
	}
}

void drawPanel(gp::Graphics &gr)
{
	drawPanelContent(gr);
	gr.ResetClip();
	g->props.draw(gr);
}

void drawPreviewStrip(gp::Graphics &gr)
{
	const gp::RectF s = previewStripRect();
	gp::SolidBrush bg(C(28, 31, 39));
	gr.FillRectangle(&bg, s);
	gp::Pen edge(C(255, 255, 255, 25), 1.0f);
	gr.DrawLine(&edge, s.X, s.Y, s.GetRight(), s.Y);
	static const wchar_t *const names[kPrevCount] = { L"HP %", L"CKR %", L"Enemy HP %", L"Enemy CKR %", L"Max HP", L"Chakra bars" };
	for (int i = 0; i < kPrevCount; ++i)
	{
		const gp::RectF slot = previewSlotRect(i);
		const gp::RectF er = previewEditRect(i);
		drawText(gr, names[i], gp::RectF(slot.X, slot.Y, er.X - slot.X - 2.0f, slot.Height), g->fontSmall.get(),
				 previewEditUsable(i) ? C(170, 178, 196) : C(95, 100, 114), gp::StringAlignmentFar);
	}
}

void drawStatus(gp::Graphics &gr)
{
	const float y = (float)g->ch - kStatusBar;
	gp::SolidBrush bg(C(26, 29, 36));
	gr.FillRectangle(&bg, 0.0f, y, (float)g->cw, kStatusBar);

	std::wstring text;
	if (!g->status.empty() && GetTickCount() - g->statusTick < 15000)
		text = g->status;
	else
		text = L"Drag to move   |   arrows nudge (Shift x10, Ctrl x0.5)   |   Shift locks axis, Alt = no snap, Ctrl+click picks the element underneath   |   Ctrl+Z / Ctrl+Y / Ctrl+S";
	drawText(gr, text, gp::RectF(10, y, (float)g->cw - 360, kStatusBar), g->fontSmall.get(), C(170, 178, 196));

	const std::wstring file = g->hudCpp.empty() ? L"(no HudLayer.cpp)" : g->hudCpp.filename().wstring() + (isDirty() ? L"  - unsaved changes" : L"");
	drawText(gr, file, gp::RectF((float)g->cw - 350, y, 340, kStatusBar), g->fontSmall.get(), isDirty() ? C(255, 190, 40) : C(130, 140, 160),
			 gp::StringAlignmentFar);
}

void ensureBackBuffer(HDC hdc)
{
	if (g->memDC && g->memW == g->cw && g->memH == g->ch)
		return;
	if (g->memDC)
	{
		SelectObject(g->memDC, g->oldBmp);
		DeleteObject(g->memBmp);
		DeleteDC(g->memDC);
	}
	g->memDC = CreateCompatibleDC(hdc);
	g->memBmp = CreateCompatibleBitmap(hdc, std::max(1, g->cw), std::max(1, g->ch));
	g->oldBmp = (HBITMAP)SelectObject(g->memDC, g->memBmp);
	g->memW = g->cw;
	g->memH = g->ch;
}

void paint()
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(g->hwnd, &ps);
	ensureBackBuffer(hdc);
	{
		gp::Graphics gr(g->memDC);
		gr.SetInterpolationMode(gp::InterpolationModeNearestNeighbor);
		gr.SetPixelOffsetMode(gp::PixelOffsetModeHalf);
		gr.SetTextRenderingHint(gp::TextRenderingHintClearTypeGridFit);
		gr.Clear(C(24, 26, 32));
		drawCanvas(gr);
		drawPanel(gr);
		drawTopBar(gr);
		drawStatus(gr);
		drawPreviewStrip(gr);
	}
	BitBlt(hdc, 0, 0, g->cw, g->ch, g->memDC, 0, 0, SRCCOPY);
	EndPaint(g->hwnd, &ps);
}

// ---------------------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------------------

bool inRect(const gp::RectF &r, POINT p) { return r.Contains((gp::REAL)p.x, (gp::REAL)p.y) != FALSE; }

int buttonAt(POINT p)
{
	for (int b = 0; b < BTN_COUNT; ++b)
	{
		if ((b == BTN_RESET || b == BTN_FOLLOW || b == BTN_SKIN_PICK || b == BTN_SKIN_FRAME || b == BTN_SKIN_RESET) && g->selected < 0)
			continue;
		if ((b == BTN_SKIN_PICK || b == BTN_SKIN_FRAME || b == BTN_SKIN_RESET) && !g->layout.def(g->selected).skinnable)
			continue;
		if ((b >= BTN_SPR_FLIPX && b <= BTN_SPR_FRAME) && (g->selected < 0 || !g->layout.isCustom(g->selected)))
			continue;
		const bool inProps = buttonRect(b).X >= panelRect().X && buttonRect(b).Y != 7.0f; // not the top bar
		if (inRect(buttonRect(b), p) && (!inProps || g->props.contains(p.x, p.y)))
			return b;
	}
	return BTN_NONE;
}

int anchorCellAt(POINT p)
{
	if (g->selected < 0 || !g->props.contains(p.x, p.y))
		return -1;
	for (int i = 0; i < 9; ++i)
		if (inRect(anchorCellRect(i), p))
			return i;
	return -1;
}

// Elements under the point, top-most first.
std::vector<int> elementsAt(POINT p)
{
	std::vector<int> hits;
	if (!g->atlasesOk || !inRect(canvasRect(), p))
		return hits;
	const auto order = drawOrder();
	for (auto it = order.rbegin(); it != order.rend(); ++it)
	{
		Geo geo;
		elementGeo(*it, g->platform, g->mode, geo);
		gp::RectF box = elementRectPx(geo);
		// tiny elements stay easy to grab
		if (box.Width < 8)
			box.Inflate(4, 0);
		if (box.Height < 8)
			box.Inflate(0, 4);
		if (inRect(box, p))
			hits.push_back(*it);
	}
	return hits;
}

void cycleSelection(int dir)
{
	std::vector<int> v;
	for (int e = 0; e < g->layout.count(); ++e)
		if (g->layout.exists(e, g->mode))
			v.push_back(e);
	if (v.empty())
		return;
	auto it = std::find(v.begin(), v.end(), g->selected);
	int i = it == v.end() ? (dir > 0 ? 0 : (int)v.size() - 1) : (int)(it - v.begin()) + dir;
	i = (i + (int)v.size()) % (int)v.size();
	select(v[i]);
}

// ---------------------------------------------------------------------------------------
// Config menu
// ---------------------------------------------------------------------------------------

void setPlatform(hud::Platform p)
{
	if (g->platform == p)
		return;
	g->platform = p;
	g->aspect = p == hud::Platform::Desktop ? 2 : 5; // 16:9 for desktop, 20:9 for phones
	syncEdits();
	redraw();
}

void setMode(hud::Mode m)
{
	if (g->mode == m)
		return;
	g->mode = m;
	if (g->selected >= 0 && !g->layout.exists(g->selected, m) && !g->layout.isCustom(g->selected))
		g->selected = -1;
	g->listScroll = 0;
	syncEdits();
	syncPreviewEdits();
	redraw();
}

bool confirmClose();
void (*gBackToMenu)() = nullptr;

void showConfigMenu()
{
	HMENU m = CreatePopupMenu();
	HMENU aspect = CreatePopupMenu();
	HMENU snap = CreatePopupMenu();

	AppendMenuW(m, MF_STRING | MF_DISABLED, 0, L"Editing layout for");
	AppendMenuW(m, MF_STRING, ID_PLATFORM + 0, L"Desktop (Windows / Linux / macOS)");
	AppendMenuW(m, MF_STRING, ID_PLATFORM + 1, L"Mobile (Android / iOS)");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(m, MF_STRING, ID_MODE + 0, L"Normal game modes");
	AppendMenuW(m, MF_STRING, ID_MODE + 1, L"Duels / Arcade (1 vs 1 arena)");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

	for (int i = 0; i < kAspectCount; ++i)
	{
		wchar_t buf[96];
		std::swprintf(buf, 96, L"%ls   (%.0f x 320)", kAspects[i].name, 320.0f * kAspects[i].ratio);
		AppendMenuW(aspect, MF_STRING, ID_ASPECT + i, buf);
	}
	for (int i = 0; i < kSnapCount; ++i)
	{
		wchar_t buf[32];
		if (kSnapSteps[i] == 0)
			std::swprintf(buf, 32, L"Off");
		else
			std::swprintf(buf, 32, L"%d px", kSnapSteps[i]);
		AppendMenuW(snap, MF_STRING, ID_SNAP + i, buf);
	}
	AppendMenuW(m, MF_POPUP, (UINT_PTR)aspect, L"Preview screen shape");
	AppendMenuW(m, MF_POPUP, (UINT_PTR)snap, L"Snap to");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(m, MF_STRING | (g->showGrid ? MF_CHECKED : 0), ID_GRID, L"Show grid");
	AppendMenuW(m, MF_STRING | (g->showLabels ? MF_CHECKED : 0), ID_LABELS, L"Show element names");
	AppendMenuW(m, MF_STRING | (g->showAnchors ? MF_CHECKED : 0), ID_ANCHORS, L"Show anchor of the selection");
	AppendMenuW(m, MF_STRING | (g->autoAnchor ? MF_CHECKED : 0), ID_AUTOANCHOR, L"Pick the nearest anchor after a drag");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

	// HP / CKR bar update: one submenu per bar.
	HMENU barsMenu = CreatePopupMenu();
	for (int b = 0; b < hud::kBarCount; ++b)
	{
		const hud::BarSetting s = g->bars.get((hud::BarId)b);
		HMENU bm = CreatePopupMenu();
		const UINT base = ID_BAR + b * 16;
		AppendMenuW(bm, MF_STRING, base + BARI_ROTATE, L"Rotate (default, the game's own update)");
		AppendMenuW(bm, MF_STRING, base + BARI_SCALE, L"Scale (by current percentage)");
		AppendMenuW(bm, MF_SEPARATOR, 0, nullptr);
		const UINT grey = s.mode == hud::BarMode::Scale ? 0 : MF_GRAYED;
		AppendMenuW(bm, MF_STRING | grey, base + BARI_AXIS_X, L"Scale direction: X");
		AppendMenuW(bm, MF_STRING | grey, base + BARI_AXIS_Y, L"Scale direction: Y");
		AppendMenuW(bm, MF_SEPARATOR, 0, nullptr);
		for (int a = 0; a < 3; ++a)
			AppendMenuW(bm, MF_STRING | grey, base + BARI_ANCHOR0 + a, (L"Anchor: " + W(hud::barAnchorName(s.axis, a))).c_str());
		CheckMenuRadioItem(bm, base + BARI_ROTATE, base + BARI_SCALE, base + (s.mode == hud::BarMode::Scale ? BARI_SCALE : BARI_ROTATE), MF_BYCOMMAND);
		CheckMenuRadioItem(bm, base + BARI_AXIS_X, base + BARI_AXIS_Y, base + (s.axis == hud::BarAxis::X ? BARI_AXIS_X : BARI_AXIS_Y), MF_BYCOMMAND);
		CheckMenuRadioItem(bm, base + BARI_ANCHOR0, base + BARI_ANCHOR0 + 2, base + BARI_ANCHOR0 + s.anchor, MF_BYCOMMAND);
		std::wstring title = W(hud::barTitle((hud::BarId)b));
		title += s.mode == hud::BarMode::Rotate ? L"   -   Rotate" : (L"   -   Scale " + std::wstring(s.axis == hud::BarAxis::X ? L"X" : L"Y") + L", " + W(hud::barAnchorName(s.axis, s.anchor)));
		AppendMenuW(barsMenu, MF_POPUP, (UINT_PTR)bm, title.c_str());
	}
	AppendMenuW(m, MF_POPUP, (UINT_PTR)barsMenu, L"HP / CKR bar update");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(m, MF_STRING | (g->selected >= 0 ? 0 : MF_GRAYED), ID_RESET_ELEM, L"Reset selected element to its default");
	AppendMenuW(m, MF_STRING, ID_RESET_ALL, L"Reset every element of this layout to its default");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(m, MF_STRING, ID_OPEN_FILE, L"Open another HudLayer.cpp...");
	AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(m, MF_STRING, ID_MAIN_MENU, L"Back to main menu");

	CheckMenuRadioItem(m, ID_PLATFORM, ID_PLATFORM + 1, ID_PLATFORM + (int)g->platform, MF_BYCOMMAND);
	CheckMenuRadioItem(m, ID_MODE, ID_MODE + 1, ID_MODE + (int)g->mode, MF_BYCOMMAND);
	CheckMenuRadioItem(aspect, ID_ASPECT, ID_ASPECT + kAspectCount - 1, ID_ASPECT + g->aspect, MF_BYCOMMAND);
	CheckMenuRadioItem(snap, ID_SNAP, ID_SNAP + kSnapCount - 1, ID_SNAP + g->snap, MF_BYCOMMAND);

	const gp::RectF r = buttonRect(BTN_CONFIG);
	POINT pt = { (LONG)r.X, (LONG)r.GetBottom() };
	ClientToScreen(g->hwnd, &pt);
	const int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTBUTTON | TPM_TOPALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, g->hwnd, nullptr);
	DestroyMenu(m);

	if (cmd >= ID_PLATFORM && cmd <= ID_PLATFORM + 1)
		setPlatform((hud::Platform)(cmd - ID_PLATFORM));
	else if (cmd >= ID_MODE && cmd <= ID_MODE + 1)
		setMode((hud::Mode)(cmd - ID_MODE));
	else if (cmd >= ID_ASPECT && cmd < ID_ASPECT + kAspectCount)
		g->aspect = cmd - ID_ASPECT;
	else if (cmd >= ID_SNAP && cmd < ID_SNAP + kSnapCount)
		g->snap = cmd - ID_SNAP;
	else if (cmd == ID_GRID)
		g->showGrid = !g->showGrid;
	else if (cmd == ID_LABELS)
		g->showLabels = !g->showLabels;
	else if (cmd == ID_ANCHORS)
		g->showAnchors = !g->showAnchors;
	else if (cmd == ID_AUTOANCHOR)
		g->autoAnchor = !g->autoAnchor;
	else if (cmd >= ID_BAR && cmd < ID_BAR + hud::kBarCount * 16)
	{
		const hud::BarId id = (hud::BarId)((cmd - ID_BAR) / 16);
		const int item = (cmd - ID_BAR) % 16;
		hud::BarSetting s = g->bars.get(id);
		if (item == BARI_ROTATE)
			s.mode = hud::BarMode::Rotate;
		else if (item == BARI_SCALE)
			s.mode = hud::BarMode::Scale;
		else if (item == BARI_AXIS_X || item == BARI_AXIS_Y)
		{
			const hud::BarAxis axis = item == BARI_AXIS_X ? hud::BarAxis::X : hud::BarAxis::Y;
			if (axis != s.axis)
				s.anchor = 0; // Left / Top: the two axes have different edges
			s.axis = axis;
		}
		else if (item >= BARI_ANCHOR0 && item <= BARI_ANCHOR0 + 2)
			s.anchor = item - BARI_ANCHOR0;
		g->bars.set(id, s);
		setStatus(W(hud::barTitle(id)) + L" bar: " + (s.mode == hud::BarMode::Rotate ? std::wstring(L"Rotate") : L"Scale " + std::wstring(s.axis == hud::BarAxis::X ? L"X" : L"Y") + L", anchor " + W(hud::barAnchorName(s.axis, s.anchor))) + L". Save to write it into HudLayer.cpp.");
	}
	else if (cmd == ID_RESET_ELEM && g->selected >= 0)
	{
		pushUndo();
		g->layout.resetElem(g->selected, g->platform, g->mode);
		syncEdits();
	}
	else if (cmd == ID_RESET_ALL)
	{
		if (MessageBoxW(g->hwnd, L"Reset every element of this platform / mode to the built-in default layout?", L"DebugTool",
						MB_YESNO | MB_ICONQUESTION) == IDYES)
		{
			pushUndo();
			g->layout.resetAll(g->platform, g->mode);
			syncEdits();
		}
	}
	else if (cmd == ID_OPEN_FILE)
		openFileDialog();
	else if (cmd == ID_MAIN_MENU)
	{
		if (gBackToMenu && confirmClose())
			gBackToMenu();
	}
	redraw();
}

// ---------------------------------------------------------------------------------------
// Mouse and keyboard
// ---------------------------------------------------------------------------------------

bool sameContent(const fs::path &a, const fs::path &b)
{
	std::error_code ec;
	if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec)
		return false;
	std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
	if (!fa || !fb)
		return false;
	return std::equal(std::istreambuf_iterator<char>(fa), std::istreambuf_iterator<char>(), std::istreambuf_iterator<char>(fb));
}

// The path (relative to Resources) a picked image file is used under. A file inside the Resources
// folder is used where it is; any other file is copied to Resources/HudSkins/ on save, under a safe,
// unused name.
bool skinRelPathFor(const fs::path &file, std::string &rel, bool &needsCopy)
{
	std::error_code ec;
	const fs::path abs = fs::weakly_canonical(file, ec);
	const fs::path res = fs::weakly_canonical(g->resDir, ec);
	if (!abs.empty() && !res.empty())
	{
		const fs::path r = abs.lexically_relative(res);
		const std::string rs = r.generic_string();
		if (!r.empty() && rs.rfind("..", 0) != 0 && hud::SpriteSkins::validRelPath(rs))
		{
			rel = rs;
			needsCopy = false;
			return true;
		}
	}

	const std::string name = hud::SpriteSkins::sanitizeFileName(file.filename().string());
	const fs::path stem = fs::path(name).stem(), ext = fs::path(name).extension();
	for (int n = 1; n < 1000; ++n)
	{
		const std::string cand = "HudSkins/" + stem.string() + (n == 1 ? std::string() : "_" + std::to_string(n)) + ext.string();
		const auto pend = g->skinSources.find(cand);
		if (pend != g->skinSources.end())
		{
			if (sameContent(pend->second, file))
			{
				rel = cand;
				needsCopy = true;
				return true;
			}
			continue; // another picked file already uses this name
		}
		const fs::path dest = g->resDir / fs::path(cand);
		if (fs::exists(dest, ec) && !sameContent(dest, file))
			continue; // a different file of that name is already in Resources
		rel = cand;
		needsCopy = !fs::exists(dest, ec);
		return true;
	}
	return false;
}

// ---- Atlas frame picker: a small modal window with a filter box, the list of frames and a preview ----
struct FramePicker
{
	std::vector<const hud::Frame *> all, shown;
	HWND edit = nullptr, list = nullptr;
	std::string result;
	bool ok = false, done = false;
};

constexpr int kPickEdit = 101, kPickList = 102;
const RECT kPickPreview = { 340, 12, 628, 424 };

std::wstring lowerW(std::wstring t)
{
	for (wchar_t &c : t)
		c = (wchar_t)towlower(c);
	return t;
}

void pickerFill(FramePicker &ps)
{
	wchar_t buf[200] = L"";
	GetWindowTextW(ps.edit, buf, 200);
	std::vector<std::wstring> terms; // every word must appear in "atlas | frame name"
	{
		std::wstring cur;
		for (wchar_t c : lowerW(buf))
		{
			if (c == L' ')
			{
				if (!cur.empty())
					terms.push_back(cur);
				cur.clear();
			}
			else
				cur += c;
		}
		if (!cur.empty())
			terms.push_back(cur);
	}

	SendMessageW(ps.list, WM_SETREDRAW, FALSE, 0);
	SendMessageW(ps.list, LB_RESETCONTENT, 0, 0);
	ps.shown.clear();
	for (const hud::Frame *f : ps.all)
	{
		const std::wstring text = W(g->atlases.atlasName(f->atlas)) + L"  |  " + W(f->name);
		const std::wstring hay = lowerW(text);
		bool all = true;
		for (const std::wstring &t : terms)
			all = all && hay.find(t) != std::wstring::npos;
		if (!all)
			continue;
		ps.shown.push_back(f);
		SendMessageW(ps.list, LB_ADDSTRING, 0, (LPARAM)text.c_str());
	}
	if (!ps.shown.empty())
		SendMessageW(ps.list, LB_SETCURSEL, 0, 0);
	SendMessageW(ps.list, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(ps.list, nullptr, TRUE);
	InvalidateRect(GetParent(ps.list), &kPickPreview, FALSE);
}

LRESULT CALLBACK pickerProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	FramePicker *ps = (FramePicker *)GetWindowLongPtrW(h, GWLP_USERDATA);
	switch (m)
	{
	case WM_CREATE:
	{
		ps = (FramePicker *)((CREATESTRUCTW *)l)->lpCreateParams;
		SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)ps);
		const HINSTANCE inst = GetModuleHandleW(nullptr);
		const HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
		ps->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 12, 12, 316, 24, h, (HMENU)(INT_PTR)kPickEdit, inst, nullptr);
		ps->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 12, 44, 316, 380, h, (HMENU)(INT_PTR)kPickList, inst, nullptr);
		HWND okB = CreateWindowExW(0, L"BUTTON", L"Use this sprite", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 410, 436, 120, 28, h, (HMENU)(INT_PTR)IDOK, inst, nullptr);
		HWND cancelB = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 538, 436, 90, 28, h, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
		for (HWND c : { ps->edit, ps->list, okB, cancelB })
			SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
		return 0;
	}
	case WM_COMMAND:
	{
		const int id = LOWORD(w), code = HIWORD(w);
		if (id == kPickEdit && code == EN_CHANGE)
			pickerFill(*ps);
		else if (id == kPickList && code == LBN_SELCHANGE)
			InvalidateRect(h, &kPickPreview, FALSE);
		else if (id == IDCANCEL)
			ps->done = true;
		else if (id == IDOK || (id == kPickList && code == LBN_DBLCLK))
		{
			const int sel = (int)SendMessageW(ps->list, LB_GETCURSEL, 0, 0);
			if (sel >= 0 && sel < (int)ps->shown.size())
			{
				ps->result = ps->shown[sel]->name;
				ps->ok = true;
				ps->done = true;
			}
		}
		return 0;
	}
	case WM_PAINT:
	{
		PAINTSTRUCT pst;
		HDC hdc = BeginPaint(h, &pst);
		{
			gp::Graphics gr(hdc);
			gp::SolidBrush bg(C(30, 34, 44));
			gr.FillRectangle(&bg, (float)kPickPreview.left, (float)kPickPreview.top, (float)(kPickPreview.right - kPickPreview.left), (float)(kPickPreview.bottom - kPickPreview.top));
			const int sel = ps ? (int)SendMessageW(ps->list, LB_GETCURSEL, 0, 0) : -1;
			if (ps && sel >= 0 && sel < (int)ps->shown.size())
			{
				const hud::Frame &f = *ps->shown[sel];
				float sc = std::min(272.0f / std::max(1.0f, f.srcW), 350.0f / std::max(1.0f, f.srcH));
				sc = std::min(sc, 4.0f);
				const float x0 = kPickPreview.left + (288.0f - f.srcW * sc) / 2, y0 = kPickPreview.top + 8.0f + (350.0f - f.srcH * sc) / 2;
				drawFrame(gr, f, x0, y0, sc, false, 1.0f);
				wchar_t t[240];
				std::swprintf(t, 240, L"%ls   %.0f x %.0f", W(f.name).c_str(), f.srcW, f.srcH);
				drawText(gr, t, gp::RectF((float)kPickPreview.left + 8, (float)kPickPreview.bottom - 44, 272, 38), g->fontSmall.get(), C(170, 180, 200));
			}
		}
		EndPaint(h, &pst);
		return 0;
	}
	case WM_CLOSE:
		if (ps)
			ps->done = true;
		return 0;
	}
	return DefWindowProcW(h, m, w, l);
}

// Lets the user pick a frame of the plists the game loads (UI.plist first).
bool pickFrame(std::string &name)
{
	if (!g->atlasesOk)
	{
		MessageBoxW(g->hwnd, L"No sprite atlases are loaded. Use Layout menu > Open HudLayer.cpp first.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return false;
	}
	const HINSTANCE inst = GetModuleHandleW(nullptr);
	static bool registered = false;
	if (!registered)
	{
		WNDCLASSEXW wc = {};
		wc.cbSize = sizeof(wc);
		wc.style = CS_HREDRAW | CS_VREDRAW;
		wc.lpfnWndProc = pickerProc;
		wc.hInstance = inst;
		wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
		wc.lpszClassName = L"DebugToolFramePicker";
		RegisterClassExW(&wc);
		registered = true;
	}

	FramePicker ps;
	for (const hud::Frame *f : g->atlases.allFrames())
		if (hud::validFrameName(f->name))
			ps.all.push_back(f);

	const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
	RECT rc = { 0, 0, 640, 476 };
	AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
	RECT pr;
	GetWindowRect(g->hwnd, &pr);
	const int w = rc.right - rc.left, h = rc.bottom - rc.top;
	HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DebugToolFramePicker", L"Pick a sprite from the game's atlases (type to filter)", style,
							   pr.left + ((pr.right - pr.left) - w) / 2, pr.top + ((pr.bottom - pr.top) - h) / 2, w, h, g->hwnd, nullptr, inst, &ps);
	if (!dlg)
		return false;
	pickerFill(ps);
	EnableWindow(g->hwnd, FALSE);
	ShowWindow(dlg, SW_SHOW);
	SetFocus(ps.edit);
	MSG msg;
	while (!ps.done && GetMessageW(&msg, nullptr, 0, 0) > 0)
		if (!IsDialogMessageW(dlg, &msg))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	EnableWindow(g->hwnd, TRUE);
	DestroyWindow(dlg);
	SetForegroundWindow(g->hwnd);
	if (!ps.ok)
		return false;
	name = ps.result;
	return true;
}

// Asks for an image file and registers it: relative path under Resources, plus the pending copy.
bool pickImage(std::string &rel)
{
	if (g->resDir.empty())
	{
		MessageBoxW(g->hwnd, L"The game's Resources folder is not known yet. Use Layout menu > Open HudLayer.cpp first.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return false;
	}

	wchar_t buf[MAX_PATH * 2] = L"";
	const std::wstring startDir = g->resDir.wstring();
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g->hwnd;
	ofn.lpstrFilter = L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All files\0*.*\0\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH * 2;
	ofn.lpstrInitialDir = startDir.c_str();
	ofn.lpstrTitle = L"Select the image";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;

	const fs::path file = buf;
	{
		gp::Bitmap probe(file.c_str());
		if (probe.GetLastStatus() != gp::Ok || probe.GetWidth() == 0 || probe.GetHeight() == 0)
		{
			MessageBoxW(g->hwnd, L"That file is not an image the game can use.", L"DebugTool", MB_OK | MB_ICONERROR);
			return false;
		}
	}

	bool needsCopy = false;
	if (!skinRelPathFor(file, rel, needsCopy))
	{
		MessageBoxW(g->hwnd, L"Could not find a free file name for that image in Resources/HudSkins.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	if (needsCopy)
		g->skinSources[rel] = file;
	g->skinBmp.erase(rel);
	return true;
}

void pickSkinImage()
{
	if (g->selected < 0 || !g->layout.def(g->selected).skinnable)
		return;
	std::string rel;
	if (!pickImage(rel))
		return;
	if (!g->skins.set(g->selected, g->mode, rel))
	{
		MessageBoxW(g->hwnd, L"This sprite has no image in the current game mode.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return;
	}
	setStatus(L"Image set for " + std::wstring(g->mode == hud::Mode::Duel ? L"Duels" : L"the normal modes") + L": " + W(rel) +
			  L". Ctrl+S writes it into HudLayer.cpp (a file from outside Resources is copied in).");
}

// Replace image > Atlas frame: the sprite shows a frame of a plist the game loads, in the current game mode.
void pickSkinFrame()
{
	if (g->selected < 0 || !g->layout.def(g->selected).skinnable)
		return;
	std::string frame;
	if (!pickFrame(frame))
		return;
	if (!g->skins.set(g->selected, g->mode, "@" + frame))
	{
		MessageBoxW(g->hwnd, L"This sprite has no image in the current game mode.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return;
	}
	setStatus(L"Image set for " + std::wstring(g->mode == hud::Mode::Duel ? L"Duels" : L"the normal modes") + L": atlas frame " + W(frame) +
			  L". Ctrl+S writes it into HudLayer.cpp; the game must have loaded that plist.");
}

// Top bar: a new custom sprite, placed in the middle of the screen, shown in both game modes.
void addSprite()
{
	std::string rel;
	if (!pickImage(rel))
		return;
	hud::CustomSprite c;
	c.name = fs::path(rel).stem().string();
	c.image = rel;
	hud::Place pl;
	pl.anchor = hud::Anchor::MiddleCenter;
	pushUndo();
	const int e = g->layout.addCustom(c, pl, 5000);
	select(e);
	setStatus(L"Added " + W(c.name) + L". Drag it, or use the boxes in the side panel. Ctrl+S writes it into HudLayer.cpp.");
}

// Top bar: a new custom sprite from a frame of a plist the game loads.
void addSpriteFrame()
{
	std::string frame;
	if (!pickFrame(frame))
		return;
	hud::CustomSprite c;
	c.name = hud::SpriteSkins::sanitizeFileName(fs::path(frame).stem().string());
	c.image = frame;
	c.atlasFrame = true;
	hud::Place pl;
	pl.anchor = hud::Anchor::MiddleCenter;
	pushUndo();
	const int e = g->layout.addCustom(c, pl, 5000);
	select(e);
	setStatus(L"Added " + W(frame) + L" from the game's atlases. Ctrl+S writes it into HudLayer.cpp; the game must have loaded that plist.");
}

void replaceSpriteFrame()
{
	if (g->selected < 0 || !g->layout.isCustom(g->selected))
		return;
	std::string frame;
	if (!pickFrame(frame))
		return;
	pushUndo();
	hud::CustomSprite c = g->layout.custom(g->selected);
	c.image = frame;
	c.atlasFrame = true;
	g->layout.setCustom(g->selected, c);
	setStatus(L"Sprite changed to the atlas frame " + W(frame) + L".");
}

void replaceSpriteImage()
{
	if (g->selected < 0 || !g->layout.isCustom(g->selected))
		return;
	std::string rel;
	if (!pickImage(rel))
		return;
	pushUndo();
	hud::CustomSprite c = g->layout.custom(g->selected);
	c.image = rel;
	c.atlasFrame = false;
	g->layout.setCustom(g->selected, c);
	setStatus(L"Image changed to " + W(rel) + L".");
}

void deleteSprite()
{
	if (g->selected < 0 || !g->layout.isCustom(g->selected))
		return;
	pushUndo();
	g->layout.removeCustom(g->selected);
	g->hover = -1;
	select(-1);
	setStatus(L"Sprite deleted. Ctrl+S writes the change into HudLayer.cpp (Undo brings it back).");
}

// Toggles of the selected custom sprite: 0 flip X, 1 flip Y, 2 shown in Normal, 3 shown in Duels.
void toggleSprite(int what)
{
	if (g->selected < 0 || !g->layout.isCustom(g->selected))
		return;
	pushUndo();
	hud::CustomSprite c = g->layout.custom(g->selected);
	switch (what)
	{
	case 0: c.flipX = !c.flipX; break;
	case 1: c.flipY = !c.flipY; break;
	case 2: c.inNormal = !c.inNormal; break;
	default: c.inDuel = !c.inDuel; break;
	}
	g->layout.setCustom(g->selected, c);
}

void onButton(int b)
{
	switch (b)
	{
	case BTN_CONFIG: showConfigMenu(); break;
	case BTN_SAVE: saveLayout(); break;
	case BTN_RELOAD: reloadLayout(); break;
	case BTN_UNDO: doUndo(); break;
	case BTN_REDO: doRedo(); break;
	case BTN_RESET:
		if (g->selected >= 0)
		{
			pushUndo();
			g->layout.resetElem(g->selected, g->platform, g->mode);
			syncEdits();
		}
		break;
	case BTN_FOLLOW:
		if (g->selected >= 0 && g->layout.isOverride(g->selected, g->platform, g->mode))
		{
			pushUndo();
			g->layout.clearOverride(g->selected, g->platform);
			syncEdits();
		}
		break;
	case BTN_SKIN_PICK: pickSkinImage(); break;
	case BTN_SKIN_FRAME: pickSkinFrame(); break;
	case BTN_ADD_SPRITE: addSprite(); break;
	case BTN_ADD_FRAME: addSpriteFrame(); break;
	case BTN_SPR_FRAME: replaceSpriteFrame(); break;
	case BTN_SPR_FLIPX: toggleSprite(0); break;
	case BTN_SPR_FLIPY: toggleSprite(1); break;
	case BTN_SPR_NORMAL: toggleSprite(2); break;
	case BTN_SPR_DUEL: toggleSprite(3); break;
	case BTN_SPR_IMAGE: replaceSpriteImage(); break;
	case BTN_SPR_DELETE: deleteSprite(); break;
	case BTN_SKIN_RESET:
		if (g->selected >= 0 && g->skins.has(g->selected, g->mode))
		{
			g->skins.clear(g->selected, g->mode);
			setStatus(L"Back to the game's own image. Ctrl+S writes it into HudLayer.cpp.");
		}
		break;
	}
	redraw();
}

void onLButtonDown(POINT p)
{
	SetFocus(g->hwnd); // also commits a number being typed (EN_KILLFOCUS)

	const int b = buttonAt(p);
	if (b != BTN_NONE)
	{
		onButton(b);
		return;
	}

	const int cell = anchorCellAt(p);
	if (cell >= 0)
	{
		const hud::Place cur = curPlace(g->selected);
		if ((int)cur.anchor != cell)
		{
			pushUndo();
			setPlace(g->selected, withAnchor(cur, (hud::Anchor)cell));
			syncEdits();
			redraw();
		}
		return;
	}

	const gp::RectF lr = listRect();
	if (inRect(lr, p))
	{
		const int row = (int)((p.y - lr.Y + (float)g->listScroll) / kRowH);
		const auto rows = buildRows();
		if (row >= 0 && row < (int)rows.size())
		{
			if (!rows[row].header)
				select(rows[row].elem);
			else
			{
				if (!g->collapsed.erase(rows[row].group))
					g->collapsed.insert(rows[row].group);
				clampListScroll();
				redraw();
			}
		}
		return;
	}

	if (inRect(canvasRect(), p))
	{
		const auto hits = elementsAt(p);
		int pick = hits.empty() ? -1 : hits.front();
		if (!hits.empty() && (GetKeyState(VK_CONTROL) & 0x8000))
		{
			auto it = std::find(hits.begin(), hits.end(), g->selected);
			if (it != hits.end())
				pick = (it + 1 != hits.end()) ? *(it + 1) : hits.front();
		}
		select(pick);
		if (pick >= 0)
		{
			g->dragging = true;
			g->dragMoved = false;
			g->dragStart = p;
			g->dragOrig = curPlace(pick);
			SetCapture(g->hwnd);
		}
	}
}

void onMouseMove(POINT p)
{
	if (g->dragging && g->selected >= 0)
	{
		const float dxPx = (float)(p.x - g->dragStart.x), dyPx = (float)(p.y - g->dragStart.y);
		if (!g->dragMoved)
		{
			if (std::fabs(dxPx) < 3 && std::fabs(dyPx) < 3)
				return;
			pushUndo();
			g->dragMoved = true;
		}
		const float z = zoom();
		float dx = dxPx / z, dy = -dyPx / z;
		if (GetKeyState(VK_SHIFT) & 0x8000)
		{
			if (std::fabs(dxPx) >= std::fabs(dyPx))
				dy = 0;
			else
				dx = 0;
		}
		const bool free = (GetKeyState(VK_MENU) & 0x8000) != 0;
		hud::Place q = g->dragOrig;
		q.x = snapTo(g->dragOrig.x + dx, free);
		q.y = snapTo(g->dragOrig.y + dy, free);
		setPlace(g->selected, q);
		syncEdits();
		redraw();
		return;
	}

	const int b = buttonAt(p);
	int hover = -1;
	if (b == BTN_NONE)
	{
		const auto hits = elementsAt(p);
		if (!hits.empty())
			hover = hits.front();
	}
	if (b != g->hoverButton || hover != g->hover)
	{
		g->hoverButton = b;
		g->hover = hover;
		redraw();
	}
}

void onLButtonUp()
{
	if (!g->dragging)
		return;
	g->dragging = false;
	ReleaseCapture();
	if (!g->dragMoved)
		return;

	if (g->autoAnchor && g->selected >= 0)
	{
		const hud::Place cur = curPlace(g->selected);
		float rx, ry;
		hud::anchorRef(cur.anchor, designW(), designH(), rx, ry);
		const hud::Anchor a = hud::nearestAnchor(rx + cur.x, ry + cur.y, designW(), designH());
		if (a != cur.anchor)
			setPlace(g->selected, withAnchor(cur, a));
	}
	// nothing really changed (dragged back to the start): drop the undo step
	if (!g->undo.empty() && g->undo.back() == g->layout)
		g->undo.pop_back();
	syncEdits();
	redraw();
}

void nudge(float dx, float dy)
{
	if (g->selected < 0)
		return;
	pushUndo();
	hud::Place p = curPlace(g->selected);
	p.x += dx;
	p.y += dy;
	setPlace(g->selected, p);
	syncEdits();
	redraw();
}

bool onKeyDown(WPARAM key)
{
	const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
	const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	const float step = shift ? 10.0f : (ctrl ? 0.5f : 1.0f);

	if (ctrl && key == 'Z')
	{
		doUndo();
		return true;
	}
	if (ctrl && key == 'Y')
	{
		doRedo();
		return true;
	}
	if (ctrl && key == 'S')
	{
		saveLayout();
		return true;
	}
	switch (key)
	{
	case VK_F5: reloadLayout(); return true;
	case VK_ESCAPE: select(-1); return true;
	case VK_DELETE:
		if (g->selected >= 0 && g->layout.isCustom(g->selected))
		{
			deleteSprite();
			return true;
		}
		break;
	case VK_TAB: cycleSelection(shift ? -1 : 1); return true;
	case VK_LEFT: nudge(-step, 0); return true;
	case VK_RIGHT: nudge(step, 0); return true;
	case VK_UP: nudge(0, step); return true;
	case VK_DOWN: nudge(0, -step); return true;
	case 'G':
		if (!ctrl)
		{
			g->showGrid = !g->showGrid;
			redraw();
			return true;
		}
		break;
	}
	return false;
}

bool confirmClose()
{
	if (!isDirty())
		return true;
	const int r = MessageBoxW(g->hwnd, L"The HUD layout has unsaved changes. Save them to HudLayer.cpp before closing?", L"DebugTool",
							  MB_YESNOCANCEL | MB_ICONQUESTION);
	if (r == IDCANCEL)
		return false;
	if (r == IDYES)
		return saveLayout();
	return true;
}

} // namespace

// ---------------------------------------------------------------------------------------
// Public interface
// ---------------------------------------------------------------------------------------

bool init(HWND hwnd, const fs::path &startPath)
{
	g = new Editor();
	g->hwnd = hwnd;

	gp::GdiplusStartupInput in;
	gp::GdiplusStartup(&g->gdiToken, &in, nullptr);

	RECT rc;
	GetClientRect(hwnd, &rc);
	g->cw = rc.right;
	g->ch = rc.bottom;

	// children (the number boxes) must not be painted over by the back buffer
	SetWindowLongPtrW(hwnd, GWL_STYLE, GetWindowLongPtrW(hwnd, GWL_STYLE) | WS_CLIPCHILDREN);

	g->family.reset(new gp::FontFamily(L"Segoe UI"));
	if (!g->family->IsAvailable())
		g->family.reset(gp::FontFamily::GenericSansSerif()->Clone());
	g->fontSmall.reset(new gp::Font(g->family.get(), 12.0f, gp::FontStyleRegular, gp::UnitPixel));
	g->fontNormal.reset(new gp::Font(g->family.get(), 14.0f, gp::FontStyleRegular, gp::UnitPixel));
	g->fontBold.reset(new gp::Font(g->family.get(), 14.0f, gp::FontStyleBold, gp::UnitPixel));
	g->fontTag.reset(new gp::Font(g->family.get(), 12.0f, gp::FontStyleBold, gp::UnitPixel));

	// find HudLayer.cpp: command line first, then up from the exe
	fs::path found;
	bool ok = findHudCpp(startPath, found);
	if (!ok)
	{
		wchar_t exe[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		ok = findHudCpp(fs::path(exe).parent_path(), found);
	}
	if (ok)
	{
		g->hudCpp = found;
		g->resDir = found.parent_path().parent_path() / "Resources";
	}

	createControls();
	loadAtlases();
	loadLayout();
	if (!ok)
		setStatus(L"HudLayer.cpp was not found next to the exe. Open the Layout menu and pick it with 'Open another HudLayer.cpp...'.");

	redraw();
	return true;
}

void setBackToMenuHandler(void (*handler)()) { gBackToMenu = handler; }

void shutdown()
{
	if (!g)
		return;
	// the number boxes are children of the main window, which lives on (the main menu)
	for (HWND h : { g->edX, g->edY, g->edScale, g->edZ, g->edRot, g->edAlpha })
		if (h && IsWindow(h))
			DestroyWindow(h);
	for (HWND h : g->edPrev)
		if (h && IsWindow(h))
			DestroyWindow(h);
	resetCaches();
	g->fontSmall.reset();
	g->fontNormal.reset();
	g->fontBold.reset();
	g->fontTag.reset();
	g->family.reset();
	if (g->memDC)
	{
		SelectObject(g->memDC, g->oldBmp);
		DeleteObject(g->memBmp);
		DeleteDC(g->memDC);
	}
	if (g->editFont)
		DeleteObject(g->editFont);
	const ULONG_PTR token = g->gdiToken;
	delete g;
	g = nullptr;
	gp::GdiplusShutdown(token);
}

bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result)
{
	if (!g || hwnd != g->hwnd)
		return false;
	result = 0;

	switch (msg)
	{
	case WM_ERASEBKGND:
		result = 1;
		return true;

	case WM_PAINT:
		paint();
		return true;

	case WM_SIZE:
		g->cw = LOWORD(lParam);
		g->ch = HIWORD(lParam);
		syncEdits();
		clampListScroll();
		redraw();
		return false;

	case WM_LBUTTONDOWN:
		if (g->props.onBar((short)LOWORD(lParam), (short)HIWORD(lParam)))
		{
			SetFocus(hwnd);
			g->props.dragging = true;
			g->props.dragTo((short)HIWORD(lParam));
			SetCapture(hwnd);
			syncEdits();
			redraw();
			return true;
		}
		onLButtonDown({ (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) });
		return true;

	case WM_MOUSEMOVE:
		if (g->props.dragging)
		{
			g->props.dragTo((short)HIWORD(lParam));
			syncEdits();
			redraw();
			return true;
		}
		onMouseMove({ (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) });
		return true;

	case WM_LBUTTONUP:
	case WM_CAPTURECHANGED:
		if (g->props.dragging)
		{
			g->props.dragging = false;
			if (msg == WM_LBUTTONUP)
				ReleaseCapture();
			return true;
		}
		onLButtonUp();
		return msg == WM_LBUTTONUP;

	case WM_MOUSEWHEEL:
	{
		POINT p = { (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) };
		ScreenToClient(hwnd, &p);
		if (inRect(listRect(), p))
		{
			g->listScroll -= (int)((short)HIWORD(wParam) / 120.0f * kRowH * 3.0f);
			clampListScroll();
			redraw();
		}
		else if (g->props.contains(p.x, p.y))
		{
			SetFocus(hwnd);
			g->props.wheel(wParam);
			syncEdits();
			redraw();
		}
		return true;
	}

	case WM_SETCURSOR:
		if (LOWORD(lParam) == HTCLIENT && (g->dragging || g->hover >= 0))
		{
			SetCursor(LoadCursor(nullptr, IDC_SIZEALL));
			result = TRUE;
			return true;
		}
		return false;

	case WM_KEYDOWN:
		return onKeyDown(wParam);

	case WM_COMMAND:
		if (HIWORD(wParam) == EN_KILLFOCUS)
		{
			const int pi = previewEditIndex((HWND)lParam);
			if (pi >= 0)
				commitPreview(pi);
			else
				commitEdits();
			return true;
		}
		return false;

	case WM_CLOSE:
		if (!confirmClose())
			return true; // stay open
		return false;

	case WM_DESTROY:
		shutdown();
		return false;
	}
	return false;
}

} // namespace editor
