
#pragma once
#include <cstdint>

struct PosePacketV1 {
  uint32_t magic;        // 'HED1' = 0x31444548
  uint32_t sizeBytes;    // sizeof(PosePacketV1) = 56
  uint64_t monotonicNs;  // CLOCK_MONOTONIC
  double   qw, qx, qy, qz; // unit quaternion
  double   wx, wy, wz;    // angular velocity (rad/s) optional
};

struct PosePacketV2 {
  uint32_t magic;        // 'HED2' = 0x32444548
  uint32_t sizeBytes;    // sizeof(PosePacketV2) = 104
  uint64_t monotonicNs;  // CLOCK_MONOTONIC
  double   qw, qx, qy, qz; // unit quaternion
  double   wx, wy, wz;    // angular velocity (rad/s)
  double   uax, uay, uaz;  // user acceleration (m/s²)
  double   gx, gy, gz;     // gravity vector (m/s²)
};
