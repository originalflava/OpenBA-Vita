#pragma once
// ============================================================================
// src/ext/place_marks/place_marks.h -- ext.place_marks (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. The game fills the tiles of what is being placed with one soft colour, which a small screen and a
// finger on it leave hard to read. With the row on every tile also has a border (green free, red blocked), the
// whole a stronger outline, a building an arrow at its door, and brackets stand outside its corners, far enough
// apart to show around a fingertip. A road has them around its end.
//
// Seam: the end of PlayerTileRender_DrawOverlay_08c0 (src/game/Player/tool_base_tilerender.cpp), for overlays that
// have tiles alone (the path tool's have lines). Main thread, inside the tool's draw.

struct ToolTileRecord;

namespace Video { class Context; }

namespace Ext {
namespace PlaceMarks {

// The overlay's material, state and transform are still set.
void Draw(Video::Context& context, const ToolTileRecord* tiles, int count);

}  // namespace PlaceMarks
}  // namespace Ext
