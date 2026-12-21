#define NOMINMAX
#include <algorithm>
using std::max; // GDI+ headers call min/max unqualified
using std::min;

#include "MainMenu.h"

#include <objidl.h>
#include <gdiplus.h>

#include <memory>
#include <string>

#pragma comment(lib, "gdiplus.lib")

namespace gp = Gdiplus;

namespace mainmenu
{
namespace
{

struct Entry
{
	Choice choice;
	const wchar_t *title;
	const wchar_t *text;
	bool enabled;
};

const Entry kEntries[] = {
	{ Choice::Hud, L"HUD editor",
	  L"The in-game HUD (HudLayer.cpp): move and scale elements, replace sprite images, add your own sprites.", true },
	{ Choice::Select, L"Select screen editor",
	  L"The character select screen (SelectLayer.lua): preview, button grid columns / pages / padding per game mode.", true },
	{ Choice::GameOver, L"Game over screen editor",
	  L"The result screen (GameOver.cpp): move, scale, re-order and re-skin its parts per game mode (Normal, Duels, Arcade).", true },
	{ Choice::Story, L"Story screen editor",
	  L"The story screen (StoryLayer.lua): move, re-order and re-skin its parts, add images from a file or from a plist.", true },
};
constexpr int kCount = (int)(sizeof(kEntries) / sizeof(kEntries[0]));

struct State
{
	HWND hwnd = nullptr;
	ULONG_PTR token = 0;
	int cw = 0, ch = 0;
	int hover = -1;
	int focus = 0;
	std::unique_ptr<gp::FontFamily> family;
	std::unique_ptr<gp::Font> fTitle, fSub, fItem, fText;
};
State *s = nullptr;

gp::Color C(int r, int g, int b, int a = 255) { return gp::Color((BYTE)a, (BYTE)r, (BYTE)g, (BYTE)b); }

gp::RectF buttonRect(int i)
{
	const float w = 560.0f, h = 92.0f, gap = 18.0f;
	const float total = kCount * h + (kCount - 1) * gap;
	const float x = ((float)s->cw - w) / 2;
	const float y = ((float)s->ch - total) / 2 + 36.0f + i * (h + gap);
	return gp::RectF(x, y, w, h);
}

int hit(int x, int y)
{
	for (int i = 0; i < kCount; ++i)
		if (buttonRect(i).Contains((float)x, (float)y))
			return i;
	return -1;
}

void paint()
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(s->hwnd, &ps);
	{
		gp::Bitmap back(s->cw, s->ch, PixelFormat32bppPARGB);
		gp::Graphics gr(&back);
		gr.SetSmoothingMode(gp::SmoothingModeAntiAlias);
		gr.SetTextRenderingHint(gp::TextRenderingHintClearTypeGridFit);
		gp::SolidBrush bg(C(24, 27, 36));
		gr.FillRectangle(&bg, 0, 0, s->cw, s->ch);

		gp::StringFormat center;
		center.SetAlignment(gp::StringAlignmentCenter);
		gp::SolidBrush titleBrush(C(235, 238, 246)), subBrush(C(140, 150, 172));
		const float top = buttonRect(0).Y;
		gr.DrawString(L"DebugTool", -1, s->fTitle.get(), gp::RectF(0, top - 120, (float)s->cw, 50), &center, &titleBrush);
		gr.DrawString(L"Choose what to edit", -1, s->fSub.get(), gp::RectF(0, top - 64, (float)s->cw, 24), &center, &subBrush);

		for (int i = 0; i < kCount; ++i)
		{
			const Entry &e = kEntries[i];
			const gp::RectF r = buttonRect(i);
			const bool hot = e.enabled && (s->hover == i || s->focus == i);
			gp::SolidBrush fill(e.enabled ? (hot ? C(58, 74, 112) : C(40, 46, 64)) : C(32, 36, 48));
			gp::Pen border(e.enabled ? (hot ? C(120, 160, 255) : C(70, 80, 108)) : C(52, 58, 74), hot ? 2.0f : 1.0f);
			gr.FillRectangle(&fill, r);
			gr.DrawRectangle(&border, r);
			gp::SolidBrush ti(e.enabled ? C(235, 238, 246) : C(110, 118, 138)), tx(e.enabled ? C(170, 180, 202) : C(96, 104, 122));
			gr.DrawString(e.title, -1, s->fItem.get(), gp::RectF(r.X + 20, r.Y + 12, r.Width - 40, 28), nullptr, &ti);
			gr.DrawString(e.text, -1, s->fText.get(), gp::RectF(r.X + 20, r.Y + 44, r.Width - 40, 40), nullptr, &tx);
		}

		gp::Graphics screen(hdc);
		screen.DrawImage(&back, 0, 0, s->cw, s->ch);
	}
	EndPaint(s->hwnd, &ps);
}

void redraw() { InvalidateRect(s->hwnd, nullptr, FALSE); }

} // namespace

void init(HWND hwnd)
{
	s = new State();
	s->hwnd = hwnd;
	gp::GdiplusStartupInput in;
	gp::GdiplusStartup(&s->token, &in, nullptr);
	RECT rc;
	GetClientRect(hwnd, &rc);
	s->cw = rc.right;
	s->ch = rc.bottom;
	s->family.reset(new gp::FontFamily(L"Segoe UI"));
	if (!s->family->IsAvailable())
		s->family.reset(gp::FontFamily::GenericSansSerif()->Clone());
	s->fTitle.reset(new gp::Font(s->family.get(), 38.0f, gp::FontStyleBold, gp::UnitPixel));
	s->fSub.reset(new gp::Font(s->family.get(), 16.0f, gp::FontStyleRegular, gp::UnitPixel));
	s->fItem.reset(new gp::Font(s->family.get(), 22.0f, gp::FontStyleBold, gp::UnitPixel));
	s->fText.reset(new gp::Font(s->family.get(), 14.0f, gp::FontStyleRegular, gp::UnitPixel));
	redraw();
}

void shutdown()
{
	if (!s)
		return;
	s->fTitle.reset();
	s->fSub.reset();
	s->fItem.reset();
	s->fText.reset();
	s->family.reset();
	const ULONG_PTR token = s->token;
	delete s;
	s = nullptr;
	gp::GdiplusShutdown(token);
}

bool handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT &result, Choice &chosen)
{
	chosen = Choice::None;
	if (!s || hwnd != s->hwnd)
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
		s->cw = LOWORD(lParam);
		s->ch = HIWORD(lParam);
		redraw();
		return false;
	case WM_MOUSEMOVE:
	{
		const int h = hit((short)LOWORD(lParam), (short)HIWORD(lParam));
		if (h != s->hover)
		{
			s->hover = h;
			redraw();
		}
		return true;
	}
	case WM_SETCURSOR:
		if (LOWORD(lParam) == HTCLIENT && s->hover >= 0 && kEntries[s->hover].enabled)
		{
			SetCursor(LoadCursor(nullptr, IDC_HAND));
			result = TRUE;
			return true;
		}
		return false;
	case WM_LBUTTONDOWN:
	{
		const int h = hit((short)LOWORD(lParam), (short)HIWORD(lParam));
		if (h >= 0 && kEntries[h].enabled)
			chosen = kEntries[h].choice;
		else if (h >= 0)
			MessageBoxW(hwnd, L"This editor is not available yet.", L"DebugTool", MB_OK | MB_ICONINFORMATION);
		return true;
	}
	case WM_KEYDOWN:
		if (wParam == VK_DOWN || wParam == VK_UP)
		{
			const int step = wParam == VK_DOWN ? 1 : kCount - 1;
			s->focus = (s->focus + step) % kCount;
			redraw();
			return true;
		}
		if (wParam == VK_RETURN || wParam == VK_SPACE)
		{
			if (kEntries[s->focus].enabled)
				chosen = kEntries[s->focus].choice;
			return true;
		}
		if (wParam >= '1' && wParam < '1' + kCount && kEntries[wParam - '1'].enabled)
		{
			chosen = kEntries[wParam - '1'].choice;
			return true;
		}
		return false;
	}
	return false;
}

} // namespace mainmenu
