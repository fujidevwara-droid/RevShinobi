// Game over screen editor: preview of the result screen of GameOver.cpp; click and drag to move parts, scale,
// z order and replacement images (file or plist frame), all per game mode. See GameOverEdits.h.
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
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Assets.h"
#include "GameOverEdits.h"
#include "GameOverEditor.h"
#include "PanelScroll.h"
#include "Pickers.h"
#include "SelectEdits.h" // isFrameImage()
#include "SelectModel.h" // detectEol()
#include "SpriteSkins.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")

namespace gp = Gdiplus;
namespace fs = std::filesystem;

namespace gameovereditor
{
namespace
{

constexpr float kTopBar = 48.0f;
constexpr float kStatusH = 28.0f;
constexpr float kPanelW = 330.0f;
constexpr float kDesignH = 320.0f; // CONFIG_SCREEN_HEIGHT (FIXED_HEIGHT): the width follows the aspect ratio
constexpr int kNone = -1;          // selection: a part (0 ..) or nothing
constexpr int kBoxes = 12;         // 0-3: X, Y, scale, z of the selected part / sprite; 4-8: the distances of a team list's rows; 9: the gap between rows; 10, 11: x of the row backgrounds

struct Aspect
{
	const wchar_t *name;
	float ratio;
};
const Aspect kAspects[] = {
	{ L"4:3", 4.0f / 3.0f },   { L"16:10", 16.0f / 10.0f },  { L"16:9", 16.0f / 9.0f },
	{ L"2:1", 2.0f },          { L"19.5:9", 19.5f / 9.0f },  { L"20:9", 20.0f / 9.0f },
	{ L"21:9", 21.0f / 9.0f },
};
constexpr int kAspectCount = (int)(sizeof(kAspects) / sizeof(kAspects[0]));

// The rank images of listResult(), best first (the preview only; the game picks one by the score).
const char *const kRanks[] = { "result_SSSR", "result_SSR", "result_SR", "result_SSS", "result_SS", "result_S",
							   "result_A",    "result_B",   "result_C",  "result_Defeat" };
constexpr int kRankCount = (int)(sizeof(kRanks) / sizeof(kRanks[0])) - 1; // the victory ranks (the last entry is the defeat image)

// The game modes in the order of the buttons (the Mode numbers are fixed by the generated table).
const gov::Mode kUiModes[gov::kModeCount] = { gov::Mode::Normal, gov::Mode::OneVsOne, gov::Mode::Duel, gov::Mode::Arcade };

enum Btn
{
	BTN_MODE = 0, // dropdown: Normal, 1 vs 1, Duels, Arcade (kUiModes)
	BTN_OUTCOME,  // dropdown: Victory, Defeat (every mode has a layout for each)
	BTN_ASPECT,
	BTN_RANK, // which rank image the preview shows (not saved)
	BTN_ADD_IMAGE, // top bar: add a sprite from an image file / from a game atlas
	BTN_ADD_FRAME,
	BTN_SAVE,
	BTN_MENU,
	BTN_UNDO,
	BTN_REDO,
	BTN_PREV,
	BTN_NEXT,
	BTN_IMG_FILE,
	BTN_IMG_FRAME,
	BTN_IMG_RESET, // part: back to the original image / position / scale / z order / row layout of this mode
	BTN_HIDE,      // part: take it off the screen in this mode / outcome
	BTN_ROWGAP,    // team list: the art's row spacing / a gap between two rows
	BTN_ROWS_COPY, // team list: the same row layout for the other list
	BTN_ANCHOR,    // sprite of its own only from here on
	BTN_FLIPX,
	BTN_FLIPY,
	BTN_SHOW0,     // game modes the sprite is shown in (kUiModes)
	BTN_SHOW1,
	BTN_SHOW2,
	BTN_SHOW3,
	BTN_SHOW_WIN,  // outcomes the sprite is shown for
	BTN_SHOW_LOSE,
	BTN_DELETE,
	BTN_PLACE_ALL, // sprite: this mode's and outcome's placement for all of them
	BTN_COPY_OUTCOME, // nothing selected: this mode's layout of the shown outcome becomes the other outcome's too
	BTN_COPY_MODE,    // nothing selected, Duels / Arcade: the shown outcome's layout of this mode becomes the other one's too
	BTN_COUNT
};

struct State
{
	HWND hwnd = nullptr;
	ULONG_PTR token = 0;
	int cw = 0, ch = 0;

	fs::path cppPath, resDir;
	gov::EditSet edits;
	std::string savedEdits;
	std::vector<gov::EditSet> undo, redo; // every change the editor makes (Ctrl+Z / Ctrl+Y), deleted sprites included
	gov::EditSet dragBefore;              // the edits when the current drag started
	bool fileHasEdits = false;
	std::map<std::string, fs::path> pending; // images picked from outside Resources: relative path -> file (copied on save)
	std::vector<std::string> characters;
	hud::Atlases atlases;
	bool atlasesOk = false;

	gov::Mode mode = gov::Mode::Normal;
	gov::Outcome outcome = gov::Outcome::Victory;
	int aspect = 2;
	int rank = 5;
	int selected = kNone;
	int hover = -1;
	bool syncing = false;
	std::wstring status;
	int menuOpen = -1;  // the open dropdown: 0 mode, 1 outcome, -1 none
	int menuHover = -1; // its entry under the mouse

	// dragging in the preview
	bool dragging = false;
	int dragStartX = 0, dragStartY = 0;
	float dragA = 0, dragB = 0;

	HWND ed[kBoxes] = {};
	PanelScroll scroll;
	int scrollKey = -1000; // what the panel shows; a change scrolls back to the top
	WNDPROC oldEditProc = nullptr;

	std::unique_ptr<gp::FontFamily> family;
	std::unique_ptr<gp::Font> fNormal, fSmall, fBold;
	std::map<int, std::unique_ptr<gp::Bitmap>> atlasBmp;
	std::map<std::string, std::unique_ptr<gp::Bitmap>> frameBmp;
	std::map<std::string, std::unique_ptr<gp::Bitmap>> fileBmp;
};
State *g = nullptr;
void (*gBackToMenu)() = nullptr;

gp::Color C(int r, int gr, int b, int a = 255) { return gp::Color((BYTE)a, (BYTE)r, (BYTE)gr, (BYTE)b); }

std::wstring W(const std::string &s)
{
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
	std::wstring w((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
	return w;
}

std::wstring numText(float v)
{
	wchar_t buf[48];
	std::swprintf(buf, 48, L"%g", (double)v);
	return buf;
}

void redraw() { InvalidateRect(g->hwnd, nullptr, FALSE); }
void setStatus(const std::wstring &s)
{
	g->status = s;
	redraw();
}

int partCount() { return (int)gov::parts().size(); }
bool isPart(int s) { return s >= 0 && s < partCount(); }
bool isCustom(int s) { return s >= partCount() && s < partCount() + g->edits.customCount(); }
int customIndex(int s) { return s - partCount(); }
bool partSel() { return isPart(g->selected); }
bool customSel() { return isCustom(g->selected); }
std::string customName() { return customSel() ? g->edits.custom(customIndex(g->selected)).name : std::string(); }
bool buttonSpriteSel() { return gov::isButtonSprite(customName()); }
bool allySpriteSel() { return gov::isAllySprite(customName()); }
bool requiredSel() { return gov::isRequiredSprite(customName()); }
bool listSel() { return partSel() && gov::partIsList(g->selected); }
bool allyListSel() { return listSel() && std::string(gov::parts()[g->selected].id) == "ally_list"; }

// A part that exists in the current game mode.
bool partShown(int p) { return !gov::parts()[p].arcadeOnly || g->mode == gov::Mode::Arcade; }

bool isDirty() { return g->edits.generate("\n") != g->savedEdits; }

// Records the edits as they were when it was made if they differ when it ends: one undo step per change.
struct UndoScope
{
	gov::EditSet before;
	UndoScope() : before(g->edits) {}
	~UndoScope()
	{
		if (!(before == g->edits))
		{
			g->undo.push_back(before);
			if (g->undo.size() > 300)
				g->undo.erase(g->undo.begin());
			g->redo.clear();
		}
	}
};

// ---------------------------------------------------------------------------------------
// Bitmaps
// ---------------------------------------------------------------------------------------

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

gp::Bitmap *frameBitmap(const hud::Frame &f)
{
	auto it = g->frameBmp.find(f.name);
	if (it != g->frameBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> out;
	if (gp::Bitmap *atlas = atlasBitmap(f.atlas))
	{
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

// An image file of the Resources folder (menu_bar2.png, ...) or one just picked, as a bitmap of its own.
gp::Bitmap *fileBitmap(const std::string &rel)
{
	auto it = g->fileBmp.find(rel);
	if (it != g->fileBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> out;
	const auto pend = g->pending.find(rel);
	const fs::path path = pend != g->pending.end() ? pend->second : g->resDir / fs::path(rel);
	gp::Bitmap src(path.c_str());
	if (src.GetLastStatus() == gp::Ok && src.GetWidth() > 0 && src.GetHeight() > 0)
	{
		const INT w = (INT)src.GetWidth(), h = (INT)src.GetHeight();
		out.reset(new gp::Bitmap(w, h, PixelFormat32bppPARGB));
		gp::Graphics cg(out.get());
		cg.SetCompositingMode(gp::CompositingModeSourceCopy);
		cg.DrawImage(&src, gp::Rect(0, 0, w, h), 0, 0, w, h, gp::UnitPixel);
	}
	gp::Bitmap *raw = out.get();
	g->fileBmp[rel] = std::move(out);
	return raw;
}

void drawBmp(gp::Graphics &gr, gp::Bitmap *bmp, float dx, float dy, float dw, float dh, bool flipX, bool flipY, float alpha = 1.0f)
{
	gp::PointF pts[3] = { gp::PointF(dx, dy), gp::PointF(dx + dw, dy), gp::PointF(dx, dy + dh) };
	if (flipX)
	{
		pts[0].X = dx + dw;
		pts[1].X = dx;
		pts[2].X = dx + dw;
	}
	if (flipY)
	{
		pts[0].Y = dy + dh;
		pts[1].Y = dy + dh;
		pts[2].Y = dy;
	}
	gp::ImageAttributes ia;
	ia.SetWrapMode(gp::WrapModeTileFlipXY);
	if (alpha < 1.0f)
	{
		gp::ColorMatrix fade = { { { 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 0, alpha, 0 }, { 0, 0, 0, 0, 1 } } };
		ia.SetColorMatrix(&fade);
	}
	gr.DrawImage(bmp, pts, 3, 0, 0, (gp::REAL)bmp->GetWidth(), (gp::REAL)bmp->GetHeight(), gp::UnitPixel, &ia);
}

// ---------------------------------------------------------------------------------------
// The scene: what GameOver::init() / listResult() put on the screen, in design units (Cocos: origin bottom left)
// ---------------------------------------------------------------------------------------

struct Item
{
	int z = 0;
	std::string image;          // "#frame.png" (atlas frame) or an image file of Resources
	float ax = 0.5f, ay = 0.5f; // anchor
	float x = 0, y = 0;         // position
	float scale = 1;
	bool fullX = false; // FULL_SCREEN_SPRITE: stretched to the screen width, the height stays the image's
	bool flipX = false, flipY = false;
	bool hidden = false; // the editor's Hide switch: drawn faded, the game does not draw it
	int sel = kNone;    // what a click on it selects (kNone: nothing)
	float fallbackW = 36, fallbackH = 36;

	// a bitmap font label (drawn with a system font here)
	bool isText = false;
	std::string text;
	float textPx = 10;
	unsigned color = 0xFFFFFFFF;
};

float designW() { return kDesignH * kAspects[g->aspect].ratio; }

float anchorFracX(hud::Anchor a)
{
	const int i = (int)a % 3;
	return i == 0 ? 0.0f : (i == 1 ? 0.5f : 1.0f);
}
float anchorFracY(hud::Anchor a)
{
	const int i = (int)a / 3;
	return i == 0 ? 1.0f : (i == 1 ? 0.5f : 0.0f);
}

const hud::Frame *frameOf(const Item &it)
{
	if (!sel::isFrameImage(it.image) || !g->atlasesOk)
		return nullptr;
	return g->atlases.find(it.image.substr(1));
}

void sizeOf(const Item &it, float &w, float &h)
{
	w = it.fallbackW;
	h = it.fallbackH;
	if (it.isText)
	{
		w = (float)it.text.size() * it.textPx * 0.62f;
		h = it.textPx * 1.2f;
	}
	else if (sel::isFrameImage(it.image))
	{
		if (const hud::Frame *f = frameOf(it))
		{
			w = f->srcW;
			h = f->srcH;
		}
	}
	else if (!it.image.empty())
	{
		if (gp::Bitmap *b = fileBitmap(it.image))
		{
			w = (float)b->GetWidth();
			h = (float)b->GetHeight();
		}
	}
	w *= it.scale;
	h *= it.scale;
}

// Size of an image at scale 1 (what the game reads from getContentSize()).
void imageSize(const std::string &image, float &w, float &h)
{
	Item it;
	it.image = image;
	sizeOf(it, w, h);
}

// The first of "a.png|b.png" the atlases know, as an image string; the first alternative when none is.
std::string firstFrame(const char *alternatives)
{
	if (g->atlasesOk)
		if (const hud::Frame *f = g->atlases.findAny(alternatives))
			return "#" + f->name;
	std::string s = alternatives;
	return "#" + s.substr(0, s.find('|'));
}

std::vector<Item> buildScene()
{
	const gov::Mode mode = g->mode;
	const gov::Outcome outcome = g->outcome;
	const bool win = outcome == gov::Outcome::Victory;
	const float W_ = designW(), H_ = kDesignH;
	std::vector<Item> v;

	auto edit = [&](const char *id) -> const gov::PartEdit &
	{ return g->edits.part(gov::partIndex(id), mode, outcome); };
	auto zOf = [&](const char *id) { return g->edits.effectiveZ(gov::partIndex(id), mode, outcome); };
	auto imageOf = [&](const char *id, const char *original)
	{
		const gov::PartEdit &e = edit(id);
		return e.image.empty() ? std::string(original) : e.image;
	};
	// An item placed like placePart() does: the code's position plus the editor's move, the editor's scale.
	auto sprite = [&](const char *id, const std::string &image, float ax, float ay, float x, float y) -> Item
	{
		const gov::PartEdit &e = edit(id);
		Item it;
		it.sel = gov::partIndex(id);
		it.z = zOf(id);
		it.image = image;
		it.ax = ax;
		it.ay = ay;
		it.x = x + e.dx;
		it.y = y + e.dy;
		it.scale = e.scale;
		it.hidden = e.hidden;
		return it;
	};
	auto label = [&](const char *id, const char *text, float px, unsigned color, float ax, float ay, float x, float y) -> Item
	{
		Item it = sprite(id, std::string(), ax, ay, x, y);
		it.isText = true;
		it.text = text;
		it.textPx = px;
		it.color = color;
		return it;
	};

	float w = 0, h = 0;

	// the bars: FULL_SCREEN_SPRITE only sets the X scale, the top one sits at height - its own height
	imageSize(imageOf("menu_bar_t", "menu_bar3.png"), w, h);
	Item barB = sprite("menu_bar_b", imageOf("menu_bar_b", "menu_bar2.png"), 0, 0, 0, 0);
	barB.fullX = true;
	v.push_back(barB);
	Item barT = sprite("menu_bar_t", imageOf("menu_bar_t", "menu_bar3.png"), 0, 0, 0, H_ - h);
	barT.fullX = true;
	v.push_back(barT);

	imageSize(imageOf("result_title", "#result_title.png"), w, h);
	v.push_back(sprite("result_title", imageOf("result_title", "#result_title.png"), 0, 0, 2, H_ - h - 2));

	// the result window: everything else is measured from it
	float rw = 270, rh = 206;
	imageSize("#gameover_bg.png", rw, rh);
	Item rb = sprite("result_bg", "#gameover_bg.png", 0.5f, 0.5f, W_ / 2, H_ / 2 - 6);
	rb.scale = 1; // the window grows from 0.5 to 1 and can not be scaled in the editor
	v.push_back(rb);
	const float rx = rb.x, ry = rb.y;
	const float rLeft = rx - rw / 2, rRight = rx + rw / 2, rBottom = ry - rh / 2;

	const std::string hero = g->characters.empty() ? std::string("Naruto") : g->characters[0];
	{
		const std::string image = "#" + hero + "_half.png";
		float hw = 0, hh = 0;
		imageSize(image, hw, hh);
		v.push_back(sprite("hero_half", image, 0, 0, rRight - hw, rBottom + 9));
	}

	imageSize(imageOf("list_bg", "#list_bg.png"), w, h);
	v.push_back(sprite("list_bg", imageOf("list_bg", "#list_bg.png"), 0, 0, rLeft + 2, rBottom + 26));

	// time box and its text
	{
		const std::string image = imageOf("time_bg", "#time_bg.png");
		float tw = 0, th = 0;
		imageSize(image, tw, th);
		Item box = sprite("time_bg", image, 0, 0, rRight - 11 - tw, rBottom + 46);
		v.push_back(box);
		v.push_back(label("game_clock", "00:12:34", 13, 0xFFFFFFFF, 0.5f, 0, box.x + tw / 2, box.y + 3));
	}

	// coin box, its bonus icon and the two texts: the editor always shows them (the game hides them in 4 vs 4)
	{
		const std::string image = imageOf("coin_bg", "#coin_bg.png");
		float cw = 0, chh = 0;
		imageSize(image, cw, chh);
		Item box = sprite("coin_bg", image, 0, 0, rRight - cw - 11, rBottom + 12);
		v.push_back(box);
		v.push_back(sprite("coin_ad", imageOf("coin_ad", "#adExtra.png"), 0.5f, 0, box.x + 70, box.y + 22));
		v.push_back(label("coin_extra", win ? "+500" : "+0", 13, 0xFFFFD23C, 0.5f, 0, box.x + 68, box.y + 3));
		v.push_back(label("coin_reward", "3250", 15, 0xFFFFD23C, 0.5f, 0, box.x + 28, box.y + 3));
	}

	// the rank image of the preview's sample result
	{
		const std::string image = "#" + std::string(win ? kRanks[g->rank] : "result_Defeat") + ".png";
		float kw = 0, kh = 0;
		imageSize(image, kw, kh);
		v.push_back(sprite("rank", image, 0, 0, rRight - kw - 12, rBottom + 88));
	}

	v.push_back(label("version", "v1.0", 9, 0xFFFFFFFF, 0.5f, 0.5f, rx + 94, rBottom + 6));

	// the two lists: three sample heroes each (the game scrolls a team with more), rows measured from the window.
	// Distances inside a row and the gap between rows are the editor's per list and mode.
	const float listX = rLeft + 2;
	for (int side = 0; side < 2; ++side)
	{
		const char *id = side == 0 ? "ally_list" : "enemy_list";
		const float first = side == 0 ? 152.0f : 76.0f;
		const gov::PartEdit &le = edit(id);
		const gov::Rows &rows = le.rows;
		float pitch = 25.0f; // the art's row spacing
		if (rows.hasGap)
		{
			const std::string probe = "#" + (g->characters.empty() ? std::string("Naruto") : g->characters[(size_t)(side * 5) % g->characters.size()]) + "_small.png";
			float pw = 0, ph = 24;
			imageSize(probe, pw, ph);
			pitch = ph + (float)rows.gap;
		}
		const int shown = mode == gov::Mode::OneVsOne ? 1 : 3; // 1 vs 1: you and the enemy, one row each
		for (int k = 0; k < shown; ++k)
		{
			const std::string name = g->characters.empty() ? std::string("Naruto") : g->characters[(size_t)(side * 5 + k) % g->characters.size()];
			auto listItem = [&](float x, float y) -> Item
			{
				Item it;
				it.sel = gov::partIndex(id);
				it.z = zOf(id);
				it.x = x + le.dx;
				it.y = y + le.dy;
				it.hidden = le.hidden;
				return it;
			};
			Item av = listItem(listX, rBottom + first - k * pitch);
			av.image = "#" + name + "_small.png";
			av.ax = 0;
			av.ay = 0;
			float aw = 0, ah = 0;
			imageSize(av.image, aw, ah);

			// the row's background: result_bg1.png for you, result_bg2.png for an ally, result_bg3.png for an enemy.
			// Drawn first (same z, so below the row), only when the plist has it: the game skips a missing one too.
			Item rowBg = listItem(listX + (float)(side == 0 && k > 0 ? rows.bgAlly : rows.bg), 0);
			rowBg.image = side == 0 ? (k == 0 ? "#result_bg1.png" : "#result_bg2.png") : "#result_bg3.png";
			rowBg.ax = 0;
			rowBg.ay = 0;
			if (frameOf(rowBg))
			{
				float bw = 0, bh = 0;
				imageSize(rowBg.image, bw, bh);
				rowBg.y = rBottom + first - k * pitch + le.dy + (ah - bh) / 2;
				v.push_back(rowBg);
			}
			v.push_back(av);
			const float midY = rBottom + first - k * pitch + ah / 2;
			auto number = [&](const char *text, float dx) -> Item
			{
				Item it = listItem(listX + dx, midY);
				it.isText = true;
				it.text = text;
				it.textPx = 8;
				return it;
			};
			v.push_back(number("5", (float)rows.kill));
			v.push_back(number("2", (float)(rows.kill + rows.death)));
			const float flogDx = (float)(rows.kill + rows.death + rows.flog);
			v.push_back(number("12", flogDx));
			for (int j = 0; j < 3; ++j) // a hero can carry up to 3 gears
			{
				Item gear = listItem(listX + flogDx + rows.gear + j * (float)rows.gearStep, midY - 1);
				gear.image = "#gear_0" + std::to_string(j + 1) + ".png"; // the three sample gears
				gear.scale = 0.5f;
				v.push_back(gear);
			}
		}
	}

	// sprites added in the editor, measured from the screen like the other editors do
	for (int i = 0; i < g->edits.customCount(); ++i)
	{
		const gov::CustomSprite &c = g->edits.custom(i);
		if (!c.inMode[(int)mode] || !c.onOutcome[(int)g->outcome])
			continue;
		const gov::Placement &pl = c.at(mode, g->outcome); // every mode and outcome has its own
		Item it;
		it.sel = partCount() + i;
		it.z = pl.z;
		it.image = c.image;
		it.scale = pl.scale;
		it.flipX = pl.flipX;
		it.flipY = pl.flipY;
		// what the game builds itself ignores the table's image (buttons) and flips
		if (gov::isButtonSprite(c.name))
		{
			it.image = "#" + c.name + ".png";
			it.flipX = it.flipY = false;
			// faded in the preview: the game never builds Select on an Arcade victory
			it.hidden = c.name == "select_btn" && mode == gov::Mode::Arcade && g->outcome == gov::Outcome::Victory;
		}
		else if (gov::isAllySprite(c.name))
		{
			it.flipY = false;
		}
		it.x = W_ * anchorFracX(pl.anchor) + pl.x;
		it.y = H_ * anchorFracY(pl.anchor) + pl.y;
		v.push_back(it);
	}

	std::stable_sort(v.begin(), v.end(), [](const Item &a, const Item &b) { return a.z < b.z; });
	return v;
}

struct View
{
	float ox, oy, scale;
};

View viewOf()
{
	const float availW = (float)g->cw - kPanelW - 24.0f, availH = (float)g->ch - kTopBar - kStatusH - 24.0f;
	const float W_ = designW();
	View v;
	v.scale = std::max(0.1f, std::min(availW / W_, availH / kDesignH));
	v.ox = 12.0f + (availW - W_ * v.scale) / 2;
	v.oy = kTopBar + 12.0f + (availH - kDesignH * v.scale) / 2;
	return v;
}

// Screen rectangle of an item (the untrimmed box).
gp::RectF itemRect(const View &vw, const Item &it)
{
	float w, h;
	sizeOf(it, w, h);
	if (it.fullX)
		w = designW() * it.scale;
	const float left = it.x - it.ax * w;
	const float topY = it.y - it.ay * h + h; // Cocos y is up
	return gp::RectF(vw.ox + left * vw.scale, vw.oy + (kDesignH - topY) * vw.scale, w * vw.scale, h * vw.scale);
}

void drawText(gp::Graphics &gr, const std::wstring &s, const gp::RectF &r, gp::Font *font, const gp::Color &col, gp::StringAlignment al = gp::StringAlignmentNear)
{
	gp::StringFormat fmt;
	fmt.SetAlignment(al);
	fmt.SetLineAlignment(gp::StringAlignmentCenter);
	gp::SolidBrush br(col);
	gr.DrawString(s.c_str(), -1, font, r, &fmt, &br);
}

void drawScene(gp::Graphics &gr)
{
	const View vw = viewOf();
	const float W_ = designW();
	gp::SolidBrush screen(C(18, 21, 30)); // the dimmed battle snapshot behind the result screen
	gr.FillRectangle(&screen, vw.ox, vw.oy, W_ * vw.scale, kDesignH * vw.scale);

	const std::vector<Item> scene = buildScene();
	const gp::GraphicsState state = gr.Save();
	gr.SetClip(gp::RectF(vw.ox, vw.oy, W_ * vw.scale, kDesignH * vw.scale));
	for (const Item &it : scene)
	{
		const gp::RectF r = itemRect(vw, it);
		if (it.isText)
		{
			gp::Font font(g->family.get(), std::max(4.0f, it.textPx * it.scale * vw.scale), gp::FontStyleBold, gp::UnitPixel);
			gp::Color col(it.color);
			if (it.hidden)
				col = gp::Color(70, col.GetR(), col.GetG(), col.GetB());
			drawText(gr, W(it.text), r, &font, col, gp::StringAlignmentCenter);
			continue;
		}
		if (const hud::Frame *f = frameOf(it))
		{
			// the frame knows its trimmed rectangle inside the untrimmed box (r)
			if (gp::Bitmap *bmp = frameBitmap(*f))
			{
				const float px = it.scale * vw.scale;
				const float pxX = it.fullX ? designW() * it.scale * vw.scale / f->srcW : px;
				const float offX = it.flipX ? -f->offX : f->offX;
				const float offY = it.flipY ? -f->offY : f->offY;
				const float tx = f->srcW / 2 + offX - f->w / 2;
				const float ty = f->srcH / 2 - offY - f->h / 2;
				drawBmp(gr, bmp, r.X + tx * pxX, r.Y + ty * px, f->w * pxX, f->h * px, it.flipX, it.flipY, it.hidden ? 0.25f : 1.0f);
			}
		}
		else if (!sel::isFrameImage(it.image) && !it.image.empty() && fileBitmap(it.image))
			drawBmp(gr, fileBitmap(it.image), r.X, r.Y, r.Width, r.Height, it.flipX, it.flipY, it.hidden ? 0.25f : 1.0f);
		else
		{
			gp::Pen miss(C(150, 70, 70, 160), 1.0f); // image not found
			gr.DrawRectangle(&miss, r);
		}
		if (it.hidden)
		{
			gp::Pen ghost(C(200, 120, 120, 150), 1.0f); // a hidden part: faded, dashed outline
			ghost.SetDashStyle(gp::DashStyleDash);
			gr.DrawRectangle(&ghost, r);
		}
	}

	// outline of the selected part
	if (g->selected != kNone)
	{
		gp::RectF box;
		bool any = false;
		for (const Item &it : scene)
			if (it.sel == g->selected)
			{
				const gp::RectF r = itemRect(vw, it);
				if (!any)
					box = r;
				else
					gp::RectF::Union(box, box, r);
				any = true;
			}
		if (any)
		{
			gp::Pen sp(C(255, 210, 70), 2.0f);
			gr.DrawRectangle(&sp, box);
		}
	}
	gr.Restore(state);
	gp::Pen frame(C(70, 80, 108), 1.0f);
	gr.DrawRectangle(&frame, vw.ox, vw.oy, W_ * vw.scale, kDesignH * vw.scale);
}

// The topmost part under a point of the window, or kNone.
int hitScene(int mx, int my)
{
	const View vw = viewOf();
	const std::vector<Item> scene = buildScene();
	for (size_t i = scene.size(); i-- > 0;)
	{
		const Item &it = scene[i];
		if (it.sel == kNone)
			continue;
		if (itemRect(vw, it).Contains((float)mx, (float)my))
			return it.sel;
	}
	return kNone;
}

// ---------------------------------------------------------------------------------------
// Buttons and panel
// ---------------------------------------------------------------------------------------

gp::RectF panelRect() { return gp::RectF((float)g->cw - kPanelW - 8, kTopBar + 8, kPanelW, (float)g->ch - kTopBar - kStatusH - 16); }
// The panel below its pinned header scrolls; content() is the panel moved up by the scroll offset.
float contentHeight() { return customSel() ? 520.0f : (listSel() ? 626.0f : (partSel() ? 376.0f : 330.0f)); }
gp::RectF content()
{
	gp::RectF p = panelRect();
	g->scroll.layout(gp::RectF(p.X, p.Y + 82.0f, p.Width, p.Height - 82.0f), contentHeight() - 82.0f);
	p.Y -= g->scroll.offset;
	return p;
}
gp::RectF elemBox(int i) { const gp::RectF p = content(); return gp::RectF(p.X + p.Width - 124, p.Y + 96.0f + i * 34.0f, 108, 24); }
// The team lists' row layout: five distances (i 0..4) and the gap between rows (i 5), below the part's hint.
// slots 0-4: the distances; 5: the row background x (you / the enemies); 6: the allies' row background x; 7: the gap
// between rows (its switch is a button on the left); 8: the button that copies it all to the other list
gp::RectF rowBox(int i) { const gp::RectF p = content(); return gp::RectF(p.X + p.Width - 124, p.Y + 366.0f + i * 28.0f, 108, 24); }
// where the edit box k (4..11) sits: its field is k - 4 in rowField()
int rowSlotOfField(int f) { return f < 5 ? f : (f == 5 ? 7 : (f == 6 ? 5 : 6)); }

gp::RectF buttonRect(int b)
{
	const gp::RectF p = (b == BTN_PREV || b == BTN_NEXT) ? panelRect() : content();
	switch (b)
	{
	case BTN_MODE: return gp::RectF(12, 8, 150, 32);
	case BTN_OUTCOME: return gp::RectF(166, 8, 124, 32);
	case BTN_ASPECT: return gp::RectF(294, 8, 80, 32);
	case BTN_RANK: return gp::RectF(378, 8, 116, 32);
	case BTN_ADD_IMAGE: return gp::RectF(498, 8, 112, 32);
	case BTN_ADD_FRAME: return gp::RectF(614, 8, 128, 32);
	case BTN_SAVE: return gp::RectF(746, 8, 66, 32);
	case BTN_MENU: return gp::RectF(816, 8, 86, 32);
	case BTN_UNDO: return gp::RectF(908, 8, 50, 32);
	case BTN_REDO: return gp::RectF(962, 8, 50, 32);
	case BTN_PREV: return gp::RectF(p.X + 14, p.Y + 12, 90, 26);
	case BTN_NEXT: return gp::RectF(p.X + 108, p.Y + 12, 90, 26);
	case BTN_IMG_FILE: return gp::RectF(p.X + 14, p.Y + (customSel() ? 262.0f : 288.0f), 96, 28);
	case BTN_IMG_FRAME: return gp::RectF(p.X + 112, p.Y + (customSel() ? 262.0f : 288.0f), 100, 28);
	case BTN_IMG_RESET: return gp::RectF(p.X + 214, p.Y + (customSel() ? 262.0f : 288.0f), 102, 28);
	case BTN_HIDE: return gp::RectF(p.X + 14, p.Y + 228, 302, 26);
	case BTN_ROWGAP: return gp::RectF(p.X + 14, rowBox(7).Y - 2, 196, 28);
	case BTN_ROWS_COPY: return gp::RectF(p.X + 14, rowBox(8).Y, 302, 26);
	case BTN_ANCHOR: return gp::RectF(p.X + 14, p.Y + 300, 302, 26);
	case BTN_FLIPX: return gp::RectF(p.X + 14, p.Y + 332, 96, 26);
	case BTN_FLIPY: return gp::RectF(p.X + 114, p.Y + 332, 96, 26);
	case BTN_SHOW0:
	case BTN_SHOW1:
	case BTN_SHOW2:
	case BTN_SHOW3: return gp::RectF(p.X + 14.0f + (b - BTN_SHOW0) * 77.0f, p.Y + 366, 73, 26);
	case BTN_SHOW_WIN: return gp::RectF(p.X + 14, p.Y + 398, 96, 26);
	case BTN_SHOW_LOSE: return gp::RectF(p.X + 114, p.Y + 398, 96, 26);
	case BTN_COPY_OUTCOME: return gp::RectF(p.X + 14, p.Y + 250, 302, 28);
	case BTN_COPY_MODE: return gp::RectF(p.X + 14, p.Y + 284, 302, 28);
	case BTN_PLACE_ALL: return gp::RectF(p.X + 158, p.Y + 434, 158, 28);
	default: return gp::RectF(p.X + 14, p.Y + 434, 140, 28); // BTN_DELETE
	}
}

const wchar_t *outcomeName(gov::Outcome o) { return o == gov::Outcome::Victory ? L"Victory" : L"Defeat"; }

const wchar_t *modeName(gov::Mode m)
{
	return m == gov::Mode::Normal ? L"Normal" : (m == gov::Mode::OneVsOne ? L"1 vs 1" : (m == gov::Mode::Duel ? L"Duels" : L"Arcade"));
}

// Which buttons exist right now.
bool buttonActive(int b)
{
	if (b == BTN_RANK)
		return g->outcome == gov::Outcome::Victory; // a defeat has its one image
	if (b < BTN_PREV)
		return true; // top bar
	if (b == BTN_PREV || b == BTN_NEXT)
		return true;
	if (b == BTN_IMG_FILE || b == BTN_IMG_FRAME)
		return customSel() || (partSel() && gov::parts()[g->selected].skinnable);
	if (b == BTN_IMG_RESET || b == BTN_HIDE)
		return partSel();
	if (b == BTN_ROWGAP || b == BTN_ROWS_COPY)
		return listSel();
	if (b == BTN_COPY_OUTCOME)
		return g->selected == kNone;
	if (b == BTN_COPY_MODE)
		return g->selected == kNone && (g->mode == gov::Mode::Duel || g->mode == gov::Mode::Arcade);
	if (b == BTN_FLIPX || b == BTN_FLIPY)
		return customSel() && !buttonSpriteSel() && !allySpriteSel();
	if ((b >= BTN_SHOW0 && b <= BTN_SHOW_LOSE) || b == BTN_DELETE)
		return customSel() && !requiredSel();
	return customSel(); // anchor, flips, modes, delete, same everywhere
}

void drawButton(gp::Graphics &gr, int b, const std::wstring &text, bool enabled, bool on)
{
	const gp::RectF r = buttonRect(b);
	const bool hot = enabled && g->hover == b;
	gp::SolidBrush fill(on ? C(60, 90, 150) : (hot ? C(58, 66, 92) : C(40, 46, 64)));
	gp::Pen border(on ? C(120, 160, 255) : C(70, 80, 108), 1.0f);
	gr.FillRectangle(&fill, r);
	gr.DrawRectangle(&border, r);
	drawText(gr, text, r, g->fNormal.get(), enabled ? C(225, 230, 242) : C(110, 118, 138), gp::StringAlignmentCenter);
}

std::wstring selectionName()
{
	if (partSel())
		return W(gov::parts()[g->selected].title);
	if (customSel())
		return L"Sprite: " + W(g->edits.custom(customIndex(g->selected)).name);
	return L"Nothing selected";
}

// What else moves with a part, as the game builds the screen.
const wchar_t *followHint(const char *id)
{
	const std::string s = id;
	if (s == "result_bg")
		return L"Everything on the window moves with it. It can not be scaled (it grows from 0.5 to 1 when the screen opens).";
	if (s == "time_bg")
		return L"The time text follows this box.";
	if (s == "coin_bg")
		return L"The bonus icon and both coin texts follow this box.";
	if (s == "ally_list" || s == "enemy_list")
		return L"Moves the rows with it. A team with more than 3 heroes scrolls inside this box.";
	if (s == "list_bg")
		return L"Only the panel art: the two lists are parts of their own.";
	if (s == "rank")
		return L"The game shows the image that fits the score; use the Rank button in the top bar to preview the others.";
	if (s == "hero_half")
		return L"The portrait of the hero you played (the preview shows a sample).";
	if (s == "coin_bg" || s == "coin_ad" || s == "coin_extra" || s == "coin_reward")
		return L"Not shown by the game in 4 vs 4.";
	return L"";
}

void drawTopBar(gp::Graphics &gr)
{
	gp::SolidBrush bar(C(30, 34, 46));
	gr.FillRectangle(&bar, 0.0f, 0.0f, (float)g->cw, kTopBar);
	drawButton(gr, BTN_MODE, std::wstring(L"Mode: ") + modeName(g->mode) + L"  \u25BE", true, g->menuOpen == 0);
	drawButton(gr, BTN_OUTCOME, std::wstring(outcomeName(g->outcome)) + L"  \u25BE", true, g->menuOpen == 1);
	drawButton(gr, BTN_ASPECT, kAspects[g->aspect].name, true, false);
	drawButton(gr, BTN_RANK, g->outcome == gov::Outcome::Victory ? L"Rank: " + W(std::string(kRanks[g->rank]).substr(7)) : std::wstring(L"Rank: Defeat"), g->atlasesOk && g->outcome == gov::Outcome::Victory, false);
	drawButton(gr, BTN_ADD_IMAGE, L"Add image...", true, false);
	drawButton(gr, BTN_ADD_FRAME, L"Add from atlas...", g->atlasesOk, false);
	drawButton(gr, BTN_SAVE, isDirty() ? L"Save *" : L"Save", true, false);
	drawButton(gr, BTN_UNDO, L"Undo", !g->undo.empty(), false);
	drawButton(gr, BTN_REDO, L"Redo", !g->redo.empty(), false);
	drawButton(gr, BTN_MENU, L"Main menu", true, false);
}

void drawPanelContent(gp::Graphics &gr, const gp::RectF &p)
{
	if (!partSel() && !customSel())
	{
		drawText(gr, L"Click a part of the screen in the preview (or use Previous / Next).", gp::RectF(p.X + 14, p.Y + 84, p.Width - 28, 40), g->fSmall.get(), C(150, 160, 180));
		drawText(gr, L"Drag it to move it. Arrow keys move the selection by 1 (Shift: 10). Every change is kept per game mode.", gp::RectF(p.X + 14, p.Y + 124, p.Width - 28, 56), g->fSmall.get(), C(150, 160, 180));
		drawText(gr, L"Add image / Add from atlas (top bar) put a sprite of your own on the screen.", gp::RectF(p.X + 14, p.Y + 184, p.Width - 28, 56), g->fSmall.get(), C(150, 160, 180));
		const bool win = g->outcome == gov::Outcome::Victory;
		drawButton(gr, BTN_COPY_OUTCOME, win ? L"Copy this victory layout to Defeat" : L"Copy this defeat layout to Victory", true, false);
		if (g->mode == gov::Mode::Duel)
			drawButton(gr, BTN_COPY_MODE, win ? L"Copy this Duels victory layout to Arcade" : L"Copy this Duels defeat layout to Arcade", true, false);
		else if (g->mode == gov::Mode::Arcade)
			drawButton(gr, BTN_COPY_MODE, win ? L"Copy this Arcade victory layout to Duels" : L"Copy this Arcade defeat layout to Duels", true, false);
		return;
	}

	const bool custom = customSel();
	const gov::PartDef *pd = partSel() ? &gov::parts()[g->selected] : nullptr;
	drawText(gr, custom ? L"X" : L"Offset X", gp::RectF(p.X + 16, elemBox(0).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));
	drawText(gr, custom ? L"Y" : L"Offset Y", gp::RectF(p.X + 16, elemBox(1).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));
	drawText(gr, L"Scale", gp::RectF(p.X + 16, elemBox(2).Y, 110, 24), g->fNormal.get(), (custom || pd->scalable) ? C(200, 206, 220) : C(110, 118, 138));
	drawText(gr, L"Z order", gp::RectF(p.X + 16, elemBox(3).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));

	if (custom)
	{
		const gov::CustomSprite &c = g->edits.custom(customIndex(g->selected));
		drawText(gr, (gov::isFrameImage(c.image) ? L"Atlas frame: " : L"Image file: ") + W(c.image), gp::RectF(p.X + 14, p.Y + 234, p.Width - 28, 22), g->fSmall.get(), C(130, 140, 160));
		const gov::Placement &pl = c.at(g->mode, g->outcome);
		drawButton(gr, BTN_ANCHOR, std::wstring(L"Measured from: ") + W(hud::anchorName(pl.anchor)), true, false);
		drawButton(gr, BTN_FLIPX, pl.flipX ? L"Flip X *" : L"Flip X", buttonActive(BTN_FLIPX), pl.flipX);
		drawButton(gr, BTN_FLIPY, pl.flipY ? L"Flip Y *" : L"Flip Y", buttonActive(BTN_FLIPY), pl.flipY);
		for (int u = 0; u < gov::kModeCount; ++u)
			drawButton(gr, BTN_SHOW0 + u, modeName(kUiModes[u]), !requiredSel(), c.inMode[(int)kUiModes[u]]);
		drawButton(gr, BTN_SHOW_WIN, L"Victory", !requiredSel(), c.onOutcome[0]);
		drawButton(gr, BTN_SHOW_LOSE, L"Defeat", !requiredSel(), c.onOutcome[1]);
		drawButton(gr, BTN_DELETE, L"Delete sprite", !requiredSel(), false);
		drawButton(gr, BTN_PLACE_ALL, L"Same in every mode", true, false);
		drawText(gr, L"Position, scale, order and flips are kept per mode and outcome. Measured from a corner / edge / the centre of the screen, Y up.", gp::RectF(p.X + 14, p.Y + 470, p.Width - 28, 40), g->fSmall.get(), C(130, 140, 160));
	}
	else
	{
		const gov::PartEdit &e = g->edits.part(g->selected, g->mode, g->outcome);
		std::wstring t = L"Original z order: " + std::to_wstring(pd->z);
		if (pd->skinnable)
			t += e.image.empty() ? L"    Image: original" : L"    Image: " + W(e.image);
		drawText(gr, t, gp::RectF(p.X + 14, p.Y + 260, p.Width - 28, 22), g->fSmall.get(), C(130, 140, 160));
		drawButton(gr, BTN_HIDE, !pd->hideable ? L"Always shown (the way out of this screen)" : (e.hidden ? L"Hidden: not shown in the game" : L"Hide this part"), pd->hideable, e.hidden);
		drawButton(gr, BTN_IMG_RESET, L"Original", !e.isDefault(), false);
		drawText(gr, followHint(pd->id), gp::RectF(p.X + 14, p.Y + 322, p.Width - 28, 44), g->fSmall.get(), C(150, 160, 180));

		if (listSel())
		{
			static const wchar_t *const kRowLabels[] = { L"Picture > kills", L"Kills > deaths", L"Deaths > flogs", L"Flogs > first gear", L"Gear > next gear" };
			for (int i = 0; i < 5; ++i)
				drawText(gr, kRowLabels[i], gp::RectF(p.X + 16, rowBox(i).Y, 150, 24), g->fNormal.get(), C(200, 206, 220));
			const bool ally = allyListSel();
			drawText(gr, ally ? L"Your row bg X" : L"Row bg X", gp::RectF(p.X + 16, rowBox(5).Y, 150, 24), g->fNormal.get(), C(200, 206, 220));
			if (ally)
				drawText(gr, L"Allies' row bg X", gp::RectF(p.X + 16, rowBox(6).Y, 150, 24), g->fNormal.get(), C(200, 206, 220));
			drawButton(gr, BTN_ROWGAP, e.rows.hasGap ? L"Gap between rows: on" : L"Gap between rows: off (art)", true, e.rows.hasGap);
			drawButton(gr, BTN_ROWS_COPY, L"Use these distances for the other list", true, false);
		}
	}
	if (buttonActive(BTN_IMG_FILE))
	{
		drawButton(gr, BTN_IMG_FILE, L"Image file...", true, false);
		drawButton(gr, BTN_IMG_FRAME, L"Atlas frame...", g->atlasesOk, false);
	}
}

void drawPanelBody(gp::Graphics &gr)
{
	const gp::RectF p = content();
	gr.SetClip(g->scroll.view);
	drawPanelContent(gr, p);
	gr.ResetClip();
	g->scroll.draw(gr);
}

void drawPanel(gp::Graphics &gr)
{
	const gp::RectF p = panelRect();
	gp::SolidBrush bg(C(30, 34, 46));
	gp::Pen border(C(60, 68, 92), 1.0f);
	gr.FillRectangle(&bg, p);
	gr.DrawRectangle(&border, p);

	drawButton(gr, BTN_PREV, L"< Previous", true, false);
	drawButton(gr, BTN_NEXT, L"Next >", true, false);
	drawText(gr, selectionName(), gp::RectF(p.X + 14, p.Y + 50, p.Width - 28, 28), g->fBold.get(), C(235, 238, 246));

	drawPanelBody(gr);

}

// The open dropdown list of the top bar: entry i of menu 0 (modes) or 1 (outcomes), under its button.
int menuEntryCount(int menu) { return menu == 0 ? gov::kModeCount : 2; }
gp::RectF menuEntryRect(int menu, int i)
{
	const gp::RectF h = buttonRect(menu == 0 ? BTN_MODE : BTN_OUTCOME);
	return gp::RectF(h.X, h.Y + h.Height + 2.0f + i * 30.0f, h.Width, 30);
}
std::wstring menuEntryText(int menu, int i) { return menu == 0 ? std::wstring(modeName(kUiModes[i])) : std::wstring(outcomeName((gov::Outcome)i)); }
bool menuEntrySelected(int menu, int i) { return menu == 0 ? g->mode == kUiModes[i] : (int)g->outcome == i; }

// -1 when the point is on no entry of the open list
int menuEntryAt(int x, int y)
{
	if (g->menuOpen < 0)
		return -1;
	for (int i = 0; i < menuEntryCount(g->menuOpen); ++i)
		if (menuEntryRect(g->menuOpen, i).Contains((float)x, (float)y))
			return i;
	return -1;
}

void drawMenu(gp::Graphics &gr)
{
	if (g->menuOpen < 0)
		return;
	for (int i = 0; i < menuEntryCount(g->menuOpen); ++i)
	{
		const gp::RectF r = menuEntryRect(g->menuOpen, i);
		gp::SolidBrush fill(menuEntrySelected(g->menuOpen, i) ? C(60, 90, 150) : (g->menuHover == i ? C(58, 66, 92) : C(36, 41, 58)));
		gp::Pen border(C(90, 100, 130), 1.0f);
		gr.FillRectangle(&fill, r);
		gr.DrawRectangle(&border, r);
		drawText(gr, menuEntryText(g->menuOpen, i), gp::RectF(r.X + 10, r.Y, r.Width - 12, r.Height), g->fNormal.get(), C(225, 230, 242));
	}
}

void paint()
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(g->hwnd, &ps);
	{
		gp::Bitmap back(g->cw, g->ch, PixelFormat32bppPARGB);
		gp::Graphics gr(&back);
		gr.SetSmoothingMode(gp::SmoothingModeAntiAlias);
		gr.SetInterpolationMode(gp::InterpolationModeHighQualityBilinear);
		gr.SetTextRenderingHint(gp::TextRenderingHintClearTypeGridFit);
		gp::SolidBrush bg(C(22, 25, 34));
		gr.FillRectangle(&bg, 0, 0, g->cw, g->ch);
		drawScene(gr);
		drawPanel(gr);
		drawTopBar(gr);
		drawMenu(gr); // on top of everything
		gp::SolidBrush sb(C(30, 34, 46));
		gr.FillRectangle(&sb, 0.0f, (float)g->ch - kStatusH, (float)g->cw, kStatusH);
		drawText(gr, g->status, gp::RectF(12, (float)g->ch - kStatusH, (float)g->cw - 24, kStatusH), g->fSmall.get(), C(170, 180, 200));

		gp::Graphics screen(hdc);
		screen.DrawImage(&back, 0, 0, g->cw, g->ch);
	}
	EndPaint(g->hwnd, &ps);
}

// ---------------------------------------------------------------------------------------
// Edit boxes
// ---------------------------------------------------------------------------------------

int boxIndexOf(HWND h)
{
	for (int i = 0; i < kBoxes; ++i)
		if (g->ed[i] == h)
			return i;
	return -1;
}

// 0-3: position, scale, z of a part or a sprite; 4-8: the distances of a team list's rows; 9: the gap between rows
bool boxVisible(int i)
{
	if (i >= 4)
		return i == 11 ? allyListSel() : listSel();
	return customSel() || (partSel() && (i != 2 || gov::parts()[g->selected].scalable));
}
bool boxEnabled(int i)
{
	if (i == 9)
		return listSel() && g->edits.part(g->selected, g->mode, g->outcome).rows.hasGap;
	if (i == 3 && allySpriteSel())
		return false;
	return boxVisible(i);
}

int rowField(const gov::Rows &r, int k) // k: 0..7 = kill, death, flog, gear, gearStep, gap, bg, bgAlly
{
	return k == 0 ? r.kill : (k == 1 ? r.death : (k == 2 ? r.flog : (k == 3 ? r.gear : (k == 4 ? r.gearStep : (k == 5 ? r.gap : (k == 6 ? r.bg : r.bgAlly))))));
}

void positionControls();

void syncEdits()
{
	const int key = g->selected * 4;
	if (key != g->scrollKey)
	{
		g->scrollKey = key;
		g->scroll.offset = 0.0f;
	}
	positionControls();
	g->syncing = true;
	for (int k = 0; k < kBoxes; ++k)
	{
		HWND h = g->ed[k];
		if (!h)
			continue;
		std::wstring text;
		if (k >= 4)
		{
			if (listSel())
				text = std::to_wstring(rowField(g->edits.part(g->selected, g->mode, g->outcome).rows, k - 4));
		}
		else if (customSel())
		{
			const gov::Placement &pl = g->edits.custom(customIndex(g->selected)).at(g->mode, g->outcome);
			text = numText(k == 0 ? pl.x : (k == 1 ? pl.y : (k == 2 ? pl.scale : (float)pl.z)));
		}
		else if (partSel())
		{
			const gov::PartEdit &e = g->edits.part(g->selected, g->mode, g->outcome);
			text = numText(k == 0 ? e.dx : (k == 1 ? e.dy : (k == 2 ? e.scale : (float)g->edits.effectiveZ(g->selected, g->mode, g->outcome))));
		}
		SetWindowTextW(h, text.c_str());
		ShowWindow(h, boxVisible(k) && g->scroll.shows(k < 4 ? elemBox(k) : rowBox(rowSlotOfField(k - 4))) ? SW_SHOW : SW_HIDE);
		EnableWindow(h, boxEnabled(k) ? TRUE : FALSE);
	}
	g->syncing = false;
}

void positionControls()
{
	for (int k = 0; k < kBoxes; ++k)
		if (g->ed[k])
		{
			const gp::RectF r = k < 4 ? elemBox(k) : rowBox(rowSlotOfField(k - 4));
			MoveWindow(g->ed[k], (int)r.X, (int)r.Y, (int)r.Width, (int)r.Height, TRUE);
		}
}

float boxValue(int i, float fallback)
{
	wchar_t buf[64] = L"";
	GetWindowTextW(g->ed[i], buf, 64);
	wchar_t *end = nullptr;
	const float v = std::wcstof(buf, &end);
	return end == buf ? fallback : v;
}

void commitEdits()
{
	if (g->syncing)
		return;
	UndoScope undoStep;
	if (customSel())
	{
		const int ci = customIndex(g->selected);
		gov::CustomSprite c = g->edits.custom(ci);
		gov::Placement &pl = c.at(g->mode, g->outcome); // only this mode's and outcome's placement changes
		pl.x = boxValue(0, pl.x);
		pl.y = boxValue(1, pl.y);
		pl.scale = boxValue(2, pl.scale);
		if (!allySpriteSel()) // the game finds the two portraits by their z
			pl.z = (int)std::lround(boxValue(3, (float)pl.z));
		g->edits.setCustom(ci, c);
	}
	else if (partSel())
	{
		const gov::PartEdit &e = g->edits.part(g->selected, g->mode, g->outcome);
		g->edits.setOffset(g->selected, g->mode, g->outcome, boxValue(0, e.dx), boxValue(1, e.dy));
		g->edits.setScale(g->selected, g->mode, g->outcome, boxValue(2, e.scale));
		g->edits.setZ(g->selected, g->mode, g->outcome, (int)std::lround(boxValue(3, (float)g->edits.effectiveZ(g->selected, g->mode, g->outcome))));
		if (listSel())
		{
			gov::Rows r = e.rows;
			r.kill = (int)std::lround(boxValue(4, (float)r.kill));
			r.death = (int)std::lround(boxValue(5, (float)r.death));
			r.flog = (int)std::lround(boxValue(6, (float)r.flog));
			r.gear = (int)std::lround(boxValue(7, (float)r.gear));
			r.gearStep = (int)std::lround(boxValue(8, (float)r.gearStep));
			if (r.hasGap)
				r.gap = (int)std::lround(boxValue(9, (float)r.gap));
			r.bg = (int)std::lround(boxValue(10, (float)r.bg));
			if (allyListSel())
				r.bgAlly = (int)std::lround(boxValue(11, (float)r.bgAlly));
			g->edits.setRows(g->selected, g->mode, g->outcome, r);
		}
	}
	syncEdits();
	redraw();
}

LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	const int idx = boxIndexOf(h);
	switch (m)
	{
	case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
	case WM_CHAR:
		if (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB)
			return 0;
		break;
	case WM_KEYDOWN:
		if (w == VK_RETURN)
		{
			commitEdits();
			SendMessageW(h, EM_SETSEL, 0, -1);
			return 0;
		}
		if (w == VK_ESCAPE)
		{
			syncEdits();
			return 0;
		}
		if (w == VK_TAB && idx >= 0)
		{
			commitEdits();
			int n = idx;
			for (int tries = 0; tries < kBoxes; ++tries)
			{
				n = (n + ((GetKeyState(VK_SHIFT) & 0x8000) ? kBoxes - 1 : 1)) % kBoxes;
				if (IsWindowVisible(g->ed[n]) && IsWindowEnabled(g->ed[n]))
					break;
			}
			SetFocus(g->ed[n]);
			SendMessageW(g->ed[n], EM_SETSEL, 0, -1);
			return 0;
		}
		if ((w == VK_UP || w == VK_DOWN) && idx >= 0)
		{
			wchar_t buf[64] = L"";
			GetWindowTextW(h, buf, 64);
			const float base = idx == 2 ? 0.05f : 1.0f;
			const float step = base * ((GetKeyState(VK_SHIFT) & 0x8000) ? 10.0f : 1.0f);
			const float v = std::wcstof(buf, nullptr) + (w == VK_UP ? step : -step);
			SetWindowTextW(h, numText(v).c_str());
			commitEdits();
			SendMessageW(h, EM_SETSEL, 0, -1);
			return 0;
		}
		break;
	case WM_KILLFOCUS:
	{
		const LRESULT r = CallWindowProcW(g->oldEditProc, h, m, w, l);
		commitEdits();
		return r;
	}
	}
	return CallWindowProcW(g->oldEditProc, h, m, w, l);
}

void createControls()
{
	const HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
	for (int i = 0; i < kBoxes; ++i)
	{
		g->ed[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT, 0, 0, 10, 10,
								   g->hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
		SendMessageW(g->ed[i], WM_SETFONT, (WPARAM)font, TRUE);
		const LONG_PTR old = SetWindowLongPtrW(g->ed[i], GWLP_WNDPROC, (LONG_PTR)editProc);
		if (!g->oldEditProc)
			g->oldEditProc = (WNDPROC)old;
	}
	positionControls();
	syncEdits();
}

// ---------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------

bool findGameOverCpp(const fs::path &start, fs::path &out)
{
	std::error_code ec;
	if (start.empty())
		return false;
	if (fs::is_regular_file(start, ec) && start.filename() == "GameOver.cpp")
	{
		out = start;
		return true;
	}
	fs::path dir = fs::is_directory(start, ec) ? start : start.parent_path();
	dir = fs::absolute(dir, ec);
	for (int i = 0; i < 10 && !dir.empty(); ++i)
	{
		for (const char *rel : { "projects/NarutoSenki/Classes/GameOver.cpp", "NarutoSenki/Classes/GameOver.cpp", "Classes/GameOver.cpp" })
		{
			const fs::path c = dir / rel;
			if (fs::is_regular_file(c, ec))
			{
				out = c;
				return true;
			}
		}
		const fs::path parent = dir.parent_path();
		if (parent == dir)
			break;
		dir = parent;
	}
	return false;
}

bool askForCpp(fs::path &out)
{
	wchar_t buf[MAX_PATH * 2] = L"";
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g->hwnd;
	ofn.lpstrFilter = L"GameOver.cpp\0GameOver.cpp\0C++ files\0*.cpp\0\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH * 2;
	ofn.lpstrTitle = L"Open GameOver.cpp";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;
	out = buf;
	return true;
}

void loadAll()
{
	g->edits = gov::EditSet();
	g->undo.clear();
	g->redo.clear();
	g->fileHasEdits = false;
	g->characters.clear();
	g->atlasesOk = false;
	g->pending.clear();
	g->fileBmp.clear();
	g->selected = kNone;

	std::wstring problem;
	bool ok = false;
	const std::string text = hud::readTextFile(g->cppPath, &ok);
	if (!ok)
		problem = L"Cannot read " + g->cppPath.wstring();
	else
	{
		std::vector<std::string> warnings;
		g->fileHasEdits = g->edits.parse(text, warnings);
		if (!g->fileHasEdits)
			problem = L"GameOver.cpp is missing the GAMEOVERLAYOUT block: it can not be saved until it is added.";
		else if (!warnings.empty())
			problem = W(warnings.front());
	}

	// Classes -> NarutoSenki
	g->resDir = g->cppPath.parent_path().parent_path() / "Resources";
	std::string err;
	g->atlasesOk = fs::is_directory(g->resDir) && g->atlases.load(g->resDir, err);
	if (g->atlasesOk)
		g->characters = g->atlases.characters();
	else if (problem.empty())
		problem = L"The sprite atlases of the Resources folder could not be loaded: the preview shows boxes.";

	g->savedEdits = g->edits.generate("\n");
	syncEdits();
	setStatus(problem.empty() ? L"Loaded " + g->cppPath.wstring() : problem);
}

bool save()
{
	bool ok = false;
	std::string text = hud::readTextFile(g->cppPath, &ok);
	if (!ok)
	{
		MessageBoxW(g->hwnd, L"Cannot read GameOver.cpp.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	if (!gov::EditSet::hasBlock(text))
	{
		MessageBoxW(g->hwnd, L"GameOver.cpp has no GAMEOVERLAYOUT:BEGIN / GAMEOVERLAYOUT:END block, so the screen can not be written.\n\nNothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	gov::EditSet::replaceBlock(text, g->edits.generate(sel::detectEol(text)));

	// images picked from outside the Resources folder are copied in first, so the game never refers to a missing file
	std::error_code ec;
	const std::vector<std::string> files = g->edits.usedFiles();
	for (const std::string &rel : files)
	{
		const auto it = g->pending.find(rel);
		if (it == g->pending.end())
			continue;
		const fs::path dest = g->resDir / fs::path(rel);
		fs::create_directories(dest.parent_path(), ec);
		fs::copy_file(it->second, dest, fs::copy_options::overwrite_existing, ec);
		if (ec)
		{
			MessageBoxW(g->hwnd, (L"Cannot copy the image to " + dest.wstring() + L"\n\nNothing was written.").c_str(), L"DebugTool", MB_OK | MB_ICONERROR);
			return false;
		}
	}

	fs::path bak = g->cppPath;
	bak += ".bak";
	fs::copy_file(g->cppPath, bak, fs::copy_options::overwrite_existing, ec);
	std::ofstream out(g->cppPath, std::ios::binary | std::ios::trunc);
	out.write(text.data(), (std::streamsize)text.size());
	out.close();
	if (!out)
	{
		MessageBoxW(g->hwnd, L"Cannot write GameOver.cpp.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	for (const std::string &rel : files)
		g->pending.erase(rel); // copied: from now on read from Resources
	g->fileBmp.clear();
	g->savedEdits = g->edits.generate("\n");
	g->fileHasEdits = true;
	setStatus(L"Saved GameOver.cpp (a copy of the old file is GameOver.cpp.bak). Rebuild the game to see it.");
	return true;
}

// false: the user cancelled
bool confirmClose()
{
	if (!isDirty())
		return true;
	const int r = MessageBoxW(g->hwnd, L"Save the changes to GameOver.cpp first?", L"DebugTool", MB_YESNOCANCEL | MB_ICONQUESTION);
	if (r == IDCANCEL)
		return false;
	if (r == IDYES)
		return save();
	return true;
}

// ---------------------------------------------------------------------------------------
// Selection and images
// ---------------------------------------------------------------------------------------

void select(int s)
{
	commitEdits();
	g->selected = s;
	syncEdits();
	if (s != kNone)
		setStatus(selectionName());
	else
		redraw();
}

void selectStep(int delta)
{
	std::vector<int> order = { kNone };
	for (int i = 0; i < partCount(); ++i)
		if (partShown(i))
			order.push_back(i);
	for (int i = 0; i < g->edits.customCount(); ++i)
		if (g->edits.custom(i).inMode[(int)g->mode] && g->edits.custom(i).onOutcome[(int)g->outcome])
			order.push_back(partCount() + i);
	int cur = 0;
	for (size_t i = 0; i < order.size(); ++i)
		if (order[i] == g->selected)
			cur = (int)i;
	const int n = (int)order.size();
	select(order[(cur + delta + n) % n]);
}

// An image for the selected part: a file (frame == false) or a frame of a game atlas. Returns the image string
// ("#frame.png" or the file's path under Resources), empty when cancelled.
std::string chooseImage(bool frame)
{
	if (frame)
	{
		std::string name;
		if (!g->atlasesOk)
		{
			MessageBoxW(g->hwnd, L"No sprite atlases are loaded.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
			return std::string();
		}
		return pickers::pickFrame(g->hwnd, g->atlases, name) ? "#" + name : std::string();
	}
	if (g->resDir.empty())
		return std::string();
	fs::path file;
	if (!pickers::pickImageFile(g->hwnd, g->resDir, file))
		return std::string();
	std::string rel;
	bool needsCopy = false;
	if (!pickers::relPathFor(file, g->resDir, g->pending, rel, needsCopy))
	{
		MessageBoxW(g->hwnd, L"Could not find a free file name for that image in Resources/HudSkins.", L"DebugTool", MB_OK | MB_ICONERROR);
		return std::string();
	}
	if (needsCopy)
		g->pending[rel] = file;
	g->fileBmp.erase(rel);
	return rel;
}

void replaceImage(bool frame)
{
	if (!partSel() && !customSel())
		return;
	const std::string image = chooseImage(frame);
	if (image.empty())
		return;
	if (customSel())
	{
		const int ci = customIndex(g->selected);
		gov::CustomSprite c = g->edits.custom(ci);
		c.image = image;
		g->edits.setCustom(ci, c);
	}
	else if (!g->edits.setImage(g->selected, g->mode, g->outcome, image))
	{
		MessageBoxW(g->hwnd, L"This part's image can not be replaced.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return;
	}
	setStatus(std::wstring(L"Image set to ") + W(image) + L". Ctrl+S writes it into GameOver.cpp" + (sel::isFrameImage(image) ? L"; the game must have loaded that plist." : L"."));
}

bool selectionPos(float &a, float &b)
{
	if (customSel())
	{
		const gov::Placement &pl = g->edits.custom(customIndex(g->selected)).at(g->mode, g->outcome);
		a = pl.x;
		b = pl.y;
		return true;
	}
	if (!partSel())
		return false;
	const gov::PartEdit &e = g->edits.part(g->selected, g->mode, g->outcome);
	a = e.dx;
	b = e.dy;
	return true;
}

void setSelectionPos(float a, float b)
{
	if (customSel())
	{
		const int ci = customIndex(g->selected);
		gov::CustomSprite c = g->edits.custom(ci);
		c.at(g->mode, g->outcome).x = a;
		c.at(g->mode, g->outcome).y = b;
		g->edits.setCustom(ci, c);
	}
	else if (partSel())
		g->edits.setOffset(g->selected, g->mode, g->outcome, a, b);
}

// A new sprite of its own from an image file (frame == false) or a frame of a game atlas, in the middle of the screen.
void addSprite(bool frame)
{
	const std::string image = chooseImage(frame);
	if (image.empty())
		return;
	gov::CustomSprite c;
	const std::string base = gov::isFrameImage(image) ? image.substr(1) : image;
	c.name = hud::SpriteSkins::sanitizeFileName(fs::path(base).stem().string());
	c.image = image;
	const int i = g->edits.addCustom(c);
	select(partCount() + i);
	setStatus(L"Added " + W(c.name) + L". Drag it, or use the boxes. Ctrl+S writes it into GameOver.cpp.");
}

void deleteSprite()
{
	if (!customSel() || requiredSel()) // also reached by the Delete key
		return;
	g->edits.removeCustom(customIndex(g->selected));
	select(kNone);
	setStatus(L"Sprite deleted. Ctrl+S writes the change into GameOver.cpp.");
}

void editCustom(void (*change)(gov::CustomSprite &, int), int arg)
{
	if (!customSel())
		return;
	const int ci = customIndex(g->selected);
	gov::CustomSprite c = g->edits.custom(ci);
	change(c, arg);
	g->edits.setCustom(ci, c);
}

// ---------------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------------

int buttonAt(int x, int y)
{
	for (int b = 0; b < BTN_COUNT; ++b)
		if (buttonActive(b) && buttonRect(b).Contains((float)x, (float)y) && (b < BTN_IMG_FILE || g->scroll.contains(x, y)))
			return b;
	return -1;
}

// A dropdown entry was picked: the game mode or the outcome whose layout is shown and edited.
void setMenuChoice(int menu, int entry)
{
	commitEdits();
	if (menu == 0)
		g->mode = kUiModes[entry];
	else
		g->outcome = (gov::Outcome)entry;
	// what is selected may not exist in this mode / outcome (the Arcade button, a sprite of another mode)
	if ((partSel() && !partShown(g->selected)) ||
		(customSel() && (!g->edits.custom(customIndex(g->selected)).inMode[(int)g->mode] || !g->edits.custom(customIndex(g->selected)).onOutcome[(int)g->outcome])))
		g->selected = kNone;
	syncEdits();
	redraw();
}

// The selection can point at a sprite that the restored edits do not have.
void keepSelectionValid()
{
	if (g->selected >= partCount() + g->edits.customCount())
		g->selected = kNone;
	if (customSel() && (!g->edits.custom(customIndex(g->selected)).inMode[(int)g->mode] || !g->edits.custom(customIndex(g->selected)).onOutcome[(int)g->outcome]))
		g->selected = kNone;
}

void doUndo()
{
	commitEdits();
	if (g->undo.empty())
		return;
	g->redo.push_back(g->edits);
	g->edits = g->undo.back();
	g->undo.pop_back();
	keepSelectionValid();
	syncEdits();
	setStatus(L"Undone.");
}

void doRedo()
{
	commitEdits();
	if (g->redo.empty())
		return;
	g->undo.push_back(g->edits);
	g->edits = g->redo.back();
	g->redo.pop_back();
	keepSelectionValid();
	syncEdits();
	setStatus(L"Redone.");
}

void onButton(int b)
{
	commitEdits();
	if (b == BTN_UNDO)
	{
		doUndo();
		return;
	}
	if (b == BTN_REDO)
	{
		doRedo();
		return;
	}
	UndoScope undoStep;
	if (b == BTN_MODE || b == BTN_OUTCOME)
	{
		const int menu = b == BTN_MODE ? 0 : 1;
		g->menuOpen = g->menuOpen == menu ? -1 : menu;
		g->menuHover = -1;
	}
	else if (b == BTN_COPY_OUTCOME)
	{
		const gov::Outcome other = g->outcome == gov::Outcome::Victory ? gov::Outcome::Defeat : gov::Outcome::Victory;
		const wchar_t *from = g->outcome == gov::Outcome::Victory ? L"Victory" : L"Defeat";
		const wchar_t *to = g->outcome == gov::Outcome::Victory ? L"Defeat" : L"Victory";
		bool go = true;
		if (g->edits.hasEdits(g->mode, other))
			go = MessageBoxW(g->hwnd, (std::wstring(L"Replace the ") + to + L" layout of this mode with the " + from + L" one?").c_str(), L"DebugTool",
							 MB_YESNO | MB_ICONQUESTION) == IDYES;
		if (go)
		{
			g->edits.copyOutcome(g->mode, g->outcome, other);
			setStatus(std::wstring(L"The ") + to + L" layout of " + modeName(g->mode) + L" now matches " + from +
					  L", sprites you added included (they are switched on for " + to + L" if they were shown for " + from + L").");
		}
	}
	else if (b == BTN_COPY_MODE)
	{
		const gov::Mode other = g->mode == gov::Mode::Duel ? gov::Mode::Arcade : gov::Mode::Duel;
		const wchar_t *outName = outcomeName(g->outcome);
		bool go = true;
		if (g->edits.hasEdits(other, g->outcome))
			go = MessageBoxW(g->hwnd, (std::wstring(L"Replace the ") + outName + L" layout of " + modeName(other) + L" with the one of " + modeName(g->mode) + L"?").c_str(),
							 L"DebugTool", MB_YESNO | MB_ICONQUESTION) == IDYES;
		if (go)
		{
			g->edits.copyMode(g->outcome, g->mode, other);
			setStatus(std::wstring(L"The ") + outName + L" layout of " + modeName(other) + L" now matches " + modeName(g->mode) +
					  L", sprites you added included.");
		}
	}
	else if (b == BTN_ADD_IMAGE)
		addSprite(false);
	else if (b == BTN_ADD_FRAME)
		addSprite(true);
	else if (b == BTN_ASPECT)
		g->aspect = (g->aspect + 1) % kAspectCount;
	else if (b == BTN_RANK)
		g->rank = (g->rank + 1) % kRankCount;
	else if (b == BTN_SAVE)
		save();
	else if (b == BTN_MENU)
	{
		if (gBackToMenu && confirmClose())
			gBackToMenu();
	}
	else if (b == BTN_PREV)
		selectStep(-1);
	else if (b == BTN_NEXT)
		selectStep(1);
	else if (b == BTN_IMG_FILE)
		replaceImage(false);
	else if (b == BTN_IMG_FRAME)
		replaceImage(true);
	else if (b == BTN_IMG_RESET)
	{
		if (partSel())
			g->edits.resetPart(g->selected, g->mode, g->outcome);
		syncEdits();
	}
	else if (b == BTN_HIDE)
	{
		if (partSel() && gov::parts()[g->selected].hideable)
		{
			const bool now = !g->edits.part(g->selected, g->mode, g->outcome).hidden;
			g->edits.setHidden(g->selected, g->mode, g->outcome, now);
			setStatus(now ? L"Hidden in this mode and outcome (shown faded here). The parts measured from it stay where they are."
						  : L"Shown again.");
		}
	}
	else if (b == BTN_ROWGAP)
	{
		if (listSel())
		{
			gov::Rows r = g->edits.part(g->selected, g->mode, g->outcome).rows;
			r.hasGap = !r.hasGap;
			g->edits.setRows(g->selected, g->mode, g->outcome, r);
		}
		syncEdits();
	}
	else if (b == BTN_ROWS_COPY)
	{
		if (listSel())
		{
			const int other = gov::partIndex(std::string(gov::parts()[g->selected].id) == "ally_list" ? "enemy_list" : "ally_list");
			g->edits.setRows(other, g->mode, g->outcome, g->edits.part(g->selected, g->mode, g->outcome).rows);
			setStatus(L"The other list now uses the same distances in this mode.");
		}
	}
	else if (b == BTN_ANCHOR)
		editCustom([](gov::CustomSprite &c, int)
				   {
					   gov::Placement &pl = c.at(g->mode, g->outcome);
					   pl.anchor = (hud::Anchor)(((int)pl.anchor + 1) % 9);
				   },
				   0);
	else if (b == BTN_FLIPX)
		editCustom([](gov::CustomSprite &c, int) { c.at(g->mode, g->outcome).flipX = !c.at(g->mode, g->outcome).flipX; }, 0);
	else if (b == BTN_FLIPY)
		editCustom([](gov::CustomSprite &c, int) { c.at(g->mode, g->outcome).flipY = !c.at(g->mode, g->outcome).flipY; }, 0);
	else if (b == BTN_PLACE_ALL)
	{
		if (customSel())
		{
			g->edits.useEverywhere(customIndex(g->selected), g->mode, g->outcome);
			setStatus(L"This placement now applies to every game mode and outcome of the sprite.");
		}
	}
	else if (b >= BTN_SHOW0 && b <= BTN_SHOW3)
		editCustom([](gov::CustomSprite &c, int mode) { c.inMode[mode] = !c.inMode[mode]; }, (int)kUiModes[b - BTN_SHOW0]);
	else if (b == BTN_SHOW_WIN || b == BTN_SHOW_LOSE)
		editCustom([](gov::CustomSprite &c, int o) { c.onOutcome[o] = !c.onOutcome[o]; }, b == BTN_SHOW_WIN ? 0 : 1);
	else if (b == BTN_DELETE)
		deleteSprite();
	redraw();
}

void applyFonts()
{
	g->family.reset(new gp::FontFamily(L"Segoe UI"));
	if (!g->family->IsAvailable())
		g->family.reset(gp::FontFamily::GenericSansSerif()->Clone());
	g->fNormal.reset(new gp::Font(g->family.get(), 14.0f, gp::FontStyleRegular, gp::UnitPixel));
	g->fSmall.reset(new gp::Font(g->family.get(), 13.0f, gp::FontStyleRegular, gp::UnitPixel));
	g->fBold.reset(new gp::Font(g->family.get(), 17.0f, gp::FontStyleBold, gp::UnitPixel));
}

} // namespace

void setBackToMenuHandler(void (*handler)()) { gBackToMenu = handler; }

bool init(HWND hwnd, const fs::path &startPath)
{
	g = new State();
	g->hwnd = hwnd;
	gp::GdiplusStartupInput in;
	gp::GdiplusStartup(&g->token, &in, nullptr);
	RECT rc;
	GetClientRect(hwnd, &rc);
	g->cw = rc.right;
	g->ch = rc.bottom;
	applyFonts();
	SetWindowLongPtrW(hwnd, GWL_STYLE, GetWindowLongPtrW(hwnd, GWL_STYLE) | WS_CLIPCHILDREN);

	// the argument (GameOver.cpp, a folder), then the exe folder, then the current folder
	wchar_t exe[MAX_PATH] = L"";
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	std::error_code ec;
	const fs::path starts[] = { startPath, fs::path(exe).parent_path(), fs::current_path(ec) };
	bool found = false;
	for (const fs::path &s : starts)
		if (!found)
			found = findGameOverCpp(s, g->cppPath);
	if (!found)
	{
		MessageBoxW(hwnd, L"GameOver.cpp was not found next to DebugTool.exe. Please select it.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		found = askForCpp(g->cppPath);
	}

	createControls();
	if (found)
		loadAll();
	else
		setStatus(L"No GameOver.cpp opened.");
	return found;
}

void shutdown()
{
	if (!g)
		return;
	for (HWND h : g->ed)
		if (h && IsWindow(h))
			DestroyWindow(h);
	g->fNormal.reset();
	g->fSmall.reset();
	g->fBold.reset();
	g->family.reset();
	g->atlasBmp.clear();
	g->frameBmp.clear();
	g->fileBmp.clear();
	const ULONG_PTR token = g->token;
	delete g;
	g = nullptr;
	gp::GdiplusShutdown(token);
}

namespace
{

bool inCanvas(int x, int y)
{
	return x >= 0 && x < g->cw - (int)kPanelW - 16 && y >= (int)kTopBar && y < g->ch - (int)kStatusH;
}

} // namespace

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
		redraw();
		return false;
	case WM_MOUSEWHEEL:
	{
		POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
		ScreenToClient(hwnd, &pt);
		if (g->scroll.contains(pt.x, pt.y))
		{
			SetFocus(hwnd); // commits a number being typed
			g->scroll.wheel(wParam);
			syncEdits();
			redraw();
		}
		return true;
	}
	case WM_MOUSEMOVE:
	{
		const int x = (short)LOWORD(lParam), y = (short)HIWORD(lParam);
		if (g->scroll.dragging)
		{
			g->scroll.dragTo(y);
			syncEdits();
			redraw();
			return true;
		}
		if (g->dragging)
		{
			const View vw = viewOf();
			const float dx = (float)(x - g->dragStartX) / vw.scale, dy = -(float)(y - g->dragStartY) / vw.scale;
			setSelectionPos(std::round(g->dragA + dx), std::round(g->dragB + dy));
			syncEdits();
			redraw();
			return true;
		}
		if (g->menuOpen >= 0)
		{
			const int e = menuEntryAt(x, y);
			if (e != g->menuHover)
			{
				g->menuHover = e;
				redraw();
			}
			return true;
		}
		const int b = buttonAt(x, y);
		if (b != g->hover)
		{
			g->hover = b;
			redraw();
		}
		return true;
	}
	case WM_LBUTTONDOWN:
	{
		SetFocus(hwnd); // takes the focus out of a number box: it commits its value first
		const int x = (short)LOWORD(lParam), y = (short)HIWORD(lParam);
		if (g->scroll.onBar(x, y))
		{
			g->scroll.dragging = true;
			g->scroll.dragTo(y);
			SetCapture(hwnd);
			syncEdits();
			redraw();
			return true;
		}
		if (g->menuOpen >= 0)
		{
			// a click while a dropdown is open picks an entry or just closes it (a click on the other dropdown opens that one)
			const int open = g->menuOpen, entry = menuEntryAt(x, y);
			g->menuOpen = -1;
			g->menuHover = -1;
			if (entry >= 0)
				setMenuChoice(open, entry);
			else
			{
				const int hb = buttonAt(x, y);
				if (hb == BTN_MODE && open != 0)
					g->menuOpen = 0;
				else if (hb == BTN_OUTCOME && open != 1)
					g->menuOpen = 1;
			}
			redraw();
			return true;
		}
		const int b = buttonAt(x, y);
		if (b >= 0)
		{
			onButton(b);
			return true;
		}
		if (inCanvas(x, y))
		{
			const int hit = hitScene(x, y);
			select(hit);
			float a, bb;
			if (hit != kNone && selectionPos(a, bb))
			{
				g->dragBefore = g->edits;
				g->dragging = true;
				g->dragStartX = x;
				g->dragStartY = y;
				g->dragA = a;
				g->dragB = bb;
				SetCapture(hwnd);
			}
		}
		return true;
	}
	case WM_LBUTTONUP:
		if (g->scroll.dragging)
		{
			g->scroll.dragging = false;
			ReleaseCapture();
			return true;
		}
		if (g->dragging)
		{
			g->dragging = false;
			ReleaseCapture();
			if (!(g->dragBefore == g->edits))
			{
				g->undo.push_back(g->dragBefore);
				if (g->undo.size() > 300)
					g->undo.erase(g->undo.begin());
				g->redo.clear();
			}
			redraw();
		}
		return true;
	case WM_KEYDOWN:
	{
		const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
		if (wParam == 'S' && ctrl)
		{
			commitEdits();
			save();
			redraw();
			return true;
		}
		if (ctrl && wParam == 'Z' && !(GetKeyState(VK_SHIFT) & 0x8000))
		{
			doUndo();
			return true;
		}
		if (ctrl && (wParam == 'Y' || (wParam == 'Z' && (GetKeyState(VK_SHIFT) & 0x8000))))
		{
			doRedo();
			return true;
		}
		if (wParam == VK_ESCAPE)
		{
			if (g->menuOpen >= 0)
			{
				g->menuOpen = -1;
				redraw();
				return true;
			}
			select(kNone);
			return true;
		}
		if (wParam == VK_DELETE && customSel())
		{
			UndoScope undoStep;
			deleteSprite();
			return true;
		}
		if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN)
		{
			float a, b;
			if (selectionPos(a, b))
			{
				UndoScope undoStep;
				const float step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10.0f : 1.0f;
				setSelectionPos(a + (wParam == VK_RIGHT ? step : (wParam == VK_LEFT ? -step : 0.0f)),
								b + (wParam == VK_UP ? step : (wParam == VK_DOWN ? -step : 0.0f)));
				syncEdits();
				redraw();
			}
			return true;
		}
		return false;
	}
	case WM_CLOSE:
		commitEdits();
		if (!confirmClose())
			return true; // stay
		return false;
	case WM_DESTROY:
		shutdown();
		return false;
	}
	return false;
}

} // namespace gameovereditor
