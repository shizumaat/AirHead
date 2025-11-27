
# AirPods Head Tracking for X-Plane (macOS)

This archive contains two projects:
1. **AirPods-XPlane-Plugin** — C++ plugin (CMake) for X-Plane 12 (universal: arm64 + x86_64).
2. **AirPods-Headpose-Helper-macOS** — Swift app that streams AirPods head pose over UDP.

## Quickstart

### 1) Build helper app
- Open the helper project in Xcode and build/run.
- Connect AirPods Pro/Max; ensure head tracking is enabled in macOS Settings.

### 2) Build plugin
```bash
export XPLANE_SDK_ROOT=/Users/you/SDKs/XPSDK
cd AirPods-XPlane-Plugin
./build.sh
```
This installs to `~/X-Plane 12/Resources/plugins/AirPodsHeadTracking/` as `mac.xpl`.

### 3) Use it
- Launch X-Plane → enable the plugin in Plugins menu.
- Press **⌥⇧R** to recenter.
- Tune gains later by adding a `config.ini` (optional enhancement).

Enjoy smooth, low-latency head tracking using your AirPods.
