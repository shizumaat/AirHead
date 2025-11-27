#pragma once

#include "udp_pose.h"
#include <cstddef>
#include <cstdint>

/**
 * @file Constants.h
 * @brief Centralized constants for AirHead plugin
 */

namespace AirHeadConstants {
    // Network configuration
    constexpr int DEFAULT_UDP_PORT = 49011;
    constexpr int SOCKET_RECEIVE_TIMEOUT_MS = 100;
    constexpr int SOCKET_RECEIVE_TIMEOUT_US = SOCKET_RECEIVE_TIMEOUT_MS * 1000;  // Convert ms to microseconds
    constexpr int PACKET_TIMEOUT_MS = 1000;  // Timeout for detecting stopped data stream
    constexpr int RECENTER_DELAY_MS = 1000;  // Delay before auto-recenter after streaming starts
    constexpr std::size_t MAX_PACKET_SIZE = sizeof(PosePacketV2) + 64;  // Largest packet + padding
    
    // Flight loop configuration
    constexpr float FLIGHT_LOOP_INTERVAL_SEC = 1.0f / 60.0f;  // ~60 Hz
    constexpr int DEBUG_LOG_INTERVAL_CALLS = 60;  // Log every 60th call (once per second)
    
    // Process management
    constexpr int HELPER_TERMINATE_TIMEOUT_MS = 3000;  // Wait 3 seconds for graceful shutdown
    constexpr int HELPER_TERMINATE_CHECK_INTERVAL_MS = 100;  // Check every 100ms
    constexpr int HELPER_TERMINATE_CHECK_INTERVAL_US = HELPER_TERMINATE_CHECK_INTERVAL_MS * 1000;  // Convert to microseconds
    constexpr int HELPER_TERMINATE_CHECK_ITERATIONS = HELPER_TERMINATE_TIMEOUT_MS / HELPER_TERMINATE_CHECK_INTERVAL_MS;
    constexpr std::uint64_t HELPER_PID_REUSE_THRESHOLD_MS = 86400000;  // 24 hours - PID reuse detection threshold
    
    // Thread management
    constexpr int THREAD_JOIN_TIMEOUT_MS = 2000;  // 2 seconds timeout for thread join
    
    // Quaternion validation
    constexpr double QUATERNION_NORM_EPSILON = 1e-8;  // Minimum norm for normalization check
    constexpr double QUATERNION_MIN_NORM = 0.9;
    constexpr double QUATERNION_MAX_NORM = 1.1;
    
    // String buffer sizes
    constexpr std::size_t DEBUG_MSG_BUFFER_SIZE = 512;
    constexpr std::size_t ERROR_MSG_BUFFER_SIZE = 256;
    constexpr std::size_t PATH_BUFFER_SIZE = 512;
    
    // Debug logging limits
    constexpr int MAX_DEBUG_PACKET_LOGS = 5;
    constexpr int MAX_DEBUG_MAGIC_LOGS = 3;
    constexpr int MAX_DEBUG_SIZE_LOGS = 3;
}

