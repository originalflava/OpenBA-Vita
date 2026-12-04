// ============================================================================
// src/render/null/render_backend_null.cpp -- the null backend's src/render/common/render_backend.h
// ============================================================================
// NOT RETAIL. Plugs the null DeviceData (device_null.cpp) into the interface slots that
// src/app/video_interface.cpp fills. The second slot is the cutover-only placeholder, as in every
// backend (src/render/metal/render_backend_metal.cpp): it lists the same adapter and modes under its
// own name and never creates a device. Built only with BANISHED_RENDER_BACKEND=null
// (src/render/null/backend.cmake).
// ============================================================================

#include "render_backend.h"   // src/render/common: the declarations
#include "null_entry.h"

#include "video/CompanionData.h"   // Video::DeviceData

#include <cstdio>

namespace Render {
namespace {

class PlaceholderDeviceData final : public ::Video::DeviceData {
public:
    explicit PlaceholderDeviceData(::Video::Device* owner) : ::Video::DeviceData(owner) {}

    bool EnumerateInterfaces() override { return VideoNull::Enumerate(_owner, PlaceholderDeviceName()); }

    bool CreateDevice() override { return false; }

    void Shutdown() override {}
};

}  // namespace

const char* DeviceName() {
    return "Null";
}

::Video::DeviceData* CreateDeviceData(::Video::Device* device) {
    return VideoNull::NewDeviceData(device);
}

// No graphics API: the window needs no flag.
uint64_t GraphicsWindowFlags() {
    return 0;
}

// The boot diagnostics (main.cpp's [SwapProbe] lines): no swap chain here.
void DumpSwapChainState(const char* tag) {
    printf("[SwapProbe %s] not probed on this backend (null: no swap chain)\n", tag);
}

bool BootedExclusiveFullscreen() {
    return false;
}

bool SupportsExclusiveFullscreen() {
    return false;
}

const char* PlaceholderDeviceName() {
    return "Null (compatibility slot)";
}

::Video::DeviceData* PlaceholderCreateDeviceData(::Video::Device* device) {
    return new PlaceholderDeviceData(device);
}

}  // namespace Render
