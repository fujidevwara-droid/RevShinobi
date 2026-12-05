// DebugTool.exe - Debug-only companion tool for TsukiNoMe.
// The window has the same client (pixel) size as NarutoSenki.exe, read from
// projects/NarutoSenki/lua/window.lua, and hosts the HUD layout editor (Editor.cpp).
// Optional command line argument: path to HudLayer.cpp (or to the repository folder).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <fstream>

#include "Editor.h"

namespace
{
	const wchar_t kClassName[] = L"TsukiNoMeDebugTool";
	const wchar_t kTitle[]     = L"DebugTool - HUD editor";

	// Same defaults as AppDelegate.cpp
	const int kDefaultWidth  = 1280;
	const int kDefaultHeight = 720;

	std::wstring exeDir()
	{
		wchar_t buf[MAX_PATH] = {0};
		GetModuleFileNameW(NULL, buf, MAX_PATH);
		std::wstring p(buf);
		size_t slash = p.find_last_of(L"\\/");
		return slash == std::wstring::npos ? L"." : p.substr(0, slash);
	}

	// Reads `NAME = <integer>` from a Lua file, ignoring `--` comments.
	// The last uncommented assignment wins, like it would when the script runs.
	bool readLuaInt(const std::string &text, const std::string &name, int &out)
	{
		bool found = false;
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t end = text.find('\n', pos);
			if (end == std::string::npos) end = text.size();
			std::string line = text.substr(pos, end - pos);
			pos = end + 1;

			size_t c = line.find("--");
			if (c != std::string::npos) line.erase(c);

			size_t s = line.find_first_not_of(" \t\r");
			if (s == std::string::npos || line.compare(s, name.size(), name) != 0) continue;
			size_t i = s + name.size();
			if (i < line.size() && (isalnum((unsigned char)line[i]) || line[i] == '_')) continue;
			i = line.find_first_not_of(" \t", i);
			if (i == std::string::npos || line[i] != '=') continue;
			i = line.find_first_not_of(" \t", i + 1);
			if (i == std::string::npos || !isdigit((unsigned char)line[i])) continue;
			out = atoi(line.c_str() + i);
			found = true;
		}
		return found;
	}

	void loadWindowSize(int &width, int &height)
	{
		width = kDefaultWidth;
		height = kDefaultHeight;

		const std::wstring dir = exeDir();
		const std::wstring candidates[] = {
			dir + L"\\window.lua",
			dir + L"\\lua\\window.lua",
			dir + L"\\..\\lua\\window.lua",                      // <exe in NarutoSenki\__BIN__>
			dir + L"\\..\\projects\\NarutoSenki\\lua\\window.lua", // <exe in Debug.win32>
		};

		for (const std::wstring &path : candidates)
		{
			std::ifstream f(path.c_str(), std::ios::binary);
			if (!f) continue;
			std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

			int w = 0, h = 0;
			if (readLuaInt(text, "WINDOW_WIDTH", w) && readLuaInt(text, "WINDOW_HEIGHT", h) && w > 0 && h > 0)
			{
				width = w;
				height = h;
			}
			return;
		}
	}

	LRESULT CALLBACK wndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		LRESULT handled = 0;
		if (editor::handleMessage(hWnd, msg, wParam, lParam, handled))
			return handled;

		switch (msg)
		{
		case WM_DESTROY:
			PostQuitMessage(0);
			return 0;
		}
		return DefWindowProcW(hWnd, msg, wParam, lParam);
	}
}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow)
{
	int width, height;
	loadWindowSize(width, height);

	WNDCLASSW wc = {};
	wc.style         = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc   = wndProc;
	wc.hInstance     = hInstance;
	wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = NULL; // the editor paints everything itself
	wc.lpszClassName = kClassName;
	if (!RegisterClassW(&wc)) return 1;

	// Same window style as NarutoSenki.exe (fixed size, minimize only).
	const DWORD style   = WS_CAPTION | WS_POPUPWINDOW | WS_MINIMIZEBOX;
	const DWORD exStyle = WS_EX_APPWINDOW | WS_EX_WINDOWEDGE;

	// width x height is the client area, so grow the outer rect to fit.
	RECT rc = { 0, 0, width, height };
	AdjustWindowRectEx(&rc, style, FALSE, exStyle);
	const int winW = rc.right - rc.left;
	const int winH = rc.bottom - rc.top;

	RECT desktop;
	GetWindowRect(GetDesktopWindow(), &desktop);
	const int x = desktop.left + ((desktop.right - desktop.left) - winW) / 2;
	const int y = desktop.top + ((desktop.bottom - desktop.top) - winH) / 2;

	HWND hWnd = CreateWindowExW(exStyle, kClassName, kTitle, style,
								x < 0 ? 0 : x, y < 0 ? 0 : y, winW, winH,
								NULL, NULL, hInstance, NULL);
	if (!hWnd) return 1;

	std::wstring arg = lpCmdLine ? lpCmdLine : L"";
	if (arg.size() >= 2 && arg.front() == L'"' && arg.back() == L'"')
		arg = arg.substr(1, arg.size() - 2);
	editor::init(hWnd, arg);

	ShowWindow(hWnd, nCmdShow);
	UpdateWindow(hWnd);

	MSG msg;
	while (GetMessageW(&msg, NULL, 0, 0) > 0)
	{
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	return (int)msg.wParam;
}
