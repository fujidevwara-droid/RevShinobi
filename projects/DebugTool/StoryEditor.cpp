// Story screen editor: preview of StoryLayer.lua's screen; click and drag to move parts, replace images (file or
// plist frame), add sprites, z order.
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
#include "PanelScroll.h"
#include "Pickers.h"
#include "SpriteSkins.h"
#include "StoryEdits.h"
#include "StoryEditor.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")

namespace gp = Gdiplus;
namespace fs = std::filesystem;

namespace storyeditor
{
namespace
{

constexpr float kTopBar = 48.0f;
constexpr float kStatusH = 28.0f;
constexpr float kPanelW = 330.0f;
constexpr float kDesignH = 320.0f; // CONFIG_SCREEN_HEIGHT (FIXED_HEIGHT): the width follows the aspect ratio
constexpr int kNone = -1;          // selection: a part (0 ..), a custom sprite (partCount ..), nothing
constexpr int kBoxes = 4;          // X, Y, scale, z of the selected part / sprite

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

enum Btn
{
	BTN_ASPECT = 0,
	BTN_SAVE,
	BTN_MENU,
	BTN_ADD_IMAGE, // top bar: add a sprite from an image file / from a game atlas
	BTN_ADD_FRAME,
	BTN_PREV, // side panel from here on
	BTN_NEXT,
	BTN_IMG_FILE,
	BTN_IMG_FRAME,
	BTN_IMG_RESET, // part: back to the original image / position / z order
	BTN_ANCHOR,    // custom sprite only from here on
	BTN_FLIPX,
	BTN_FLIPY,
	BTN_DELETE,
	BTN_COUNT
};

struct State
{
	HWND hwnd = nullptr;
	ULONG_PTR token = 0;
	int cw = 0, ch = 0;

	fs::path luaPath, resDir;
	story::EditSet edits;
	std::string savedEdits;
	bool fileHasEdits = false;
	std::map<std::string, fs::path> pending; // images picked from outside Resources: relative path -> file (copied on save)
	hud::Atlases atlases;
	bool atlasesOk = false;

	int aspect = 2;
	int selected = kNone;
	int hover = -1;
	bool syncing = false;
	std::wstring status;

	// dragging in the preview
	bool dragging = false;
	int dragStartX = 0, dragStartY = 0;
	float dragA = 0, dragB = 0; // the two values being moved when the drag started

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

int partCount() { return (int)story::parts().size(); }
bool isPart(int s) { return s >= 0 && s < partCount(); }
bool isCustom(int s) { return s >= partCount() && s < partCount() + g->edits.customCount(); }
int customIndex(int s) { return s - partCount(); }
bool partSel() { return isPart(g->selected); }
bool customSel() { return isCustom(g->selected); }

bool isDirty() { return g->edits.generate("\n") != g->savedEdits; }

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

// An image file of the Resources folder (red_bg.png, ...) or one just picked, as a bitmap of its own.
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

void drawBmp(gp::Graphics &gr, gp::Bitmap *bmp, float dx, float dy, float dw, float dh, bool flipX, bool flipY)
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
	gr.DrawImage(bmp, pts, 3, 0, 0, (gp::REAL)bmp->GetWidth(), (gp::REAL)bmp->GetHeight(), gp::UnitPixel, &ia);
}

// ---------------------------------------------------------------------------------------
// The scene: what StoryLayer:init() puts on the screen, in design units (Cocos: origin bottom left)
// ---------------------------------------------------------------------------------------

struct Item
{
	int z = 0;
	std::string image;          // "#frame.png" (atlas frame) or an image file of Resources
	std::wstring text;          // a text label instead of an image
	float ax = 0.5f, ay = 0.5f; // anchor
	float x = 0, y = 0;         // position
	float scale = 1;
	bool flipX = false, flipY = false;
	bool fitW = false;          // setScaleX(display.width / width): stretched over the whole screen width
	bool noHit = false;         // a click on it selects nothing (use Previous / Next)
	int sel = kNone;            // what a click on it selects (kNone: nothing)
	float fallbackW = 36, fallbackH = 36;
};

float designW() { return kDesignH * kAspects[g->aspect].ratio; }

const hud::Frame *frameOf(const Item &it)
{
	if (!story::isFrameImage(it.image) || !g->atlasesOk)
		return nullptr;
	return g->atlases.find(it.image.substr(1));
}

void sizeOf(const Item &it, float &w, float &h)
{
	w = it.fallbackW;
	h = it.fallbackH;
	if (!it.text.empty())
	{
		w = 11.0f * (float)it.text.size();
		h = 24.0f;
	}
	else if (story::isFrameImage(it.image))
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

std::vector<Item> buildScene()
{
	const float W_ = designW(), H_ = kDesignH;
	std::vector<Item> v;

	// A part of the screen: its image, z order and move come from the edits.
	auto part = [&](const char *id, float ax, float ay, auto position) -> int {
		const int p = story::partIndex(id);
		const story::PartDef &d = story::parts()[p];
		const story::PartEdit &e = g->edits.part(p);
		Item it;
		it.sel = p;
		it.ax = ax;
		it.ay = ay;
		it.z = g->edits.effectiveZ(p);
		it.image = e.image.empty() ? d.image : e.image;
		float w, h;
		sizeOf(it, w, h);
		position(w, h, it.x, it.y);
		it.x += e.dx;
		it.y += e.dy;
		v.push_back(it);
		return (int)v.size() - 1;
	};

	{
		const int i = part("bg", 0, 0, [&](float, float, float &x, float &y) { x = 0; y = 0; });
		v[i].fitW = true;
		v[i].noHit = true;
	}
	v[part("menu_bar_b", 0, 0, [&](float, float, float &x, float &y) { x = 0; y = 0; })].fitW = true;
	v[part("menu_bar_t", 0, 0, [&](float, float h, float &x, float &y) { x = 0; y = H_ - h; })].fitW = true;
	part("title", 0, 0, [&](float, float h, float &x, float &y) { x = 2; y = H_ - h - 2; });
	{
		// ui.newTTFLabel({text = 'StoryLayer', size = 20}) in the middle of the screen
		const int i = part("label", 0.5f, 0.5f, [&](float, float, float &x, float &y) { x = W_ / 2; y = H_ / 2; });
		v[i].text = L"StoryLayer";
	}
	// the return button is the only item of a menu at (width - 38, 65)
	part("return_btn", 0.5f, 0.5f, [&](float, float, float &x, float &y) { x = W_ - 38; y = 65; });

	// sprites added in the editor
	for (int i = 0; i < g->edits.customCount(); ++i)
	{
		const story::CustomSprite &c = g->edits.custom(i);
		Item it;
		it.sel = partCount() + i;
		it.z = c.z;
		it.image = c.image;
		it.scale = c.scale;
		it.flipX = c.flipX;
		it.flipY = c.flipY;
		it.x = W_ * anchorFracX(c.anchor) + c.x;
		it.y = H_ * anchorFracY(c.anchor) + c.y;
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
	if (it.fitW)
		w = designW();
	const float left = it.x - it.ax * w;
	const float topY = it.y - it.ay * h + h; // Cocos y is up
	return gp::RectF(vw.ox + left * vw.scale, vw.oy + (kDesignH - topY) * vw.scale, w * vw.scale, h * vw.scale);
}

void drawScene(gp::Graphics &gr)
{
	const View vw = viewOf();
	const float W_ = designW();
	gp::SolidBrush screen(C(10, 12, 18));
	gr.FillRectangle(&screen, vw.ox, vw.oy, W_ * vw.scale, kDesignH * vw.scale);

	const std::vector<Item> scene = buildScene();
	const gp::GraphicsState state = gr.Save();
	gr.SetClip(gp::RectF(vw.ox, vw.oy, W_ * vw.scale, kDesignH * vw.scale));
	for (const Item &it : scene)
	{
		const gp::RectF r = itemRect(vw, it);
		if (!it.text.empty())
		{
			gp::Font font(g->family.get(), std::max(4.0f, 20.0f * it.scale * vw.scale), gp::FontStyleRegular, gp::UnitPixel);
			gp::StringFormat fmt;
			fmt.SetAlignment(gp::StringAlignmentCenter);
			fmt.SetLineAlignment(gp::StringAlignmentCenter);
			gp::SolidBrush white(C(255, 255, 255));
			gr.DrawString(it.text.c_str(), -1, &font, r, &fmt, &white);
			continue;
		}
		const hud::Frame *f = frameOf(it);
		if (f)
		{
			// the frame knows its trimmed rectangle inside the untrimmed box (r)
			if (gp::Bitmap *bmp = frameBitmap(*f))
			{
				const float pxX = r.Width / f->srcW, pxY = r.Height / f->srcH;
				const float offX = it.flipX ? -f->offX : f->offX;
				const float offY = it.flipY ? -f->offY : f->offY;
				const float tx = f->srcW / 2 + offX - f->w / 2;
				const float ty = f->srcH / 2 - offY - f->h / 2;
				drawBmp(gr, bmp, r.X + tx * pxX, r.Y + ty * pxY, f->w * pxX, f->h * pxY, it.flipX, it.flipY);
			}
		}
		else if (!story::isFrameImage(it.image) && !it.image.empty())
		{
			if (gp::Bitmap *b = fileBitmap(it.image))
				drawBmp(gr, b, r.X, r.Y, r.Width, r.Height, it.flipX, it.flipY);
			else
			{
				gp::Pen miss(C(150, 70, 70, 160), 1.0f);
				gr.DrawRectangle(&miss, r);
			}
		}
		else
		{
			gp::Pen miss(C(150, 70, 70, 160), 1.0f);
			gr.DrawRectangle(&miss, r);
		}
	}

	// outline of the selected part / sprite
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

// The topmost selectable item under a point of the window, or kNone.
int hitScene(int mx, int my)
{
	const View vw = viewOf();
	const std::vector<Item> scene = buildScene();
	for (size_t i = scene.size(); i-- > 0;)
	{
		const Item &it = scene[i];
		if (it.sel == kNone || it.noHit)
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
// The panel scrolls; content() is the panel moved up by the scroll offset.
float contentHeight() { return customSel() ? 392.0f : (partSel() ? 330.0f : 200.0f); }
gp::RectF content()
{
	gp::RectF p = panelRect();
	g->scroll.layout(p, contentHeight());
	p.Y -= g->scroll.offset;
	return p;
}

gp::RectF elemBox(int i)
{
	const gp::RectF p = content();
	return gp::RectF(p.X + p.Width - 124, p.Y + 86.0f + i * 34.0f, 108, 24);
}

gp::RectF buttonRect(int b)
{
	const gp::RectF p = content();
	switch (b)
	{
	case BTN_ASPECT: return gp::RectF(12, 8, 90, 32);
	case BTN_SAVE: return gp::RectF(108, 8, 80, 32);
	case BTN_MENU: return gp::RectF(194, 8, 110, 32);
	case BTN_ADD_IMAGE: return gp::RectF(328, 8, 120, 32);
	case BTN_ADD_FRAME: return gp::RectF(454, 8, 150, 32);
	case BTN_PREV: return gp::RectF(p.X + 14, p.Y + 10, 90, 26);
	case BTN_NEXT: return gp::RectF(p.X + 108, p.Y + 10, 90, 26);
	case BTN_IMG_FILE: return gp::RectF(p.X + 14, p.Y + 246, 96, 28);
	case BTN_IMG_FRAME: return gp::RectF(p.X + 112, p.Y + 246, 100, 28);
	case BTN_IMG_RESET: return gp::RectF(p.X + 214, p.Y + 246, 102, 28);
	case BTN_ANCHOR: return gp::RectF(p.X + 14, p.Y + 284, 290, 26);
	case BTN_FLIPX: return gp::RectF(p.X + 14, p.Y + 316, 96, 26);
	case BTN_FLIPY: return gp::RectF(p.X + 114, p.Y + 316, 96, 26);
	default: return gp::RectF(p.X + 14, p.Y + 350, 140, 28); // BTN_DELETE
	}
}

// Which buttons exist right now.
bool buttonActive(int b)
{
	if (b < BTN_PREV || b == BTN_PREV || b == BTN_NEXT)
		return true;
	if (b == BTN_IMG_FILE || b == BTN_IMG_FRAME)
		return customSel() || (partSel() && story::parts()[g->selected].skinnable);
	if (b == BTN_IMG_RESET)
		return partSel();
	return customSel(); // anchor, flips, delete
}

void drawText(gp::Graphics &gr, const std::wstring &s, const gp::RectF &r, gp::Font *font, const gp::Color &col, gp::StringAlignment al = gp::StringAlignmentNear)
{
	gp::StringFormat fmt;
	fmt.SetAlignment(al);
	fmt.SetLineAlignment(gp::StringAlignmentCenter);
	gp::SolidBrush br(col);
	gr.DrawString(s.c_str(), -1, font, r, &fmt, &br);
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
		return W(story::parts()[g->selected].title);
	if (customSel())
		return L"Sprite: " + W(g->edits.custom(customIndex(g->selected)).name);
	return L"Nothing selected";
}

void drawTopBar(gp::Graphics &gr)
{
	gp::SolidBrush bar(C(30, 34, 46));
	gr.FillRectangle(&bar, 0.0f, 0.0f, (float)g->cw, kTopBar);
	drawButton(gr, BTN_ASPECT, kAspects[g->aspect].name, true, false);
	drawButton(gr, BTN_SAVE, isDirty() ? L"Save *" : L"Save", true, false);
	drawButton(gr, BTN_MENU, L"Main menu", true, false);
	drawButton(gr, BTN_ADD_IMAGE, L"Add image...", true, false);
	drawButton(gr, BTN_ADD_FRAME, L"Add from atlas...", g->atlasesOk, false);
}

void drawPanelContent(gp::Graphics &gr, const gp::RectF &p)
{
	drawButton(gr, BTN_PREV, L"< Previous", true, false);
	drawButton(gr, BTN_NEXT, L"Next >", true, false);
	drawText(gr, selectionName(), gp::RectF(p.X + 14, p.Y + 46, p.Width - 28, 28), g->fBold.get(), C(235, 238, 246));

	if (!partSel() && !customSel())
	{
		drawText(gr, L"Click a part of the screen in the preview (or use Previous / Next).", gp::RectF(p.X + 14, p.Y + 82, p.Width - 28, 40), g->fSmall.get(), C(150, 160, 180));
		drawText(gr, L"Drag it to move it. Arrow keys move the selection by 1 (Shift: 10).", gp::RectF(p.X + 14, p.Y + 120, p.Width - 28, 40), g->fSmall.get(), C(150, 160, 180));
		drawText(gr, L"Add image... / Add from atlas... put a new sprite on the screen.", gp::RectF(p.X + 14, p.Y + 158, p.Width - 28, 40), g->fSmall.get(), C(150, 160, 180));
		return;
	}

	const bool custom = customSel();
	const story::PartDef *pd = partSel() ? &story::parts()[g->selected] : nullptr;
	drawText(gr, custom ? L"X" : L"Offset X", gp::RectF(p.X + 16, elemBox(0).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));
	drawText(gr, custom ? L"Y" : L"Offset Y", gp::RectF(p.X + 16, elemBox(1).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));
	if (custom)
		drawText(gr, L"Scale", gp::RectF(p.X + 16, elemBox(2).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));
	drawText(gr, L"Z order", gp::RectF(p.X + 16, elemBox(3).Y, 110, 24), g->fNormal.get(), C(200, 206, 220));

	if (custom)
	{
		const story::CustomSprite &c = g->edits.custom(customIndex(g->selected));
		drawText(gr, (story::isFrameImage(c.image) ? L"Atlas frame: " : L"Image file: ") + W(c.image), gp::RectF(p.X + 14, p.Y + 218, p.Width - 28, 22), g->fSmall.get(), C(130, 140, 160));
	}
	else
	{
		const story::PartEdit &e = g->edits.part(g->selected);
		std::wstring t = L"Original z order: " + std::to_wstring(pd->z);
		if (pd->skinnable)
			t += e.image.empty() ? L"    Image: original" : L"    Image: " + W(e.image);
		drawText(gr, t, gp::RectF(p.X + 14, p.Y + 218, p.Width - 28, 22), g->fSmall.get(), C(130, 140, 160));
		if (!pd->skinnable)
			drawText(gr, L"This is text: change it in StoryLayer.lua (ui.newTTFLabel).", gp::RectF(p.X + 14, p.Y + 246, p.Width - 28, 36), g->fSmall.get(), C(130, 140, 160));
	}

	if (buttonActive(BTN_IMG_FILE))
	{
		drawButton(gr, BTN_IMG_FILE, L"Image file...", true, false);
		drawButton(gr, BTN_IMG_FRAME, L"Atlas frame...", g->atlasesOk, false);
	}
	if (partSel())
		drawButton(gr, BTN_IMG_RESET, L"Original", !g->edits.part(g->selected).isDefault(), false);
	if (custom)
	{
		const story::CustomSprite &c = g->edits.custom(customIndex(g->selected));
		drawButton(gr, BTN_ANCHOR, std::wstring(L"Measured from: ") + W(hud::anchorName(c.anchor)), true, false);
		drawButton(gr, BTN_FLIPX, c.flipX ? L"Flip X *" : L"Flip X", true, c.flipX);
		drawButton(gr, BTN_FLIPY, c.flipY ? L"Flip Y *" : L"Flip Y", true, c.flipY);
		drawButton(gr, BTN_DELETE, L"Delete sprite", true, false);
	}
}

void drawPanel(gp::Graphics &gr)
{
	const gp::RectF p = panelRect();
	gp::SolidBrush bg(C(30, 34, 46));
	gp::Pen border(C(60, 68, 92), 1.0f);
	gr.FillRectangle(&bg, p);
	gr.DrawRectangle(&border, p);
	const gp::RectF c = content();
	gr.SetClip(g->scroll.view);
	drawPanelContent(gr, c);
	gr.ResetClip();
	g->scroll.draw(gr);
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

bool elemBoxVisible(int i) // i: 0..3 (X, Y, scale, z)
{
	if (!(partSel() || customSel()))
		return false;
	if (i == 2)
		return customSel();
	return true;
}

void positionControls()
{
	for (int k = 0; k < kBoxes; ++k)
		if (g->ed[k])
		{
			const gp::RectF r = elemBox(k);
			MoveWindow(g->ed[k], (int)r.X, (int)r.Y, (int)r.Width, (int)r.Height, TRUE);
		}
}

void syncEdits()
{
	if (g->selected != g->scrollKey)
	{
		g->scrollKey = g->selected;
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
		if (customSel())
		{
			const story::CustomSprite &c = g->edits.custom(customIndex(g->selected));
			text = numText(k == 0 ? c.x : (k == 1 ? c.y : (k == 2 ? c.scale : (float)c.z)));
		}
		else if (partSel())
		{
			const story::PartEdit &e = g->edits.part(g->selected);
			text = numText(k == 0 ? e.dx : (k == 1 ? e.dy : (k == 2 ? 1.0f : (float)g->edits.effectiveZ(g->selected))));
		}
		SetWindowTextW(h, text.c_str());
		ShowWindow(h, elemBoxVisible(k) && g->scroll.shows(elemBox(k)) ? SW_SHOW : SW_HIDE);
		EnableWindow(h, TRUE);
	}
	g->syncing = false;
}

float boxValue(int i, float fallback)
{
	wchar_t buf[64] = L"";
	GetWindowTextW(g->ed[i], buf, 64);
	wchar_t *end = nullptr;
	const float v = std::wcstof(buf, &end);
	return end != buf ? v : fallback;
}

void commitEdits()
{
	if (g->syncing)
		return;
	if (customSel())
	{
		const int ci = customIndex(g->selected);
		story::CustomSprite c = g->edits.custom(ci);
		c.x = boxValue(0, c.x);
		c.y = boxValue(1, c.y);
		c.scale = boxValue(2, c.scale);
		c.z = (int)std::lround(boxValue(3, (float)c.z));
		g->edits.setCustom(ci, c);
	}
	else if (partSel())
	{
		const story::PartEdit &e = g->edits.part(g->selected);
		g->edits.setOffset(g->selected, boxValue(0, e.dx), boxValue(1, e.dy));
		g->edits.setZ(g->selected, (int)std::lround(boxValue(3, (float)g->edits.effectiveZ(g->selected))));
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

bool findStoryLua(const fs::path &start, fs::path &out)
{
	std::error_code ec;
	if (start.empty())
		return false;
	if (fs::is_regular_file(start, ec) && start.filename() == "StoryLayer.lua")
	{
		out = start;
		return true;
	}
	fs::path dir = fs::is_directory(start, ec) ? start : start.parent_path();
	dir = fs::absolute(dir, ec);
	for (int i = 0; i < 10 && !dir.empty(); ++i)
	{
		for (const char *rel : { "projects/NarutoSenki/lua/ui/StoryLayer.lua", "NarutoSenki/lua/ui/StoryLayer.lua", "lua/ui/StoryLayer.lua" })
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

bool askForLua(fs::path &out)
{
	wchar_t buf[MAX_PATH * 2] = L"";
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g->hwnd;
	ofn.lpstrFilter = L"StoryLayer.lua\0StoryLayer.lua\0Lua files\0*.lua\0\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH * 2;
	ofn.lpstrTitle = L"Open StoryLayer.lua";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;
	out = buf;
	return true;
}

void loadAll()
{
	g->edits = story::EditSet();
	g->fileHasEdits = false;
	g->atlasesOk = false;
	g->pending.clear();
	g->fileBmp.clear();
	g->selected = kNone;

	std::wstring problem;
	bool ok = false;
	const std::string text = hud::readTextFile(g->luaPath, &ok);
	if (!ok)
		problem = L"Cannot read " + g->luaPath.wstring();
	else
	{
		std::vector<std::string> warnings;
		g->fileHasEdits = g->edits.parse(text, warnings);
		if (!g->fileHasEdits)
			problem = L"StoryLayer.lua is missing the STORYEDIT block: it can not be saved until it is added.";
		else if (!warnings.empty())
			problem = W(warnings.front());
	}

	// ui -> lua -> NarutoSenki
	const fs::path root = g->luaPath.parent_path().parent_path().parent_path();
	g->resDir = root / "Resources";

	std::string err;
	g->atlasesOk = fs::is_directory(g->resDir) && g->atlases.load(g->resDir, err);
	if (!g->atlasesOk && problem.empty())
		problem = L"The sprite atlases of the Resources folder could not be loaded: the preview shows boxes.";

	g->savedEdits = g->edits.generate("\n");
	syncEdits();
	setStatus(problem.empty() ? L"Loaded " + g->luaPath.wstring() : problem);
}

bool save()
{
	bool ok = false;
	std::string text = hud::readTextFile(g->luaPath, &ok);
	if (!ok)
	{
		MessageBoxW(g->hwnd, L"Cannot read StoryLayer.lua.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	if (!story::EditSet::hasBlock(text))
	{
		MessageBoxW(g->hwnd, L"StoryLayer.lua has no STORYEDIT:BEGIN / STORYEDIT:END block, so the parts and sprites can not be written.\n\nNothing was written.",
					L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	story::EditSet::replaceBlock(text, g->edits.generate(story::detectEol(text)));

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

	fs::path bak = g->luaPath;
	bak += ".bak";
	fs::copy_file(g->luaPath, bak, fs::copy_options::overwrite_existing, ec);
	std::ofstream out(g->luaPath, std::ios::binary | std::ios::trunc);
	out.write(text.data(), (std::streamsize)text.size());
	out.close();
	if (!out)
	{
		MessageBoxW(g->hwnd, L"Cannot write StoryLayer.lua.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	for (const std::string &rel : files)
		g->pending.erase(rel); // copied: from now on read from Resources
	g->fileBmp.clear();
	g->savedEdits = g->edits.generate("\n");
	g->fileHasEdits = true;
	setStatus(L"Saved StoryLayer.lua (a copy of the old file is StoryLayer.lua.bak).");
	return true;
}

// false: the user cancelled
bool confirmClose()
{
	if (!isDirty())
		return true;
	const int r = MessageBoxW(g->hwnd, L"Save the changes to StoryLayer.lua first?", L"DebugTool", MB_YESNOCANCEL | MB_ICONQUESTION);
	if (r == IDCANCEL)
		return false;
	if (r == IDYES)
		return save();
	return true;
}

// ---------------------------------------------------------------------------------------
// Selection, images, sprites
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
	const int n = partCount() + g->edits.customCount();
	int cur = g->selected == kNone ? (delta > 0 ? -1 : 0) : g->selected;
	select((cur + delta + n) % n);
}

// An image for the selected part / sprite: a file (frame == false) or a frame of a game atlas. Returns the Lua
// image string ("#frame.png" or the file's path under Resources), empty when cancelled.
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
		story::CustomSprite c = g->edits.custom(ci);
		c.image = image;
		g->edits.setCustom(ci, c);
	}
	else if (!g->edits.setImage(g->selected, image))
	{
		MessageBoxW(g->hwnd, L"This part's image can not be replaced.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return;
	}
	setStatus(std::wstring(L"Image set to ") + W(image) + L". Ctrl+S writes it into StoryLayer.lua" +
			  (story::isFrameImage(image) ? L"; the game must have loaded that plist (StoryLayer.lua loads Menu.plist)." : L"."));
}

// Top bar: a new sprite in the middle of the screen.
void addSprite(bool frame)
{
	const std::string image = chooseImage(frame);
	if (image.empty())
		return;
	story::CustomSprite c;
	std::string base = story::isFrameImage(image) ? image.substr(1) : image;
	c.name = hud::SpriteSkins::sanitizeFileName(fs::path(base).stem().string());
	c.image = image;
	const int i = g->edits.addCustom(c);
	select(partCount() + i);
	setStatus(L"Added " + W(c.name) + L". Drag it, or use the boxes. Ctrl+S writes it into StoryLayer.lua.");
}

void deleteSprite()
{
	if (!customSel())
		return;
	g->edits.removeCustom(customIndex(g->selected));
	select(kNone);
	setStatus(L"Sprite deleted. Ctrl+S writes the change into StoryLayer.lua.");
}

void editCustom(void (*change)(story::CustomSprite &))
{
	if (!customSel())
		return;
	const int ci = customIndex(g->selected);
	story::CustomSprite c = g->edits.custom(ci);
	change(c);
	g->edits.setCustom(ci, c);
}

// The two values a drag changes: the offsets of a part, the position of a sprite.
bool selectionPos(float &a, float &b)
{
	if (customSel())
	{
		const story::CustomSprite &c = g->edits.custom(customIndex(g->selected));
		a = c.x;
		b = c.y;
		return true;
	}
	if (partSel())
	{
		const story::PartEdit &e = g->edits.part(g->selected);
		a = e.dx;
		b = e.dy;
		return true;
	}
	return false;
}

void setSelectionPos(float a, float b)
{
	if (customSel())
	{
		const int ci = customIndex(g->selected);
		story::CustomSprite c = g->edits.custom(ci);
		c.x = a;
		c.y = b;
		g->edits.setCustom(ci, c);
	}
	else if (partSel())
		g->edits.setOffset(g->selected, a, b);
}

// ---------------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------------

int buttonAt(int x, int y)
{
	for (int b = 0; b < BTN_COUNT; ++b)
		if (buttonActive(b) && buttonRect(b).Contains((float)x, (float)y) && (b < BTN_PREV || g->scroll.contains(x, y)))
			return b;
	return -1;
}

void onButton(int b)
{
	commitEdits();
	if (b == BTN_ASPECT)
		g->aspect = (g->aspect + 1) % kAspectCount;
	else if (b == BTN_SAVE)
		save();
	else if (b == BTN_MENU)
	{
		if (gBackToMenu && confirmClose())
			gBackToMenu();
	}
	else if (b == BTN_ADD_IMAGE)
		addSprite(false);
	else if (b == BTN_ADD_FRAME)
		addSprite(true);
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
			g->edits.resetPart(g->selected);
		syncEdits();
	}
	else if (b == BTN_ANCHOR)
		editCustom([](story::CustomSprite &c) { c.anchor = (hud::Anchor)(((int)c.anchor + 1) % 9); });
	else if (b == BTN_FLIPX)
		editCustom([](story::CustomSprite &c) { c.flipX = !c.flipX; });
	else if (b == BTN_FLIPY)
		editCustom([](story::CustomSprite &c) { c.flipY = !c.flipY; });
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

	// the argument (HudLayer.cpp, a folder, StoryLayer.lua), then the exe folder, then the current folder
	wchar_t exe[MAX_PATH] = L"";
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	std::error_code ec;
	const fs::path starts[] = { startPath, fs::path(exe).parent_path(), fs::current_path(ec) };
	bool found = false;
	for (const fs::path &s : starts)
		if (!found)
			found = findStoryLua(s, g->luaPath);
	if (!found)
	{
		MessageBoxW(hwnd, L"StoryLayer.lua was not found next to DebugTool.exe. Please select it.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		found = askForLua(g->luaPath);
	}

	createControls();
	if (found)
		loadAll();
	else
		setStatus(L"No StoryLayer.lua opened.");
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
		if (wParam == VK_DELETE && customSel())
		{
			deleteSprite();
			return true;
		}
		if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN)
		{
			float a, b;
			if (selectionPos(a, b))
			{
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

} // namespace storyeditor
