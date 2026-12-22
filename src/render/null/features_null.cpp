// ============================================================================
// src/render/null/features_null.cpp -- the null backend's side of the backend-neutral seams
// ============================================================================
// NOT RETAIL. The bodies of every interface header in src/render/common, of the finish seam
// (Ext::RenderPipe::, src/ext/render_pipe/finish_split.h) and of the AO-after-opaque seam
// (Graphics::ExtAoAfterOpaque). A renderer that draws nothing supports none of the extensions'
// render features: each answers "not supported" through its interface (src/render/common/README.md,
// AGENTS.md §4), so the extension keeps the faithful path, and a request is ignored. Nothing here is
// a silent stub: every feature that has a Supported() says false, and the rest say what they do.
// ============================================================================

#include "ao/ao_backend.h"
#include "async_gpu_create/async_gpu_create_backend.h"
#include "better_clouds/cloud_shadow_backend.h"
#include "better_trees/billboard_shadow_backend.h"
#include "better_trees/foliage_aa_backend.h"
#include "better_water/scene_depth_backend.h"
#include "boot_device_lost/boot_device_lost_backend.h"
#include "compress_ao/compress_ao_backend.h"
#include "create_on_demand/create_on_demand_backend.h"
#include "decal_fog/decal_fog_backend.h"
#include "light_terrain/light_terrain_backend.h"
#include "simple_water/simple_water_backend.h"
#include "dof/dof_backend.h"
#include "draw_batch/instance_bank.h"
#include "draw_batch/smoke_vs_backend.h"
#include "fancy_terrain/terrain_light_backend.h"
#include "map_edge/map_edge_backend.h"
#include "share_gpu_data/share_gpu_data_backend.h"
#include "texture_quality/texture_quality_backend.h"
#include "ext/render_pipe/finish_split.h"
#include "graphics/renderer_ext_ao.h"
#include "video/CompanionData.h"   // Video::ContextData (FinishPresent)
#include "video/Context.h"

#include <cstdint>

// ext.ambient_occlusion: no depth to read, no pass to run.
namespace AoBackend {

bool Supported() {
    return false;
}

void RequestReadableDepth(bool on) {
    (void)on;
}

bool DepthReadable() {
    return false;
}

}  // namespace AoBackend

// ext.async_gpu_create: there is no GPU object to create on a worker.
namespace AsyncGpuCreateBackend {

void Request(bool on) {
    (void)on;
}

bool Supported() {
    return false;
}

}  // namespace AsyncGpuCreateBackend

// ext.better_clouds: no cloud shadow pass.
namespace CloudShadowBackend {

bool Supported() {
    return false;
}

void Request(bool on) {
    (void)on;
}

void Draw(Video::Context& context, const Video::ImageBuffer* noise, const Frame& frame) {
    (void)context;
    (void)noise;
    (void)frame;
}

}  // namespace CloudShadowBackend

// ext.better_trees: there are no shader programs to rewrite; the requests are ignored.
namespace FaaBackend {

void Request(int mode, float fillK, float fillFloor, const BbsRewrite::Params* dither, bool naturalGrowth) {
    (void)mode;
    (void)fillK;
    (void)fillFloor;
    (void)dither;
    (void)naturalGrowth;
}

void SetDrawBloom(bool bloom) {
    (void)bloom;
}

#if BANISHED_TWEAK_OVERLAY
TweakStats Stats() {
    return TweakStats{};
}
#endif

}  // namespace FaaBackend

namespace BbsBackend {

void Request(bool on, bool naturalGrowth) {
    (void)on;
    (void)naturalGrowth;
}

#if BANISHED_TWEAK_OVERLAY
void RequestParams(const BbsRewrite::Params& p) {
    (void)p;
}

BbsRewrite::Params AppliedParams() {
    return BbsRewrite::Params{};
}
#endif

}  // namespace BbsBackend

// ext.better_water: no scene depth to copy; Image() stays null, as the header allows.
namespace SceneDepthBackend {

bool Supported() {
    return false;
}

void Request(bool on) {
    (void)on;
}

void Copy(void* context) {
    (void)context;
}

const Video::ImageBuffer* Image() {
    return nullptr;
}

}  // namespace SceneDepthBackend

// fix.boot_device_lost: no device can be lost.
namespace BootDeviceLostBackend {

void SetFixFlag(const std::atomic<bool>* live) {
    (void)live;
}

}  // namespace BootDeviceLostBackend

// ext.compress_ao: no textures are made.
namespace CompressAoBackend {

void Request(bool on, Ext::DerivedCache::Store* cache) {
    (void)on;
    (void)cache;
}

bool Supported() {
    return false;
}

}  // namespace CompressAoBackend

// ext.create_on_demand: no deferred path, so every object counts as made at load (the header's
// "Off" behaviour, retail's).
namespace CreateOnDemandBackend {

void Request(bool on, int idleMinutes) {
    (void)on;
    (void)idleMinutes;
}

bool Supported() {
    return false;
}

void Prefetch(const void* companion) {
    (void)companion;
}

void Keep(const void* companion) {
    (void)companion;
}

bool VertexBufferMade(const void* companion) {
    (void)companion;
    return true;
}

bool ImageMade(const void* companion) {
    (void)companion;
    return true;
}

}  // namespace CreateOnDemandBackend

// fix.decal_fog: no shaders to fix. (SetFixFlag and FixedCopy are src/render/common's.)
namespace DecalFogBackend {

bool Supported() {
    return false;
}

}  // namespace DecalFogBackend

// ext.light_terrain: nothing draws.
namespace LightTerrainBackend {

void SetVariant(unsigned variant) {
    (void)variant;
}

}  // namespace LightTerrainBackend

// ext.simple_water: nothing draws.
namespace SimpleWaterBackend {

bool BeginWater(bool on) {
    (void)on;
    return false;
}

}  // namespace SimpleWaterBackend

// ext.dof: no pass.
namespace DofBackend {

bool Supported() {
    return false;
}

void Request(bool on) {
    (void)on;
}

void Draw(Video::Context& context, const Frame& frame) {
    (void)context;
    (void)frame;
}

}  // namespace DofBackend

// ext.draw_batch, issue #253: retail's 52-slot bank, so the extension never asks for a wide slot.
namespace InstanceBank {

int32_t Cap() {
    return 52;
}

void SetWide(Video::Context& context, int32_t slot, const Math::Matrix& m) {
    (void)context;
    (void)slot;
    (void)m;
}

}  // namespace InstanceBank

// ext.draw_batch, merged smoke runs: no vertex program is rewritten.
namespace SmokeVsBackend {

void Request(bool on) {
    (void)on;
}

bool Rewritten(const Video::VertexProgram* vp) {
    (void)vp;
    return false;
}

}  // namespace SmokeVsBackend

// ext.fancy_terrain: no lighting pass.
namespace TerrainLightBackend {

bool Supported() {
    return false;
}

void Request(bool on) {
    (void)on;
}

void Draw(Video::Context& context, const Textures& textures, const Frame& frame) {
    (void)context;
    (void)textures;
    (void)frame;
}

}  // namespace TerrainLightBackend

// ext.map_edge: no pass.
namespace MapEdgeBackend {

bool Supported() {
    return false;
}

void Request(bool on) {
    (void)on;
}

void Draw(Video::Context& context, const Frame& frame) {
    (void)context;
    (void)frame;
}

}  // namespace MapEdgeBackend

// ext.share_gpu_data: no GPU objects to share.
namespace ShareGpuDataBackend {

void Request(bool on) {
    (void)on;
}

bool Supported() {
    return false;
}

}  // namespace ShareGpuDataBackend

// ext.texture_quality: no textures.
namespace TextureQualityBackend {

bool Supported() {
    return false;
}

}  // namespace TextureQualityBackend

namespace Ext {
namespace RenderPipe {

// The first half of Finish: the frame ends (ContextData::Finish, device_null.cpp); nothing can be
// lost, so the answer is always 0 and the second half never runs.
int32_t FinishPresent(Video::Context& ctx) {
    ctx._contextData->Finish();
    return 0;
}

void FinishRecover(Video::Device& device, int32_t hr) {
    (void)device;
    (void)hr;
}

// No GPU, no GPU time: "not supported".
bool GpuFrameUs(int64_t* us) {
    (void)us;
    return false;
}

}  // namespace RenderPipe
}  // namespace Ext

namespace Graphics {

// ext.ambient_occlusion's pass: AoBackend::Supported() is false, so this is never asked for work.
void ExtAoAfterOpaque(Video::Context& context, const ExtAoFrame& frame, const RendererSceneEntry& entry) {
    (void)context;
    (void)frame;
    (void)entry;
}

}  // namespace Graphics
