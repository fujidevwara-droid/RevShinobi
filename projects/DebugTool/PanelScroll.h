// Scrolling for a side panel: mouse wheel, and a thin scrollbar that can be clicked or dragged.
#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>

struct PanelScroll
{
	float offset = 0.0f;
	float content = 0.0f; // height of everything in the scrolled area
	Gdiplus::RectF view;
	bool dragging = false;

	float maxOffset() const { return (std::max)(0.0f, content - view.Height); }
	void clamp() { offset = (std::max)(0.0f, (std::min)(offset, maxOffset())); }
	void layout(const Gdiplus::RectF &v, float contentH) { view = v; content = contentH; clamp(); }
	bool contains(int x, int y) const { return view.Contains((float)x, (float)y) != FALSE; }
	bool shows(const Gdiplus::RectF &r) const { return r.Y >= view.Y && r.GetBottom() <= view.GetBottom(); }
	void wheel(WPARAM w) { offset -= GET_WHEEL_DELTA_WPARAM(w) / 120.0f * 48.0f; clamp(); }
	bool onBar(int x, int y) const { return maxOffset() > 0.0f && contains(x, y) && x >= view.GetRight() - 8.0f; }
	float thumbHeight() const { return (std::max)(24.0f, view.Height * view.Height / content); }
	void dragTo(int y)
	{
		const float room = view.Height - thumbHeight();
		if (room > 0.0f)
			offset = (y - view.Y - thumbHeight() / 2.0f) / room * maxOffset();
		clamp();
	}
	void draw(Gdiplus::Graphics &gr) const
	{
		if (maxOffset() <= 0.0f)
			return;
		const float x = view.GetRight() - 6.0f, h = thumbHeight();
		Gdiplus::SolidBrush track(Gdiplus::Color(40, 255, 255, 255)), thumb(Gdiplus::Color(150, 170, 190, 230));
		gr.FillRectangle(&track, x, view.Y, 5.0f, view.Height);
		gr.FillRectangle(&thumb, x, view.Y + (view.Height - h) * offset / maxOffset(), 5.0f, h);
	}
};
