# tools/vita/v1_measure/Dockerfile -- V1-4's environment (README.md here): the Linux Vulkan build of
# OpenBA run headless on lavapipe under Xvfb, to read the backend's memory / draw counters. The counts do
# not depend on the GPU's speed. CI's Linux packages (.github/workflows/ci.yml), plus the runtime pieces.
# Nothing from the game is in the image: the player's data is mounted.
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ cmake ninja-build git python3 ca-certificates \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev \
        libwayland-dev libxkbcommon-dev libegl-dev libdecor-0-dev libasound2-dev libpulse-dev \
        mesa-vulkan-drivers libvulkan1 xvfb xauth bc \
    && rm -rf /var/lib/apt/lists/*
ENV VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
