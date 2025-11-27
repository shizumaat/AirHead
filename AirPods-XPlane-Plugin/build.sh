#!/usr/bin/env bash
# build.sh — AirHead
# Drives CMake with correct settings, builds universal macOS plugin, and (optionally) installs into X-Plane.
set -euo pipefail

# -------- Config defaults (override via env or CLI flags) --------
: "${XPLANE_SDK_ROOT:?Set XPLANE_SDK_ROOT to your X-Plane SDK path}"  # required
: "${XPLANE_DIR:=}"            # optional (e.g. /Users/noah/X-Plane 12) to auto-install
GEN_DEFAULT="Ninja"            # will fall back if Ninja isn't available
BUILD_TYPE_DEFAULT="Release"
ARCHS_DEFAULT="arm64;x86_64"
MACOS_MIN_DEFAULT="12.0"

# -------- CLI parsing --------
GENERATOR=""
BUILD_TYPE="$BUILD_TYPE_DEFAULT"
CONFIG=""      # used if generator supports multi-config (Xcode)
CLEAN=0
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 8)"
INSTALL_AFTER=1

usage() {
  echo "Usage: $0 [--debug|--release] [--generator <Xcode|Ninja|Unix Makefiles>] [--clean] [--no-install] [--jobs N]"
  exit 1
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --debug)   BUILD_TYPE="Debug"; CONFIG="--config Debug"; shift ;;
    --release) BUILD_TYPE="Release"; CONFIG="--config Release"; shift ;;
    --generator) GENERATOR="$2"; shift 2 ;;
    --clean)   CLEAN=1; shift ;;
    --no-install) INSTALL_AFTER=0; shift ;;
    --jobs)    JOBS="$2"; shift 2 ;;
    -h|--help) usage ;;
    *) echo "Unknown arg: $1"; usage ;;
  esac
done

# -------- Pick a generator --------
if [[ -z "$GENERATOR" ]]; then
  if command -v ninja >/dev/null 2>&1; then
    GENERATOR="$GEN_DEFAULT"
  else
    GENERATOR="Unix Makefiles"
  fi
fi

echo "==> Generator: $GENERATOR"
echo "==> Build type: $BUILD_TYPE"
echo "==> SDK: $XPLANE_SDK_ROOT"
[[ -n "${XPLANE_DIR}" ]] && echo "==> Install to: $XPLANE_DIR" || echo "==> Install: (skipped)"

# -------- Prepare build dir --------
BUILD_DIR="build"
if [[ $CLEAN -eq 1 ]]; then
  echo "==> Cleaning ${BUILD_DIR}"
  rm -rf "$BUILD_DIR"
fi
mkdir -p "$BUILD_DIR"

# -------- CMake configure --------
CM_OPTS=(
  -S .
  -B "$BUILD_DIR"
  -G "$GENERATOR"
  -D CMAKE_CXX_STANDARD=20
  -D CMAKE_CXX_STANDARD_REQUIRED=ON
  -D CMAKE_OSX_ARCHITECTURES="${ARCHS_DEFAULT}"
  -D CMAKE_OSX_DEPLOYMENT_TARGET="${MACOS_MIN_DEFAULT}"
)

# If single-config generator (Ninja/Unix Makefiles), honor BUILD_TYPE at configure time
case "$GENERATOR" in
  "Ninja"|"Unix Makefiles")
    CM_OPTS+=(-D CMAKE_BUILD_TYPE="${BUILD_TYPE}")
    ;;
  *) ;; # Xcode/multi-config: set via --config at build time
esac

echo "==> Configuring"
cmake "${CM_OPTS[@]}"

# -------- Build --------
echo "==> Building"
if [[ "$GENERATOR" == "Ninja" || "$GENERATOR" == "Unix Makefiles" ]]; then
  cmake --build "$BUILD_DIR" -j "$JOBS"
else
  cmake --build "$BUILD_DIR" ${CONFIG}
fi

# -------- Locate artifact (SDK 3.0 layout) --------
OUT_DIR="${BUILD_DIR}/AirHead/mac_x64"
OUT_FILE="${OUT_DIR}/AirHead.xpl"

if [[ ! -f "$OUT_FILE" ]]; then
  echo "!! Build completed but plugin not found at ${OUT_FILE}"
  echo "   Check CMake output directories in CMakeLists.txt."
  exit 2
fi

# -------- Print info --------
echo "==> Built: ${OUT_FILE}"
/usr/bin/file "${OUT_FILE}" || true
lipo -archs "${OUT_FILE}" || true

# -------- Optional install to X-Plane --------
if [[ $INSTALL_AFTER -eq 1 && -n "${XPLANE_DIR}" ]]; then
  DST="${XPLANE_DIR}/Resources/plugins/AirHead/mac_x64"
  echo "==> Installing to ${DST}"
  mkdir -p "${DST}"
  cp -f "${OUT_FILE}" "${DST}/AirHead.xpl"
  # (Optional) also copy the helper if you package it in the build tree:
  if [[ -d "${OUT_DIR}/AirHead.app" ]]; then
    rsync -a --delete "${OUT_DIR}/AirHead.app" "${DST}/"
  fi
  # Clear quarantine (common when copying from downloads)
  xattr -dr com.apple.quarantine "${DST}" || true
  chmod 755 "${DST}/AirHead.xpl" || true
  echo "==> Install complete."
else
  echo "==> Skipping install; artifact is at ${OUT_FILE}"
fi