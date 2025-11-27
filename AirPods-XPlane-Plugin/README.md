
# AirPods-XPlane-Plugin (macOS, Apple Silicon universal)

This is the X-Plane plugin that consumes AirPods head pose via UDP and drives the camera.

## Prereqs
- X-Plane SDK 3.0+ (set env var `XPLANE_SDK_ROOT` to its root)
- CMake 3.24+, Xcode 15+ (for compiler toolchain)
- **Helper app** running locally to stream head pose (see sibling package).

## Build & Install
```bash
export XPLANE_SDK_ROOT=/Users/you/SDKs/XPSDK
cd AirPods-XPlane-Plugin
./build.sh
```
The script installs the plugin bundle to `~/X-Plane 12/Resources/plugins/AirPodsHeadTracking/` as `mac.xpl`.

Start X-Plane → Plugins → AirPods Head Tracking → enable. Press ⌥⇧R to recenter.
