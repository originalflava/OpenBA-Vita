# tools/vita/vkvita_patches — OpenBA's changes to VkVita

NOT RETAIL. `third_party/vkvita` is the pinned upstream submodule (DrDecki/VkVita, GPL-3.0-or-later,
`THIRD_PARTY_NOTICES.md`). OpenBA's changes to it live here as patches against that commit, and
`src/render/vulkan/backend.cmake` applies them, in name order, to the submodule's working tree at
configure time. A patch that already reverses cleanly is skipped; one that does neither stops the
configure. Moving the submodule pin means refreshing every patch here.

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
