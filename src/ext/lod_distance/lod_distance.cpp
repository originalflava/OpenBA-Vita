// ============================================================================
// src/ext/lod_distance/lod_distance.cpp -- NOT RETAIL. ext.lod_distance (lod_distance.h has the contract)
// ============================================================================

#include "ext/lod_distance/lod_distance.h"

#include "ext/registry.h"
#include "graphics/GraphicsMesh.h"
#include "graphics/Mesh.h"   // Graphics::MeshInstance::_extLodDistanceSq, _extSkipMesh

#include <cctype>
#include <cstdio>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>

namespace Ext {
namespace LodDistance {

namespace {

constexpr float kBack = 0.95f;

std::shared_mutex g_mutex;
std::unordered_map<const ::Graphics::GraphicsMesh*, bool> g_clutter;   // each mesh gathered while it was asked

bool Judge(const ::Graphics::GraphicsMesh* mesh) {
    const System::Filename path = mesh->GetPath();
    std::string text = path._data != nullptr ? path._data : "";
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return IsClutter(text.c_str());
}

// The gather's threads.
bool SkipMesh(const ::Graphics::GraphicsMesh* mesh) {
    if (mesh == nullptr) return false;
    {
        std::shared_lock<std::shared_mutex> lock(g_mutex);
        const auto it = g_clutter.find(mesh);
        if (it != g_clutter.end()) return it->second;
    }
    const bool clutter = Judge(mesh);
    std::unique_lock<std::shared_mutex> lock(g_mutex);
    g_clutter.emplace(mesh, clutter);
    return clutter;
}

}  // namespace

void Frame(float cameraDistance) {
    const float from = Ext().lod_distance ? static_cast<float>(Val().lod_distance_clutter) : 0.0f;
    const bool was = ::Graphics::MeshInstance::_extSkipMesh != nullptr;
    const bool skip = from > 0.0f && cameraDistance >= (was ? from * kBack : from);
    if (skip == was) return;
    ::Graphics::MeshInstance::_extSkipMesh = skip ? &SkipMesh : nullptr;
}

void Forget() {
    ::Graphics::MeshInstance::_extSkipMesh = nullptr;
    std::unique_lock<std::shared_mutex> lock(g_mutex);
    g_clutter.clear();
}

void Sync() {
    const float scale = Ext().lod_distance ? DistanceSqScale(Val().lod_distance_percent) : 1.0f;
    if (scale == ::Graphics::MeshInstance::_extLodDistanceSq) return;
    ::Graphics::MeshInstance::_extLodDistanceSq = scale;
    std::fprintf(stderr, "[LodDistance] detail levels switch at %d%% of retail's distances\n",
                 Ext().lod_distance ? Val().lod_distance_percent : 100);
}

}  // namespace LodDistance
}  // namespace Ext
