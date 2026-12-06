# Build environment for the Linux x86_64 VST3 of Don - Key Drums.
# Ubuntu 22.04 (glibc 2.35) keeps the binary compatible with most current distributions.
FROM --platform=linux/amd64 ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential g++ cmake ninja-build pkg-config git ca-certificates \
        libasound2-dev libfreetype-dev libfontconfig1-dev \
        libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
        libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev libjack-jackd2-dev \
        xvfb xauth \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
