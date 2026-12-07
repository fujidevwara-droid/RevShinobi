#define NOMINMAX
#include <algorithm>
using std::max; // GDI+ headers call min/max unqualified
using std::min;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commdlg.h>

#include <cwchar>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "Pickers.h"
#include "SelectEdits.h"
#include "SpriteSkins.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")

namespace gp = Gdiplus;
namespace fs = std::filesystem;

namespace pickers
{
namespace
{

std::wstring W(const std::string &s)
{
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
	std::wstring w((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
	return w;
}

std::wstring lowerW(std::wstring t)
{
	for (wchar_t &c : t)
		c = (wchar_t)towlower(c);
	return t;
}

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

// ---- frame picker ----
struct Picker
{
	const hud::Atlases *atlases = nullptr;
	std::vector<const hud::Frame *> all, shown;
	HWND edit = nullptr, list = nullptr;
	std::string result;
	bool ok = false, done = false;

	std::map<int, std::unique_ptr<gp::Bitmap>> atlasBmp;
	std::map<std::string, std::unique_ptr<gp::Bitmap>> frameBmp;
	std::unique_ptr<gp::FontFamily> family;
	std::unique_ptr<gp::Font> font;
};

constexpr int kEdit = 101, kList = 102;
const RECT kPreview = { 340, 12, 628, 424 };

gp::Bitmap *atlasBitmap(Picker &p, int atlas)
{
	auto it = p.atlasBmp.find(atlas);
	if (it != p.atlasBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> bmp(new gp::Bitmap(p.atlases->image(atlas).c_str()));
	if (bmp->GetLastStatus() != gp::Ok)
		bmp.reset();
	gp::Bitmap *raw = bmp.get();
	p.atlasBmp[atlas] = std::move(bmp);
	return raw;
}

gp::Bitmap *frameBitmap(Picker &p, const hud::Frame &f)
{
	auto it = p.frameBmp.find(f.name);
	if (it != p.frameBmp.end())
		return it->second.get();
	std::unique_ptr<gp::Bitmap> out;
	if (gp::Bitmap *atlas = atlasBitmap(p, f.atlas))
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
	p.frameBmp[f.name] = std::move(out);
	return raw;
}

void fill(Picker &p)
{
	wchar_t buf[200] = L"";
	GetWindowTextW(p.edit, buf, 200);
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
	SendMessageW(p.list, WM_SETREDRAW, FALSE, 0);
	SendMessageW(p.list, LB_RESETCONTENT, 0, 0);
	p.shown.clear();
	for (const hud::Frame *f : p.all)
	{
		const std::wstring text = W(p.atlases->atlasName(f->atlas)) + L"  |  " + W(f->name);
		const std::wstring hay = lowerW(text);
		bool all = true;
		for (const std::wstring &t : terms)
			all = all && hay.find(t) != std::wstring::npos;
		if (!all)
			continue;
		p.shown.push_back(f);
		SendMessageW(p.list, LB_ADDSTRING, 0, (LPARAM)text.c_str());
	}
	if (!p.shown.empty())
		SendMessageW(p.list, LB_SETCURSEL, 0, 0);
	SendMessageW(p.list, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(p.list, nullptr, TRUE);
	InvalidateRect(GetParent(p.list), &kPreview, FALSE);
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
	Picker *ps = (Picker *)GetWindowLongPtrW(h, GWLP_USERDATA);
	switch (m)
	{
	case WM_CREATE:
	{
		ps = (Picker *)((CREATESTRUCTW *)l)->lpCreateParams;
		SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)ps);
		const HINSTANCE inst = GetModuleHandleW(nullptr);
		const HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
		ps->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 12, 12, 316, 24, h, (HMENU)(INT_PTR)kEdit, inst, nullptr);
		ps->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 12, 44, 316, 380, h, (HMENU)(INT_PTR)kList, inst, nullptr);
		HWND okB = CreateWindowExW(0, L"BUTTON", L"Use this sprite", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 410, 436, 120, 28, h, (HMENU)(INT_PTR)IDOK, inst, nullptr);
		HWND cancelB = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 538, 436, 90, 28, h, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
		for (HWND c : { ps->edit, ps->list, okB, cancelB })
			SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
		return 0;
	}
	case WM_COMMAND:
	{
		const int id = LOWORD(w), code = HIWORD(w);
		if (id == kEdit && code == EN_CHANGE)
			fill(*ps);
		else if (id == kList && code == LBN_SELCHANGE)
			InvalidateRect(h, &kPreview, FALSE);
		else if (id == IDCANCEL)
			ps->done = true;
		else if (id == IDOK || (id == kList && code == LBN_DBLCLK))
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
			gp::SolidBrush bg(gp::Color(255, 30, 34, 44));
			gr.FillRectangle(&bg, (float)kPreview.left, (float)kPreview.top, (float)(kPreview.right - kPreview.left), (float)(kPreview.bottom - kPreview.top));
			const int sel = ps ? (int)SendMessageW(ps->list, LB_GETCURSEL, 0, 0) : -1;
			if (ps && sel >= 0 && sel < (int)ps->shown.size())
			{
				const hud::Frame &f = *ps->shown[sel];
				float sc = std::min(272.0f / std::max(1.0f, f.srcW), 350.0f / std::max(1.0f, f.srcH));
				sc = std::min(sc, 4.0f);
				const float x0 = kPreview.left + (288.0f - f.srcW * sc) / 2, y0 = kPreview.top + 8.0f + (350.0f - f.srcH * sc) / 2;
				if (gp::Bitmap *bmp = frameBitmap(*ps, f))
				{
					const float tx = f.srcW / 2 + f.offX - f.w / 2, ty = f.srcH / 2 - f.offY - f.h / 2;
					gr.DrawImage(bmp, x0 + tx * sc, y0 + ty * sc, f.w * sc, f.h * sc);
				}
				wchar_t t[240];
				std::swprintf(t, 240, L"%ls   %.0f x %.0f", W(f.name).c_str(), f.srcW, f.srcH);
				gp::SolidBrush tb(gp::Color(255, 170, 180, 200));
				gr.DrawString(t, -1, ps->font.get(), gp::RectF((float)kPreview.left + 8, (float)kPreview.bottom - 44, 272, 38), nullptr, &tb);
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

} // namespace

bool pickFrame(HWND owner, const hud::Atlases &atlases, std::string &name)
{
	const HINSTANCE inst = GetModuleHandleW(nullptr);
	static bool registered = false;
	if (!registered)
	{
		WNDCLASSEXW wc = {};
		wc.cbSize = sizeof(wc);
		wc.style = CS_HREDRAW | CS_VREDRAW;
		wc.lpfnWndProc = proc;
		wc.hInstance = inst;
		wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
		wc.lpszClassName = L"DebugToolSelectFramePicker";
		RegisterClassExW(&wc);
		registered = true;
	}

	Picker ps;
	ps.atlases = &atlases;
	ps.family.reset(new gp::FontFamily(L"Segoe UI"));
	if (!ps.family->IsAvailable())
		ps.family.reset(gp::FontFamily::GenericSansSerif()->Clone());
	ps.font.reset(new gp::Font(ps.family.get(), 13.0f, gp::FontStyleRegular, gp::UnitPixel));
	for (const hud::Frame *f : atlases.allFrames())
		if (hud::validFrameName(f->name))
			ps.all.push_back(f);

	const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
	RECT rc = { 0, 0, 640, 476 };
	AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
	RECT pr;
	GetWindowRect(owner, &pr);
	const int w = rc.right - rc.left, h = rc.bottom - rc.top;
	HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DebugToolSelectFramePicker", L"Pick a sprite from the game's atlases (type to filter)", style,
							   pr.left + ((pr.right - pr.left) - w) / 2, pr.top + ((pr.bottom - pr.top) - h) / 2, w, h, owner, nullptr, inst, &ps);
	if (!dlg)
		return false;
	fill(ps);
	EnableWindow(owner, FALSE);
	ShowWindow(dlg, SW_SHOW);
	SetFocus(ps.edit);
	MSG msg;
	while (!ps.done && GetMessageW(&msg, nullptr, 0, 0) > 0)
		if (!IsDialogMessageW(dlg, &msg))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	EnableWindow(owner, TRUE);
	DestroyWindow(dlg);
	SetForegroundWindow(owner);
	if (!ps.ok)
		return false;
	name = ps.result;
	return true;
}

bool pickImageFile(HWND owner, const fs::path &startDir, fs::path &file)
{
	wchar_t buf[MAX_PATH * 2] = L"";
	const std::wstring dir = startDir.wstring();
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = owner;
	ofn.lpstrFilter = L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All files\0*.*\0\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH * 2;
	ofn.lpstrInitialDir = dir.c_str();
	ofn.lpstrTitle = L"Select the image";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&ofn))
		return false;
	file = buf;
	gp::Bitmap probe(file.c_str());
	if (probe.GetLastStatus() != gp::Ok || probe.GetWidth() == 0 || probe.GetHeight() == 0)
	{
		MessageBoxW(owner, L"That file is not an image the game can use.", L"DebugTool", MB_OK | MB_ICONERROR);
		return false;
	}
	return true;
}

bool relPathFor(const fs::path &file, const fs::path &resDir, const std::map<std::string, fs::path> &pending, std::string &rel, bool &needsCopy)
{
	std::error_code ec;
	const fs::path abs = fs::weakly_canonical(file, ec);
	const fs::path res = fs::weakly_canonical(resDir, ec);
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
		const auto pend = pending.find(cand);
		if (pend != pending.end())
		{
			if (sameContent(pend->second, file))
			{
				rel = cand;
				needsCopy = true;
				return true;
			}
			continue;
		}
		const fs::path dest = resDir / fs::path(cand);
		if (fs::exists(dest, ec) && !sameContent(dest, file))
			continue;
		rel = cand;
		needsCopy = !fs::exists(dest, ec);
		return true;
	}
	return false;
}

} // namespace pickers
