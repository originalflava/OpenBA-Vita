# src/render/null — the renderer that draws nothing

NOT RETAIL. `BANISHED_RENDER_BACKEND=null`. A backend with no graphics API, for two jobs:

1. **The PS Vita's first build** (`docs/PORTING_VITA_DESIGN.md` §6.4, task V2-16). It is the Vita's
   default (`CMakeLists.txt`) until a GPU backend runs there: VkVita through the Vulkan backend first,
   native GXM later. It boots the whole game on the device (loading, the simulation, the UI, saving)
   with nothing on the screen, so memory, threads and the simulation's frame time can be measured
   before any rendering work.
2. **Building and booting without a GPU** on any host (Linux in CI or a container).

It is **not** a way to play: the window stays empty.

## What it does

| Part | Behaviour |
|---|---|
| Device | One interface "Null", one adapter, the platform's mode list; the back buffer is the window's pixel size |
| Vertex / index buffers | Their bytes are kept in memory: `Lock` hands out real memory (the engine writes dynamic vertices through it) and `Serialize` reads or writes the payload, so a stream stays in step |
| Images | Created, nothing kept; `Read` answers false (not readable), so no screenshot or cursor image |
| Programs, states, layouts | Created; binding does nothing |
| Draws, clears | Do nothing |
| `Finish` | Ends the frame and holds it to 1/30 s, as a vsynced present would |
| Every extension's render feature | "Not supported" through its interface header (`features_null.cpp`); the extension keeps the faithful path |

## Files

| File | What |
|---|---|
| `backend.cmake` | The backend contract (`src/render/common/README.md`): ready on every host, no link libraries |
| `render_backend_null.cpp` | `src/render/common/render_backend.h`, and the placeholder second slot |
| `device_null.cpp` | `Video::DeviceData` and the eleven companions (`src/engine/video/CompanionData.h`) |
| `features_null.cpp` | Every interface header's "not supported" body, the finish seam, the AO seam |
| `null_entry.h` | The device's two entry points, for `render_backend_null.cpp` |

One backend per exe: it is not part of the dual Windows build.
