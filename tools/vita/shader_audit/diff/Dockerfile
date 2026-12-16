# tools/vita/shader_audit/diff/Dockerfile -- the V1-2b pixel comparison's environment (diff/README.md)
# lavapipe (Mesa's CPU Vulkan driver), glslang (HLSL front end), spirv-cross (reflection), the Vulkan
# loader headers, a C compiler and Python. Nothing from the game is in the image: the data is mounted.
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
        mesa-vulkan-drivers libvulkan-dev glslang-tools spirv-cross spirv-tools \
        gcc g++ make python3 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
ENV VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
