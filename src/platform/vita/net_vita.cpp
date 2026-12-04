// ============================================================================
// src/platform/vita/net_vita.cpp -- Platform::Net on the PS Vita: not supported (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/net_posix.cpp, which opens the system's libcurl with dlopen. The Vita
// has no dynamic loader and no system libcurl, and its one user (ext.update_check) is a desktop
// convenience: CanHttpsGet answers false, the "not supported" answer platform_net.h defines, and
// the extension stays quiet. A later port may link VitaSDK's static libcurl + SceNet; nothing in
// the game depends on it.
// ============================================================================

#include "platform_net.h"

namespace Platform {
namespace Net {

bool CanHttpsGet() {
    return false;
}

int HttpsGet(const char* /*host*/, const char* /*path*/, const char* /*userAgent*/, int /*timeoutMs*/,
             size_t /*maxBytes*/, std::string& body) {
    body.clear();
    return 0;
}

}  // namespace Net
}  // namespace Platform
