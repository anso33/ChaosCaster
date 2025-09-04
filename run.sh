#!/bin/bash

PRESET_NAME=$1

if [ -z "$PRESET_NAME" ]; then
  echo "[ERROR] 프리셋 이름을 인자로 입력해 주세요."
  exit 1
fi

# remove output file
BUILD_DIR="build/$PRESET_NAME"

if [ -d "$BUILD_DIR" ]; then
  echo "[INFO] Removing old build directory: $BUILD_DIR"
  rm -rf "$BUILD_DIR"
else
  echo "[INFO] No existing build directory to remove."
fi

# build ChasosCaster
echo "[INFO] Running cmake workflow preset: $PRESET_NAME"
cmake --workflow --preset="$PRESET_NAME"

# execute ChasosCaster
echo "[INFO] Execute ChasosCaster!!!!!!!!!!!!!!!!!!!"
"$BUILD_DIR"/ChaosCaster


