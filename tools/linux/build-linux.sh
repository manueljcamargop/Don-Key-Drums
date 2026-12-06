#!/usr/bin/env bash
# Builds the Linux x86_64 VST3 + Standalone + dkd-test inside Docker and runs the engine tests.
# Output: dist/linux-x86_64/
# Usage: tools/linux/build-linux.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
IMAGE=donkeydrums-linux-build:22.04
NAME=dkd-linux-build-$$
OUT="$ROOT/dist/linux-x86_64"

docker build --platform linux/amd64 -t "$IMAGE" "$ROOT/tools/linux"

docker rm -f "$NAME" >/dev/null 2>&1 || true
docker create --platform linux/amd64 --name "$NAME" "$IMAGE" sleep infinity >/dev/null
trap 'docker rm -f "$NAME" >/dev/null 2>&1 || true' EXIT
docker start "$NAME" >/dev/null

# Copy sources (no build dirs, renders or kits) into the container.
COPYFILE_DISABLE=1 tar -C "$ROOT" --exclude='._*' --exclude='.DS_Store' --exclude='./build*' --exclude='./dist' --exclude='./test-renders' --exclude='./test-kit' --exclude='./.tools' \
    --exclude='./.git' -cf - . | docker exec -i "$NAME" tar -C /src -xf -

docker exec "$NAME" bash -lc '
  set -e
  cmake -S /src -B /src/build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build /src/build-linux --target DonKeyDrums_VST3 DonKeyDrums_Standalone dkd-test
  cd /src
  ./build-linux/dkd-test_artefacts/Release/dkd-test make-test-kit test-kit
  ./build-linux/dkd-test_artefacts/Release/dkd-test run-tests test-kit/test-kit.sfz --out test-renders
  mkdir -p ~/.local/share/don-key-drums/kits && cp -r test-kit ~/.local/share/don-key-drums/kits/TestKit
'

# pluginval (official Tracktion Linux build, downloaded to .tools/pluginval-linux) under a virtual display
PV="$ROOT/.tools/pluginval-linux/pluginval"
if [ -x "$PV" ]; then
  docker cp "$PV" "$NAME:/usr/local/bin/pluginval"
  docker exec "$NAME" bash -lc 'xvfb-run -a pluginval --strictness-level 10 --validate-in-process \
      "/src/build-linux/DonKeyDrums_artefacts/Release/VST3/Don - Key Drums.vst3"' | tail -3
else
  echo "pluginval not found in .tools/pluginval-linux (skipped)"
fi

rm -rf "$OUT"
mkdir -p "$OUT"
docker cp "$NAME:/src/build-linux/DonKeyDrums_artefacts/Release/VST3/Don - Key Drums.vst3" "$OUT/"
docker cp "$NAME:/src/build-linux/DonKeyDrums_artefacts/Release/Standalone/Don - Key Drums" "$OUT/Don - Key Drums (Standalone)"
docker cp "$NAME:/src/build-linux/dkd-test_artefacts/Release/dkd-test" "$OUT/"
echo "Linux build in $OUT"
