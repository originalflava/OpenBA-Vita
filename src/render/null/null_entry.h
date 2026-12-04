#pragma once
// ============================================================================
// src/render/null/null_entry.h -- what render_backend_null.cpp needs of the null device
// ============================================================================
// NOT RETAIL. The plain entry points of src/render/null/device_null.cpp, so the backend's
// render_backend.h file (render_backend_null.cpp) names no class of this backend.
// ============================================================================

namespace Video {
class Device;
class DeviceData;
}  // namespace Video

namespace VideoNull {

// The null DeviceData for `device` (device_null.cpp).
::Video::DeviceData* NewDeviceData(::Video::Device* device);

// Adds one graphics interface named `interfaceName` to `device`: one adapter, no multisampling,
// the display modes the platform window layer lists (Platform::Window::BuildResolutionList).
bool Enumerate(::Video::Device* device, const char* interfaceName);

}  // namespace VideoNull
