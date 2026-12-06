/* tiling: see tiling.h.  Own code, BSD-2-Clause. */
#include "tiling.h"

static double fl(double v) { long i = (long)v; return (double)(v < 0 && (double)i != v ? i - 1 : i); }

WMRect wm_visible_frame(WMRect s, double menubar, double dock)
{
	WMRect v = { s.x, s.y + menubar, s.w, s.h - menubar - dock };
	return v;
}

int wm_tile_frame(int pos, WMRect v, WMRect cur, int from_drag, WMRect *o)
{
	double hw = fl(v.w / 2), hh = fl(v.h / 2);		/* 640 and 349 of 1280 x 699 */
	double lx, lw, rx, rw, ty, th, by, bh;
	/* measured (Mac, 1280 x 800, visible frame 0,30 1280 x 699):  menu: Left 0..641, Right 639..1280, Top 30..380, Bottom 378..729;  drag: Left -1..640, Right 640..1281, Top 30..380, Bottom 379..730 */
	if (from_drag) { lx = v.x - 1; lw = hw + 1; rx = v.x + v.w / 2; rw = hw + 1; ty = v.y; th = v.h - hh; by = v.y + hh; bh = v.h - hh + 1; }
	else { lx = v.x; lw = hw + 1; rx = v.x + hw - 1; rw = v.w - hw + 1; ty = v.y; th = v.h - hh; by = v.y + hh - 1; bh = v.h - hh + 1; }
	switch (pos) {
	case WM_TILE_FILL: *o = v; return 1;
	case WM_TILE_LEFT: *o = (WMRect){ lx, v.y, lw, v.h }; return 1;
	case WM_TILE_RIGHT: *o = (WMRect){ rx, v.y, rw, v.h }; return 1;
	case WM_TILE_TOP: *o = (WMRect){ v.x, ty, v.w, th }; return 1;
	case WM_TILE_BOTTOM: *o = (WMRect){ v.x, by, v.w, bh }; return 1;
	case WM_TILE_TOPLEFT: *o = (WMRect){ lx, ty, lw, th }; return 1;
	case WM_TILE_TOPRIGHT: *o = (WMRect){ rx, ty, rw, th }; return 1;
	case WM_TILE_BOTTOMLEFT: *o = (WMRect){ lx, by, lw, bh }; return 1;
	case WM_TILE_BOTTOMRIGHT: *o = (WMRect){ rx, by, rw, bh }; return 1;
	case WM_TILE_CENTER: *o = (WMRect){ v.x + (v.w - cur.w) / 2, v.y + (v.h - cur.h) / 2, cur.w, cur.h }; return 1;	/* the size stays (measured: 923 x 524 stays 923 x 524) */
	}
	return 0;
}

int wm_hotzone(double px, double py, WMRect s, int edge_drag, int top_drag)
{
	int l = px <= s.x, r = px >= s.x + s.w - 1, t = py <= s.y, side = l || r;
	double dy = py - s.y, db = s.y + s.h - 1 - py;
	if (side && edge_drag) {
		if (dy < 48) return l ? WM_TILE_TOPLEFT : WM_TILE_TOPRIGHT;			/* (0, 45) is the quarter, (0, 50) the half */
		if (db < 22) return l ? WM_TILE_BOTTOMLEFT : WM_TILE_BOTTOMRIGHT;		/* (0, 780) is the quarter, (0, 775) the half */
		return l ? WM_TILE_LEFT : WM_TILE_RIGHT;
	}
	if (t && top_drag) return WM_TILE_FILL;
	return WM_TILE_NONE;
}
