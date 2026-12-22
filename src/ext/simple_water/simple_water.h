#pragma once
// ============================================================================
// src/ext/simple_water/simple_water.h -- ext.simple_water (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md). The game's water reads a copy of the frame drawn so far, so the renderer ends
// the main pass, copies the picture and starts a second pass; on the Vita that is a whole scene more. With the row
// on, the water is blended over the picture by the depth the ground left in its alpha, in the same pass
// (src/render/common/simple_water/). It keeps the ripples, the mirrored town, the sky and the soft shores; the
// river bed no longer bends with the ripples, and shows its colour only where the water is shallow.
//
// The two extensions that read the frame's copy themselves, ext.better_water and ext.winter_ice, keep it: with
// either on this row does nothing.
// ============================================================================

namespace Ext {
namespace SimpleWater {

// The Graphics::FrameCopyImageBuffer::Generate seam (registry_boot.cpp installs it), on the drawing thread.
bool SkipFrameCopy();

}  // namespace SimpleWater
}  // namespace Ext
