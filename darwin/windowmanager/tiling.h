/* tiling: the geometry of WindowManager's window tiling (macOS 15 / 26), as measured on a Mac VM (macOS 26.7.2, 1280 x 800, menu bar 30, Dock 71):
 * the tile frames of Window > Move & Resize and of the green button's popover, the frames a drag to the edge of the screen gives, and the hot zones of the drag.
 * Plain C, no system header: used by the WindowManager daemon, the server of com.apple.windowmanager.server and the tests.  Coordinates: points, origin at the TOP LEFT of the screen
 * (the origin AppKit uses is the bottom left: the caller converts).  Evidence and numbers: docs/development/WINDOW-SNAPPING.md.  Own code, BSD-2-Clause. */
#ifndef WM_TILING_H
#define WM_TILING_H

typedef struct { double x, y, w, h; } WMRect;

/* WMWindowTilingPosition: the numbers AppKit puts in _WMRequestTilingPositionActionInfo.tilingPosition (-[NSWindow _zoomLeft:] passes 2, _zoomRight: 4 ...; read from the disassembly of AppKit 26) */
enum {
	WM_TILE_NONE = 0, WM_TILE_TOP = 1, WM_TILE_LEFT = 2, WM_TILE_BOTTOM = 3, WM_TILE_RIGHT = 4, WM_TILE_CENTER = 5, WM_TILE_FILL = 6, WM_TILE_UNTILE = 7,
	WM_TILE_TOPLEFT = 8, WM_TILE_TOPRIGHT = 9, WM_TILE_BOTTOMLEFT = 10, WM_TILE_BOTTOMRIGHT = 11,
	WM_TILE_LEFT_AND_RIGHT = 12, WM_TILE_RIGHT_AND_LEFT = 13, WM_TILE_TOP_AND_BOTTOM = 14, WM_TILE_BOTTOM_AND_TOP = 15, WM_TILE_QUARTERS = 16,
	WM_TILE_LEFT_THREE_UP = 18, WM_TILE_RIGHT_THREE_UP = 19, WM_TILE_TOP_THREE_UP = 20, WM_TILE_BOTTOM_THREE_UP = 21
};

/* the area tiles fill: the screen below the menu bar and above the Dock (what NSScreen.visibleFrame says).  menubar and dock are heights in points (dock: 0 when it is hidden or at a side). */
WMRect wm_visible_frame(WMRect screen, double menubar, double dock);

/* The frame a window takes for a tiling position, or 0 for a position that has no single frame (an arrangement that needs several windows, untile).
 * from_drag: the frame a drag to the screen edge gives (the halves touch and reach 1 point past the screen edge), otherwise the frame of the menu / the popover (the halves overlap by 2 points
 * and stay inside the screen).  current: the window's frame now (center keeps its size). */
int wm_tile_frame(int pos, WMRect visible, WMRect current, int from_drag, WMRect *out);

/* The tile a drag asks for when the pointer is at (px, py) of the screen: only the very edge pixel of the screen counts (a pointer 1 point from the edge does nothing; the edge never needs a delay),
 * left / right edge = half, the top 48 points (and the bottom 22) of a side edge = the quarter, the top edge = fill, the bottom edge = nothing (the Dock is there).
 * Preferences (com.apple.WindowManager): EnableTilingByEdgeDrag (sides and corners), EnableTopTilingByEdgeDrag (top edge).  Returns WM_TILE_NONE or a WM_TILE_ value. */
int wm_hotzone(double px, double py, WMRect screen, int edge_drag, int top_drag);

#endif
