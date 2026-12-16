// ============================================================================
// src/render/null/device_null.cpp -- the null backend's Video::DeviceData and its eleven companions
// ============================================================================
// NOT RETAIL. A renderer that draws nothing, for a platform with no GPU backend yet (the PS Vita,
// docs/PORTING_VITA_DESIGN.md §6.4, task V2-16) and for building and booting the game without a GPU.
//
// WHAT IT DOES AND DOES NOT DO
//  * Every resource is created and answers success, so loading, the simulation, the UI's layout
//    and saving all run exactly as with a GPU backend: no game feature is switched off by this file.
//  * Vertex and index buffers keep their bytes in memory. The engine writes into a dynamic buffer
//    through Lock between BeginVertices and EndVertices, and a buffer's Serialize must read (load) or
//    write (save) its payload, or the stream behind it would be out of step; both need real memory.
//    Images keep nothing: Read answers false ("not readable", the answer Metal gives for the formats
//    it cannot read back), so a screenshot or the cursor image is not available.
//  * BeginCommands takes the device lock and Finish releases it, as on every backend: the engine
//    and ext.render_pipe pair their own Unlock / Lock calls with that hold.
//  * Draws, clears and binds do nothing. Finish ends the frame: with no display to wait for, it
//    holds the frame to 1/30 s (the Vita's target rate, docs/PORTING_VITA_DESIGN.md §2), as a
//    vsynced present would, so the main loop does not spin a core.
//  * The window is SDL's; nothing is ever shown in it.
//
// The slot list and every signature are src/engine/video/CompanionData.h's. The bodies follow the
// Metal backend's where the engine depends on what they do (src/render/metal/backend.mm: the dynamic
// vertex / index bookkeeping, ConstantBufferData::Create's offsets, the buffers' Serialize).
// ============================================================================

#include "null_entry.h"

#include "video/CompanionData.h"
#include "video/Device.h"
#include "video/Buffers.h"
#include "video/ImageBuffer.h"
#include "video/Context.h"
#include "io/Serializer.h"
#include "system/MemoryAllocator.h"
#include "platform/common/platform_window_hooks.h"
#include "display_geometry.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

namespace VideoNull {
namespace {

// The frame Finish holds to: 1/30 s.
const uint64_t kFrameNs = 1000000000ull / 30u;

// ---- buffers: bytes in memory -------------------------------------------------------------------
// One body for the index and vertex buffers, whose slots are the same but Bind's.
struct MemoryBuffer {
    std::vector<uint8_t> bytes;
    uint32_t cursor = 0;   // the next Lock's offset; rewinds when a Lock would not fit

    bool Create(uint32_t sizeBytes, const void* data) {
        bytes.assign(sizeBytes, 0);
        if (data != nullptr && sizeBytes != 0) {
            std::memcpy(bytes.data(), data, sizeBytes);
        }
        cursor = 0;
        return true;
    }

    bool SetData(int32_t sizeBytes, int32_t offsetBytes, const void* src) {
        if (sizeBytes < 0 || offsetBytes < 0) return false;
        if (static_cast<size_t>(offsetBytes) + static_cast<size_t>(sizeBytes) > bytes.size()) return false;
        if (src == nullptr && sizeBytes != 0) return false;
        if (sizeBytes != 0) {
            std::memcpy(bytes.data() + offsetBytes, src, static_cast<size_t>(sizeBytes));
        }
        return true;
    }

    void* Lock(int32_t sizeBytes, int32_t* outByteOffset) {
        if (sizeBytes < 0 || static_cast<size_t>(sizeBytes) > bytes.size()) return nullptr;
        if (static_cast<size_t>(cursor) + static_cast<size_t>(sizeBytes) > bytes.size()) {
            cursor = 0;
        }
        if (outByteOffset != nullptr) *outByteOffset = static_cast<int32_t>(cursor);
        uint8_t* ptr = bytes.data() + cursor;
        cursor += static_cast<uint32_t>(sizeBytes);
        return ptr;
    }
};

// The Serialize slot of both buffers (Metal's SerializeBuffer, src/render/metal/backend.mm, without
// the GPU object): the dynamic flag, the size, then the payload, read into a new buffer or written
// from this one.
template <class Owner>
void SerializeBuffer(Owner* owner, MemoryBuffer& buffer, IO::Serializer* serializer) {
    const bool loading = static_cast<int>(serializer->GetDirection()) == 0;
    serializer->Serialize(owner->dynamic, nullptr);
    serializer->Serialize(owner->size, nullptr);
    if (loading) {
        buffer.Create(static_cast<uint32_t>(owner->size), nullptr);
        if (owner->size > 0) {
            serializer->SerializeBytes(owner->size, buffer.bytes.data(), nullptr);
        }
        return;
    }
    if (owner->size > 0 && buffer.bytes.size() >= static_cast<size_t>(owner->size)) {
        serializer->SerializeBytes(owner->size, buffer.bytes.data(), nullptr);
    } else if (owner->size > 0) {
        // Never created (size set by the owner alone): the stream still gets size bytes.
        std::vector<uint8_t> zeros(static_cast<size_t>(owner->size), 0);
        serializer->SerializeBytes(owner->size, zeros.data(), nullptr);
    }
}

class IndexBufferData final : public ::Video::IndexBufferData {
public:
    explicit IndexBufferData(::Video::IndexBuffer* owner) : ::Video::IndexBufferData(owner) {}

    bool Create(uint32_t sizeBytes, uint8_t dynamic, const void* data) override {
        _owner->size = sizeBytes;
        _owner->dynamic = dynamic;
        return _buffer.Create(sizeBytes, data);
    }
    bool SetData(int32_t sizeBytes, int32_t offsetBytes, const void* src) override {
        return _buffer.SetData(sizeBytes, offsetBytes, src);
    }
    void* Lock(int32_t sizeBytes, int32_t* outByteOffset) override {
        return _buffer.Lock(sizeBytes, outByteOffset);
    }
    void Unlock() override {}
    void Bind(void* context) override { (void)context; }
    void Serialize(IO::Serializer* serializer) override {
        SerializeBuffer(_owner, _buffer, serializer);
    }

private:
    MemoryBuffer _buffer;
};

class VertexBufferData final : public ::Video::VertexBufferData {
public:
    explicit VertexBufferData(::Video::VertexBuffer* owner) : ::Video::VertexBufferData(owner) {}

    bool Create(uint32_t sizeBytes, uint8_t dynamic, const void* data) override {
        _owner->size = sizeBytes;
        _owner->dynamic = dynamic;
        return _buffer.Create(sizeBytes, data);
    }
    bool SetData(int32_t sizeBytes, int32_t offsetBytes, const void* src) override {
        return _buffer.SetData(sizeBytes, offsetBytes, src);
    }
    void* Lock(int32_t sizeBytes, int32_t* outByteOffset) override {
        return _buffer.Lock(sizeBytes, outByteOffset);
    }
    void Unlock() override {}
    void Bind(void* context, uint32_t startSlot, uint32_t offsetBytes, uint32_t strideBytes) override {
        (void)context;
        (void)startSlot;
        (void)offsetBytes;
        (void)strideBytes;
    }
    void Serialize(IO::Serializer* serializer) override {
        SerializeBuffer(_owner, _buffer, serializer);
    }

private:
    MemoryBuffer _buffer;
};

class ConstantBufferData final : public ::Video::ConstantBufferData {
public:
    explicit ConstantBufferData(::Video::ConstantBuffer* owner) : ::Video::ConstantBufferData(owner) {}

    // The constants' offsets in the bank, as every backend lays them out (Metal's Create).
    bool Create() override {
        int offset = 0;
        for (int i = 0; i < _owner->_constantCount; ++i) {
            auto& e = _owner->_constantData[i];
            e.offset = offset;
            offset += e.size;
        }
        return true;
    }
    void Bind(void* context, const void* srcData, int32_t first, int32_t sizeBytes) override {
        (void)context;
        (void)srcData;
        (void)first;
        (void)sizeBytes;
    }
    int32_t SlotIndexPlusOne() override { return _owner->_uploadIndex + 1; }
};

// ---- images: nothing kept ------------------------------------------------------------------------
class ImageBufferData final : public ::Video::ImageBufferData {
public:
    explicit ImageBufferData(::Video::ImageBuffer* owner) : ::Video::ImageBufferData(owner) {}

    void AttachColorBuffer() override {}
    void AttachDepthBuffer() override {}
    bool Create(const Collection::Array<Collection::Array<uint8_t> >* levels) override {
        (void)levels;
        return true;
    }
    void Bind(void* context, unsigned slot) override {
        (void)context;
        (void)slot;
    }
    bool Update(void* data, int width, int height) override {
        (void)data;
        (void)width;
        (void)height;
        return true;
    }
    // No texels to read back: "not readable".
    bool Read(void* dst, int width, int height) override {
        (void)dst;
        (void)width;
        (void)height;
        return false;
    }
};

class RenderBufferData final : public ::Video::RenderBufferData {
public:
    explicit RenderBufferData(::Video::RenderBuffer* owner) : ::Video::RenderBufferData(owner) {}

    bool Slot1() override { return true; }
    void Bind(void* context) override { (void)context; }
    void Resolve(void* context, ::Video::RenderBuffer* other, bool flag) override {
        (void)context;
        (void)other;
        (void)flag;
    }
};

// ---- programs and states: created, never bound to anything ---------------------------------------
class VertexLayoutData final : public ::Video::VertexLayoutData {
public:
    explicit VertexLayoutData(::Video::VertexLayout* owner) : ::Video::VertexLayoutData(owner) {}

    void Bind(void* context) override { (void)context; }
    void PlatformCreate() override {}
};

class VertexProgramData final : public ::Video::VertexProgramData {
public:
    explicit VertexProgramData(::Video::VertexProgram* owner) : ::Video::VertexProgramData(owner) {}

    bool PlatformCreate() override { return true; }
    void Bind(void* context, int permutation) override {
        (void)context;
        (void)permutation;
    }
};

class PixelProgramData final : public ::Video::PixelProgramData {
public:
    explicit PixelProgramData(::Video::PixelProgram* owner) : ::Video::PixelProgramData(owner) {}

    bool PlatformCreate() override { return true; }
    void Bind(void* context, int permutation) override {
        (void)context;
        (void)permutation;
    }
};

class RenderStateData final : public ::Video::RenderStateData {
public:
    explicit RenderStateData(::Video::RenderState* owner) : ::Video::RenderStateData(owner) {}

    bool Create() override { return true; }
    void Bind(void* context) override { (void)context; }
};

class VideoProgramData final : public ::Video::VideoProgramData {
public:
    explicit VideoProgramData(::Video::VideoProgram* owner) : ::Video::VideoProgramData(owner) {}

    bool Slot1() override { return true; }
    void Bind(void* context, int detail) override {
        (void)context;
        (void)detail;
    }
};

// ---- the context: the dynamic-vertex bookkeeping, no draws ---------------------------------------
class ContextData final : public ::Video::ContextData {
public:
    explicit ContextData(::Video::Context* owner) : ::Video::ContextData(owner) {}

    // A frame starts on the back buffer, as every backend starts it (DX11 contextdata.cpp,
    // Vulkan device.cpp): the context's render buffer is the default one and the viewport
    // the whole back buffer. Context::Reset clears the render buffer, and UI::SpriteContext::
    // Begin reads it unguarded, as retail does; nothing else sets it before a frame's UI.
    //
    // The device lock: a begun frame holds it until Finish, as on every backend (DX11
    // contextdata.cpp's BeginCommands / Finish, render_pipe_finish.cpp's FinishPresent; Vulkan
    // device.cpp). Its holders count on that pairing: ext.render_pipe's gate drops the lock for its
    // wait and takes it again (render_pipe.cpp Gate), so a begin that took none left the render
    // thread holding the device lock after every gated frame, and the main thread's next buffer
    // construction (Video::*Buffer::PlatformConstruct) waited for it forever (PS Vita stress run,
    // 2026-12-16: ext.leaf_lod's first upload, ~world frame 870 of the 150-citizen town).
    // (Not analysed by clang -Wthread-safety: the lock spans BeginCommands .. Finish.)
    bool BeginCommands() NO_THREAD_SAFETY_ANALYSIS override {
        ::Video::Context* const ctx = _owner;
        ::Video::Device* const device = ctx->_device;
        device->Lock();
        // The frame's submission counts, zeroed and counted as DX11 counts them (contextdata.cpp): the
        // debug interface's batch figure and the stress harness's draws per frame read them.
        ctx->_trianglesSubmitted = 0;
        ctx->_verticesSubmitted = 0;
        ctx->_drawsSubmitted = 0;
        ctx->_objectsSubmitted = 0;
        ctx->SetRenderBuffer(ctx->_defaultRenderBuffer);
        ::Video::Viewport vp{};
        vp.x = 0;
        vp.y = 0;
        vp.width = device->backBufferWidth;
        vp.height = device->backBufferHeight;
        ctx->SetViewport(vp);
        return true;
    }
    void EndCommands() override {}

    // The end of the frame: the device lock BeginCommands took is released (DX11's Present +
    // Unlock; ext.render_pipe's FinishPresent runs this), then the frame is held to kFrameNs since
    // the previous one -- with the lock already free, so the pace does not hold up another thread.
    void Finish() NO_THREAD_SAFETY_ANALYSIS override {
        _owner->_device->Unlock();
        const uint64_t now = SDL_GetTicksNS();
        if (_lastFinishNs != 0 && now - _lastFinishNs < kFrameNs) {
            SDL_DelayNS(kFrameNs - (now - _lastFinishNs));
        }
        _lastFinishNs = SDL_GetTicksNS();
    }

    void Clear(::Video::ClearFlags flags, unsigned color, float depth, int stencil) override {
        (void)flags;
        (void)color;
        (void)depth;
        (void)stencil;
    }
    void BindRenderBuffer() override {}
    void BindViewport() override {}
    void BindScissor() override {}
    void BindTransforms() override {}
    void BindTextureNone(int slot) override { (void)slot; }
    void BindIndexNone() override {}
    void BindVertexNone(int slot) override { (void)slot; }
    void DrawIndexed(int primitiveType, int baseVertex, int vertexCount, int startIndex, int indexCount,
                     int instanceCount) override {
        (void)primitiveType;
        (void)baseVertex;
        (void)startIndex;
        _owner->_trianglesSubmitted += (indexCount / 3) * instanceCount;
        _owner->_verticesSubmitted += vertexCount * instanceCount;
        _owner->_drawsSubmitted += 1;
        _owner->_objectsSubmitted += instanceCount;
    }
    // Retail's transform bank (Context::_transforms[52]); the DX11 and Metal answer.
    int GetMaxDynamicInstances(int a, int b, int c) override {
        (void)a;
        (void)b;
        (void)c;
        return 52;
    }

    // The engine writes the vertices through _dynamicVertexCursor between Begin and End (Metal's
    // bodies, without the draw).
    bool BeginVertices(int vertexCount, int vertexStride) override {
        if (vertexCount < 0 || vertexStride <= 0) return false;
        auto c = _owner;
        c->_dynamicVertexStride = vertexStride;
        c->_dynamicVertexCount = vertexCount;
        c->_dynamicVertexCursor =
            static_cast<uint8_t*>(c->_dynamicVertexBuffer->Lock(vertexCount * vertexStride, c->_dynamicVertexOffset));
        c->_dynamicVertexBase = c->_dynamicVertexCursor;
        return c->_dynamicVertexCursor != nullptr;
    }
    void EndVertices(int primitiveType) override {
        (void)primitiveType;
        auto c = _owner;
        c->_trianglesSubmitted += c->_dynamicVertexCount / 3;
        c->_verticesSubmitted += c->_dynamicVertexCount;
        c->_drawsSubmitted += 1;
        c->_objectsSubmitted += 1;
        c->_dynamicVertexCursor = nullptr;
        c->_dynamicVertexBuffer->Unlock();
    }
    bool BeginIndexedVertices(int vertexCount, int vertexStride, int indexCount) override {
        return BeginInstancedIndexedVertices(vertexCount, vertexStride, indexCount, 1);
    }
    void EndIndexedVertices(int primitiveType) override {
        EndInstancedIndexedVertices(primitiveType);
    }
    bool BeginInstancedIndexedVertices(int vertexCount, int vertexStride, int indexCount,
                                       int instanceCount) override {
        if (!BeginVertices(vertexCount, vertexStride) || indexCount < 0) return false;
        auto c = _owner;
        c->_instanceCount = instanceCount;
        c->_dynamicIndexCount = indexCount;
        c->_dynamicIndexCursor =
            static_cast<uint16_t*>(c->_dynamicIndexBuffer->Lock(indexCount * 2, c->_dynamicIndexOffset));
        c->_dynamicIndexBase = c->_dynamicIndexCursor;
        return c->_dynamicIndexCursor != nullptr;
    }
    void EndInstancedIndexedVertices(int primitiveType) override {
        (void)primitiveType;
        auto c = _owner;
        c->_trianglesSubmitted += (c->_dynamicIndexCount / 3) * c->_instanceCount;
        c->_verticesSubmitted += c->_instanceCount * c->_dynamicVertexCount;
        c->_drawsSubmitted += 1;
        c->_objectsSubmitted += c->_instanceCount;
        c->_dynamicIndexCursor = nullptr;
        c->_dynamicIndexBuffer->Unlock();
        c->_dynamicVertexCursor = nullptr;
        c->_dynamicVertexBuffer->Unlock();
    }

private:
    uint64_t _lastFinishNs = 0;
};

// ---- the device ----------------------------------------------------------------------------------
class DeviceData final : public ::Video::DeviceData {
public:
    explicit DeviceData(::Video::Device* owner) : ::Video::DeviceData(owner) {}

    bool EnumerateInterfaces() override { return Enumerate(_owner, "Null"); }

    // The back buffer is the window's pixel size; the window is shown, and stays empty.
    bool CreateDevice() override {
        auto w = static_cast<SDL_Window*>(_owner->windowHandle);
        if (w == nullptr) return false;
        SDL_SyncWindow(w);
        SDL_GetWindowSizeInPixels(w, &_owner->backBufferWidth, &_owner->backBufferHeight);
        SDL_ShowWindow(w);
        _owner->settingsChanged = 0;
        std::fprintf(stderr, "[Null] device created %dx%d: nothing is drawn (src/render/null/README.md)\n",
                     _owner->backBufferWidth, _owner->backBufferHeight);
        return true;
    }
    void Shutdown() override {}
    void Slot4(bool loading) override { (void)loading; }
    float Slot5() override { return 0.0f; }
    bool Slot6() override { return false; }
    bool Slot7() override { return true; }
    // No cursor image: the image is not readable here (ImageBufferData::Read).
    void SetImageBuffer(::Video::ImageBuffer* imageBuffer, int hotX, int hotY) override {
        (void)imageBuffer;
        (void)hotX;
        (void)hotY;
    }

    ::Video::ContextData* CreateContextData(::Video::Context* owner) override { return new ContextData(owner); }
    ::Video::ImageBufferData* CreateImageBufferData(::Video::ImageBuffer* owner) override {
        return new ImageBufferData(owner);
    }
    ::Video::ConstantBufferData* CreateConstantBufferData(::Video::ConstantBuffer* owner) override {
        return new ConstantBufferData(owner);
    }
    ::Video::IndexBufferData* CreateIndexBufferData(::Video::IndexBuffer* owner) override {
        return new IndexBufferData(owner);
    }
    ::Video::VertexBufferData* CreateVertexBufferData(::Video::VertexBuffer* owner) override {
        return new VertexBufferData(owner);
    }
    ::Video::VertexLayoutData* CreateVertexLayoutData(::Video::VertexLayout* owner) override {
        return new VertexLayoutData(owner);
    }
    ::Video::VertexProgramData* CreateVertexProgramData(::Video::VertexProgram* owner) override {
        return new VertexProgramData(owner);
    }
    ::Video::PixelProgramData* CreatePixelProgramData(::Video::PixelProgram* owner) override {
        return new PixelProgramData(owner);
    }
    ::Video::RenderStateData* CreateRenderStateData(::Video::RenderState* owner) override {
        return new RenderStateData(owner);
    }
    ::Video::VideoProgramData* CreateVideoProgramData(::Video::VideoProgram* owner) override {
        return new VideoProgramData(owner);
    }
    ::Video::RenderBufferData* CreateRenderBufferData(::Video::RenderBuffer* owner) override {
        return new RenderBufferData(owner);
    }
};

}  // namespace

::Video::DeviceData* NewDeviceData(::Video::Device* device) {
    return new DeviceData(device);
}

// Metal's Enumerate (src/render/metal/backend.mm) with one adapter that has no multisampling.
bool Enumerate(::Video::Device* dev, const char* name) {
    using D = ::Video::Device;
    using A = System::MemoryAllocator;
    auto old = dev->interfaceData;
    int n = dev->interfaceCount;
    auto list = static_cast<D::GraphicsInterface*>(A::MemAlloc(sizeof(D::GraphicsInterface) * (n + 1), 4));
    for (int i = 0; i < n; ++i) {
        new (list + i) D::GraphicsInterface(old[i]);
        old[i].~GraphicsInterface();
    }
    A::MemFree(old);
    new (list + n) D::GraphicsInterface();
    auto& g = list[n];
    g.name.Set(name);
    g.adapterData = static_cast<D::Adapter*>(A::MemAlloc(sizeof(D::Adapter), 4));
    new (g.adapterData) D::Adapter();
    g.adapterCount = 1;
    g.adapterCapacity = 1;
    auto& a = *g.adapterData;
    a.name.Set("No GPU (null renderer)");
    a.dxgiAdapterIndex = 0;
    a.dxgiOutputIndex = 0;
    a.maxFilterLevel = 1;
    a.multisampleData = static_cast<uint8_t*>(A::MemAlloc(8, 4));
    std::memset(a.multisampleData, 0, 8);
    a.multisampleData[0] = 1;   // one sample per pixel
    a.multisampleCount = 8;
    a.multisampleCap = 8;
    D::RefreshRate rate{60, 1};
    int mw = 0;
    int mh = 0;
    int nw = 0;
    int nh = 0;
    Platform::Window::QueryScreenForModes(&mw, &mh, &nw, &nh);
    int32_t sizes[32][2];
    int count = Platform::Window::BuildResolutionList(mw, mh, nw, nh, sizes, 32);
    for (int i = 0; i < count; ++i) {
        D::DisplayMode mode{};
        mode.width = sizes[i][0];
        mode.height = sizes[i][1];
        a.FindOrAddMode(mode, rate);
    }
    dev->interfaceData = list;
    dev->interfaceCount = n + 1;
    dev->interfaceCapacity = n + 1;
    return true;
}

}  // namespace VideoNull
