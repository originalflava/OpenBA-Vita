# tools/vita/vkvita_patches — OpenBA's changes to VkVita

NOT RETAIL. `third_party/vkvita` is the pinned upstream submodule (DrDecki/VkVita, GPL-3.0-or-later,
`THIRD_PARTY_NOTICES.md`). OpenBA's changes to it live here as patches against that commit, and
`src/render/vulkan/backend.cmake` applies them, in name order, to the submodule's working tree at
configure time. The newest patch that reverses cleanly and all before it are taken as applied; one after
it that does not apply stops the configure. Moving the submodule pin means refreshing every patch here.

Make a patch: edit the file in `third_party/vkvita`, then
`git -C third_party/vkvita diff > tools/vita/vkvita_patches/NNNN-name.patch` (one change a file;
the diff of the whole tree only while it holds that one change).

| Patch | What |
|---|---|
| `0001-instance-uniforms.patch` | An instanced draw feeds its default uniforms for the first instance only (VkVita loops one GXM draw per instance and re-fed them every time, ~300 µs each in the town: docs/VITA_LIMITS.md); a capped `uniform shape` log per pipeline in profile builds |
| `0002-native-instancing.patch` | An instanced draw is one `sceGxmDrawInstanced` (index wrap = the draw's index count), its instance-rate streams fetched by `SCE_GXM_INDEX_SOURCE_INSTANCE_*`. VkVita drew one `sceGxmDraw` per instance, where the shaders' `INSTANCE` input is 0: every instance of a batch read transform 0. Line strips keep the loop |
| `0003-vertex-ring.patch` | GXM's vertex ring at 4 MB, not the 2 MB default: every draw reserves its default uniform buffers there, and a frame that outruns the ring makes the CPU wait for the GPU |
| `0004-no-barrier-drain.patch` | A pipeline barrier no longer calls `sceGxmFinish` mid-submit (scenes run in order on one context; GPU copies sync on the image's sync object; CPU-run copies, clears and blits wait for themselves), and a GPU image copy waits only when its destination may still have a scene writing it (new `VkvImage::writeSerial`). Without this the CPU and GPU never overlapped: `gpuwait` was 44 of a 79 ms frame |
| `0005-wait-sites.patch` | Every full GPU wait (`vkv_device_wait_gpu`, now a macro over `vkv_device_wait_gpu_at`) is counted by its call site, and each profile interval prints `profile gpu waits by site (interval): <file>:<line> <count>x <ms>` (most time first). The nodrain run still waited ~50 ms a frame inside the submit with the barrier drain gone |
| `0006-empty-submit-fence.patch` | The fence of a submit with no command buffers signals when the GPU has finished everything submitted before it (the last scene's notification). It signalled at once, so OpenBA's per-frame fence never waited, the CPU ran ahead, and the frame copy met an image still being read: a full drain of ~134 ms, 81-95 times in 300 frames |
| `0007-gpu-time.patch` | Profile builds: `profile gpu time a frame: vertex=.. fragment=.. busy=..`, three times an interval. Each scene also notifies when its vertices are done; a thread reads the notifications every 250 us for 8 frames (new file `src/vkv_gpu_time.c`) |
| `0008-copy-sync.patch` | A copy the CPU runs into a buffer or a sampled texture waits for the GPU only while a scene handed over earlier still reads it (new `VkvBuffer::useSerial`, `VkvImage::readSerial`). It waited for the whole GPU every time: up to 29 stops in 300 frames of the round1 run, for new meshes and textures nothing had drawn yet |
| `0009-scene-time.patch` | Profile builds: `profile gpu time by scene, ms a frame`: 0007's samples split by the scene's place in its frame, with its size and draws |
| `0010-swizzle-order.patch` | GXM's swizzled layout has y in the even bits; VkVita stored x there, so every compressed texture had its 4x4 blocks mirrored across the diagonal (buildings, trees) and every cube face its texels |
| `0011-target-upload-sync.patch` | A CPU copy into an image that was once a render target waits for the GPU only while a scene handed over earlier still reads or writes it, or a transfer to it is pending (new `VkvImage::transferWait`, `VkDevice_T::gpuWaits`). It waited for the whole GPU every time: the game's minimap picture, up to 7 stops and 102 ms in 300 frames of the round4 run. Depth and swap chain images still wait |
| `0012-parameter-buffer-memory.patch` | Config `parameter_buffer_lpddr=1`: GXM's parameter buffer in main memory instead of video memory (`SCE_GXM_INITIALIZE_FLAG_PB_LPDDR`); the start log says its size and place |
| `0013-gpu-time-by-scene.patch` | Profile builds: 0009's scenes are told apart by their size and which one of that size they are, not by their place in the frame. A frame without the reflection counted the town as the reflection |
| `0014-half-fragments.patch` | Config `halfFragments` (`half_fragments=1` in vkvita.txt): fragment programs keep colours in `half`, texture coordinates and what they are made from in `float`; a program the compiler refuses is compiled again in `float` |
| `0015-gpu-times-api.patch` | `vkvGetGpuTimes`: 0007's newest vertex and fragment time a frame, for the program (`ext.scene_scale_auto`) |
| `0016-depth-bias-slope.patch` | GXM's slope factor is an int and VkVita cast Vulkan's float to it: the ground decals' -0.041 became 0, leaving one depth step between a building's ground and the terrain under it (snow flickering through in dashes). A slope with a fraction rounds away from zero and also moves the depth by `depth_bias_steps` (vkvita.txt, default 64) 24-bit steps through the viewport's float offset. How GXM scales its int factor is not documented: not measured on a Vita yet |
| `0017-shader-options.patch` | Config `shaderFast`, `shaderFastMath`: Cg at `-O3` and with fast maths. Each set of compiler options has its own place in the shader cache |
| `0018-split-coords.patch` | Config `splitCoords`: a texture coordinate packed in a varying's `.zw` gets a varying of its own, in copies of the vertex and the pixel module made for the pair, while slots are free. GXM fetches ahead only for a coordinate the pixel program does not touch |
| `0019-draw-cache.patch` | Config `drawCache`: a draw sets only the programs, state, textures and vertex streams that differ from what the context was last told; neighbouring constants are one copy |
| `0020-late-frees.patch` | Config `lateFrees`: a destroyed framebuffer or pipeline the GPU still uses is freed after its last scene. It waited for the whole GPU |
| `0021-spare-memory.patch` | Config `spareMemoryKb`: that much of the physically contiguous main memory as a third heap, for buffers only. Full is an ordinary answer: the program asks for another type |
| `0022-display-core.patch` | Config `displayCore`: the core GXM's display queue thread runs on |
| `0023-main-scene-time.patch` | `vkvGetGpuTimes` also gives the fragment time of the kind of scene with the most draws, the main view |
