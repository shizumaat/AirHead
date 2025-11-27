#include "NPLHeadTrackingManager.h"
#include "NPLLogger.h"
#include "udp_pose.h"
#include "Constants.h"
#include "XPLMPlugin.h"
#include <XPLMDataAccess.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>
#include <XPLMMenus.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <array>
#include <cmath>
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <cerrno>
#include <chrono>
#include <future>

NPLHeadTrackingManager::NPLHeadTrackingManager()
    // Configuration properties (public - declared first in header)
    : m_yawSensitivityGain(1.25)      // Backup: 1.25
    , m_pitchSensitivityGain(1.60)    // Backup: 1.60 (increased from 1.00)
    , m_rollSensitivityGain(0.30)     // Backup: 0.30 (decreased from 0.60)
    , m_translationSensitivityGain(0.5)  // Reserved for future spatial awareness
    , m_deadZoneDegrees(0.50)         // Backup: 0.50
    , m_sensitivity(0.51)             // Default sensitivity
    , m_filterMinimumCutoff(1.00)     // Backup: 1.00
    , m_filterBeta(0.02)              // Backup: 0.02 (increased from 0.007)
    , m_responseCurveK(6.7)           // Backup: 6.7
    , m_responseCurveP(2.0)           // Backup: 2.0
    , m_responseCurveReferenceDegrees(60.0)  // Backup: 60.0
    , m_maximumYawDegrees(160.0)      // Backup: 160.0
    , m_maximumPitchDegrees(90.0)     // Backup: 90.0
    , m_maximumRollDegrees(60.0)      // Backup: 60.0
    , m_shouldInvertYawAxis(true)     // Backup: true (AirPods frame tends to be opposite)
    , m_shouldInvertPitchAxis(true)   // Backup: true (nod down → view down)
    , m_shouldInvertRollAxis(false)   // Backup: false (roll is usually fine)
    , m_shouldInitializeCenterFromFirstPacket(true)  // Backup: true
    , m_udpPort(AirHeadConstants::DEFAULT_UDP_PORT)
    , m_portEditBuffer(std::to_string(AirHeadConstants::DEFAULT_UDP_PORT))
    , m_isPortEditing(false)
    
    // Network and threading (private - declared after private: keyword)
    , m_isNetworkThreadRunning(false)
    , m_networkReceiveThread()
    , m_socketFileDescriptor(-1)
    , m_totalPacketCount(0)
    , m_isStreamingData(false)
    , m_lastPacketTime(0)
    , m_streamingStartTime(0)
    , m_lastPacketTimestampNs(0)
    
    // Head tracking data
    , m_isHeadTrackingEnabled(false)  // Start disabled until AirPods data is available
    , m_userWantsHeadTracking(false)  // User preference, starts disabled
    , m_quaternionMutex()
    , m_currentQuaternion(1.0, 0.0, 0.0, 0.0)  // Identity quaternion
    , m_currentYaw(0.0)
    , m_currentPitch(0.0)
    , m_currentRoll(0.0)
    
    // Translation data (spatial head movement)
    , m_currentTranslationX(0.0)
    , m_currentTranslationY(0.0)
    , m_currentTranslationZ(0.0)
    , m_userAccelerationX(0.0)
    , m_userAccelerationY(0.0)
    , m_userAccelerationZ(0.0)
    , m_gravityX(0.0)
    , m_gravityY(0.0)
    , m_gravityZ(0.0)
    , m_isRecenterQuaternionValid(false)
    , m_recenterQuaternion{1.0, 0.0, 0.0, 0.0}
    , m_lastYawFiltered(0.0)
    , m_lastPitchFiltered(0.0)
    , m_lastRollFiltered(0.0)
    , m_yawFilter(1.0/120.0, 1.00, 0.020, 1.0)    // Backup per-axis tuning
    , m_pitchFilter(1.0/120.0, 1.60, 0.018, 1.0)  // Backup: pitch snappier
    , m_rollFilter(1.0/120.0, 0.80, 0.030, 1.0)   // Backup: roll steadier
    
    // X-Plane integration
    , m_headYawDataRef(nullptr)
    , m_headPitchDataRef(nullptr)
    , m_headRollDataRef(nullptr)
    , m_isExternalViewDataRef(nullptr)
    , m_recenterCommandReference(nullptr)
    , m_defaultViewCommandReference(nullptr)
    
    // View switching detection
    , m_wasInExternalView(false)
    
    // Helper application
    , m_helperProcessId(-1)
    , m_helperProcessStartTime(0)
    , m_helperApplicationPath()
    , m_shouldAutoLaunchHelper(true)
{
    // All member variables initialized in initialization list above
}

NPLHeadTrackingManager::~NPLHeadTrackingManager() {
    Cleanup();
}

bool NPLHeadTrackingManager::Initialize() {
    // Load configuration
    LoadConfig();
    
    // Find X-Plane datarefs
    m_headYawDataRef = XPLMFindDataRef("sim/graphics/view/pilots_head_psi");
    m_headPitchDataRef = XPLMFindDataRef("sim/graphics/view/pilots_head_the");
    m_headRollDataRef = XPLMFindDataRef("sim/graphics/view/pilots_head_phi");
    m_isExternalViewDataRef = XPLMFindDataRef("sim/graphics/view/view_is_external");
    
    // Check for missing critical datarefs
    bool hasErrors = false;
    if (!m_headYawDataRef) {
        NPLLogger::Error("Could not find head yaw dataref");
        hasErrors = true;
    }
    if (!m_headPitchDataRef) {
        NPLLogger::Error("Could not find head pitch dataref");
        hasErrors = true;
    }
    if (!m_headRollDataRef) {
        NPLLogger::Error("Could not find head roll dataref");
        hasErrors = true;
    }
    if (!m_isExternalViewDataRef) {
        NPLLogger::Warn("Could not find external view dataref");
    }
    
    if (hasErrors) {
        NPLLogger::Error("Missing critical head view datarefs");
        return false;
    }
    
    // Create recenter command
    m_recenterCommandReference = XPLMCreateCommand("airhead/recenter", "Recenter AirHead");
    XPLMRegisterCommandHandler(m_recenterCommandReference, [](XPLMCommandRef, XPLMCommandPhase ph, void* refcon)->int{
        if (ph == 1) { // xplm_CommandBegin = 1
            NPLHeadTrackingManager* manager = static_cast<NPLHeadTrackingManager*>(refcon);
            if (manager) {
                manager->Recenter();
            }
        }
        return 0;
    }, 1, this);
    
    // Find default view command
    m_defaultViewCommandReference = XPLMFindCommand("sim/view/default_view");
    if (!m_defaultViewCommandReference) {
        NPLLogger::Warn("Could not find sim/view/default_view command");
    }
    
    // Register flight loop callback
    XPLMRegisterFlightLoopCallback(FlightLoopCallback, AirHeadConstants::FLIGHT_LOOP_INTERVAL_SEC, this);
    
    // Launch helper application if auto-launch is enabled and not already running
    if (m_shouldAutoLaunchHelper && !IsHelperApplicationRunning()) {
        if (LaunchHelperApplication()) {
            NPLLogger::Info("Helper application launched successfully");
        } else {
            NPLLogger::Error("Failed to launch helper application");
        }
    } else if (m_shouldAutoLaunchHelper && IsHelperApplicationRunning()) {
        NPLLogger::Info("Helper application already running, skipping launch");
    }
    
    NPLLogger::Info("Head tracking manager initialized");
    return true;
}

void NPLHeadTrackingManager::UpdateFilterParameters(double minCutoff, double beta) {
    // Update filter parameters with per-axis biasing (from backup)
    const double yawCut = minCutoff * 1.00, yawBeta = beta * 1.00;
    const double pitCut = minCutoff * 1.60, pitBeta = beta * 0.90;
    const double rolCut = minCutoff * 0.80, rolBeta = beta * 1.30;

    m_yawFilter = OneEuroFilter(1.0/120.0, yawCut, yawBeta, 1.0);
    m_pitchFilter = OneEuroFilter(1.0/120.0, pitCut, pitBeta, 1.0);
    m_rollFilter = OneEuroFilter(1.0/120.0, rolCut, rolBeta, 1.0);
}

void NPLHeadTrackingManager::Cleanup() {
    // Stop network receiving
    StopNetworkReceiving();
    
    // Unregister flight loop callback
    XPLMUnregisterFlightLoopCallback(FlightLoopCallback, this);
    
    // Clean up command
    if (m_recenterCommandReference) {
        // Note: XPLMDestroyCommand may not be available in all SDK versions
        // For now, just set to nullptr
        m_recenterCommandReference = nullptr;
    }
    
    // Kill helper application
    KillHelperApplication();
    
    NPLLogger::Info("Head tracking manager cleaned up");
}

void NPLHeadTrackingManager::Start() {
    StartNetworkReceiving();
    
    // Auto-launch helper if enabled and not already running
    if (m_shouldAutoLaunchHelper && !IsHelperApplicationRunning()) {
        if (LaunchHelperApplication()) {
            NPLLogger::Info("Helper application launched on Start()");
        } else {
            NPLLogger::Warn("Helper auto-launch failed in Start()");
        }
    }
    
    // Don't recenter immediately on startup - wait for actual data streaming
    // This prevents interfering with X-Plane's initialization sequence.
    // Recentering will happen automatically when data streaming starts (with delay).
    NPLLogger::Info("Startup complete - waiting for head tracking data before recentering");
}

void NPLHeadTrackingManager::Stop() {
    StopNetworkReceiving();
}

void NPLHeadTrackingManager::Recenter() {
    m_isRecenterQuaternionValid.store(true, std::memory_order_release);
    
    // Get current quaternion atomically
    double w, x, y, z;
    GetCurrentQuaternion(w, x, y, z);
    
    // Normalize quaternion
    double norm = sqrt(w*w + x*x + y*y + z*z);
    if (norm > 1e-8) {
        w /= norm;
        x /= norm;
        y /= norm;
        z /= norm;
    }
    
    m_recenterQuaternion[0] = w;
    m_recenterQuaternion[1] = x;
    m_recenterQuaternion[2] = y;
    m_recenterQuaternion[3] = z;
    
    // Reset filters to prevent drift accumulation
    m_yawFilter.reset(0.0);
    m_pitchFilter.reset(0.0);
    m_rollFilter.reset(0.0);
    
    NPLLogger::Info("Manual recenter");
}

void NPLHeadTrackingManager::SaveConfig() {
    std::string configPath = GetConfigFilePath();
    
    // Ensure directory exists
    std::filesystem::path configDir = std::filesystem::path(configPath).parent_path();
    std::filesystem::create_directories(configDir);
    
    std::ofstream configFile(configPath);
    if (configFile.is_open()) {
        configFile << "# AirHead Plugin Settings\n";
        configFile << "# Generated automatically - do not edit manually\n\n";
        configFile << "tracking_enabled=" << (m_userWantsHeadTracking ? "1" : "0") << "\n";
        configFile << "yaw_gain=" << m_yawSensitivityGain << "\n";
        configFile << "pitch_gain=" << m_pitchSensitivityGain << "\n";
        configFile << "roll_gain=" << m_rollSensitivityGain << "\n";
        configFile << "dead_zone=" << m_deadZoneDegrees << "\n";
        
        // Save the stored sensitivity value
        configFile << "sensitivity=" << m_sensitivity << "\n";
        
        configFile << "curve_k=" << m_responseCurveK << "\n";
        configFile << "curve_p=" << m_responseCurveP << "\n";
        configFile << "curve_ref=" << m_responseCurveReferenceDegrees << "\n";
        configFile << "max_yaw=" << m_maximumYawDegrees << "\n";
        configFile << "max_pitch=" << m_maximumPitchDegrees << "\n";
        configFile << "max_roll=" << m_maximumRollDegrees << "\n";
        configFile << "invert_yaw=" << (m_shouldInvertYawAxis ? "1" : "0") << "\n";
        configFile << "invert_pitch=" << (m_shouldInvertPitchAxis ? "1" : "0") << "\n";
        configFile << "invert_roll=" << (m_shouldInvertRollAxis ? "1" : "0") << "\n";
        configFile << "init_from_first_packet=" << (m_shouldInitializeCenterFromFirstPacket ? "1" : "0") << "\n";
        configFile << "udp_port=" << m_udpPort << "\n";
        configFile << "auto_launch=" << (m_shouldAutoLaunchHelper ? "1" : "0") << "\n";
        
        configFile.close();
        NPLLogger::Info("Configuration saved");
    } else {
        NPLLogger::Error("Could not save configuration");
    }
}

void NPLHeadTrackingManager::LoadConfig() {
    std::string configPath = GetConfigFilePath();
    std::ifstream configFile(configPath);
    
    if (!configFile.is_open()) {
        NPLLogger::Warn("Configuration not found; writing defaults");
        SaveConfig(); // Create default config
        return;
    }
    
    std::string line;
    while (std::getline(configFile, line)) {
        if (line.empty() || line[0] == '[' || line[0] == '#') continue;
        
        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) continue;
        
        std::string key = line.substr(0, eqPos);
        std::string value = line.substr(eqPos + 1);
        
        // Trim whitespace
        key.erase(0, key.find_first_not_of(" \t"));
        key.erase(key.find_last_not_of(" \t") + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t") + 1);
        
        if (key == "tracking_enabled") {
            m_userWantsHeadTracking = (value == "1");
        }
        else if (key == "yaw_gain") {
            m_yawSensitivityGain = ParseDouble(value, 1.25, 0.0, 10.0);
        }
        else if (key == "pitch_gain") {
            m_pitchSensitivityGain = ParseDouble(value, 1.60, 0.0, 10.0);
        }
        else if (key == "roll_gain") {
            m_rollSensitivityGain = ParseDouble(value, 0.30, 0.0, 10.0);
        }
        else if (key == "dead_zone") {
            m_deadZoneDegrees = ParseDouble(value, 0.50, 0.0, 10.0);
        }
        else if (key == "sensitivity") {
            // Store sensitivity value and convert to filter parameters
            // Sensitivity range: 0.0-2.0
            m_sensitivity = ParseDouble(value, 0.51, 0.0, 2.0);
            // Convert sensitivity (0.0-2.0) to filter parameters
            // Extremely dramatic range: 0.0 = extremely smooth, 2.0 = very responsive
            double sens = m_sensitivity;
            if (sens <= 0.0) {
                // Extremely smooth - extremely low cutoff and beta
                m_filterMinimumCutoff = 0.0005;  // 10x lower than before - very damped
                m_filterBeta = 0.0001;           // 10x lower than before - very stable
            } else if (sens <= 1.0) {
                // Linear interpolation from extremely smooth to balanced
                double t = sens;
                m_filterMinimumCutoff = 0.0005 + t * 0.4995;  // 0.0005 to 0.5
                m_filterBeta = 0.0001 + t * 0.2499;           // 0.0001 to 0.25
            } else {
                // Linear interpolation from balanced to very responsive
                double t = sens - 1.0;
                m_filterMinimumCutoff = 0.5 + t * 4.5;      // 0.5 to 5.0
                m_filterBeta = 0.25 + t * 0.75;             // 0.25 to 1.0
            }
        }
        else if (key == "curve_k") {
            m_responseCurveK = ParseDouble(value, 6.7, 0.0, 100.0);
        }
        else if (key == "curve_p") {
            m_responseCurveP = ParseDouble(value, 2.0, 0.1, 10.0);
        }
        else if (key == "curve_ref") {
            m_responseCurveReferenceDegrees = ParseDouble(value, 60.0, 0.0, 180.0);
        }
        else if (key == "max_yaw") {
            m_maximumYawDegrees = ParseDouble(value, 160.0, 0.0, 360.0);
        }
        else if (key == "max_pitch") {
            m_maximumPitchDegrees = ParseDouble(value, 90.0, 0.0, 180.0);
        }
        else if (key == "max_roll") {
            m_maximumRollDegrees = ParseDouble(value, 60.0, 0.0, 180.0);
        }
        else if (key == "invert_yaw") {
            m_shouldInvertYawAxis = (value == "1");
        }
        else if (key == "invert_pitch") {
            m_shouldInvertPitchAxis = (value == "1");
        }
        else if (key == "invert_roll") {
            m_shouldInvertRollAxis = (value == "1");
        }
        else if (key == "init_from_first_packet") {
            m_shouldInitializeCenterFromFirstPacket = (value == "1");
        }
        else if (key == "udp_port") {
            // Parse as double first, then convert to int with bounds checking
            double portValue = ParseDouble(value, static_cast<double>(AirHeadConstants::DEFAULT_UDP_PORT), 1024.0, 65535.0);
            int portInt = static_cast<int>(portValue);
            if (portInt >= 1024 && portInt <= 65535) {
                m_udpPort = portInt;
                m_portEditBuffer = std::to_string(portInt);
            } else {
                NPLLogger::Warn("UDP port " + std::to_string(portInt) + " out of valid range (1024-65535), using default: " + std::to_string(AirHeadConstants::DEFAULT_UDP_PORT));
                m_udpPort = AirHeadConstants::DEFAULT_UDP_PORT;
                m_portEditBuffer = std::to_string(AirHeadConstants::DEFAULT_UDP_PORT);
            }
        }
        else if (key == "auto_launch") {
            m_shouldAutoLaunchHelper = (value == "1");
        }
    }
    
    configFile.close();
    NPLLogger::Info("Configuration loaded");
}

void NPLHeadTrackingManager::GetCurrentHeadPosition(double& yaw, double& pitch, double& roll) const {
    // Get current quaternion atomically
    double w, x, y, z;
    GetCurrentQuaternion(w, x, y, z);
    
    // Convert to Euler angles using helper function
    QuaternionToEuler(w, x, y, z, yaw, pitch, roll);
}

void NPLHeadTrackingManager::NetworkReceiveLoop() {
    // Use buffer large enough for largest packet type + padding
    std::array<unsigned char, AirHeadConstants::MAX_PACKET_SIZE> buffer;
    struct sockaddr_in clientAddr;
    socklen_t clientAddrLen = sizeof(clientAddr);
    
    while (m_isNetworkThreadRunning.load(std::memory_order_relaxed)) {
        ssize_t bytesReceived = recvfrom(m_socketFileDescriptor, buffer.data(), buffer.size(), 0,
                                       (struct sockaddr*)&clientAddr, &clientAddrLen);
        
        if (bytesReceived > 0) {
            m_totalPacketCount.fetch_add(1, std::memory_order_relaxed);
            
            // Update last packet time for timeout detection
            auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            m_lastPacketTime.store(now, std::memory_order_relaxed);
            
            // Parse binary quaternion data (PosePacketV1 or V2 format)
            if (bytesReceived >= static_cast<ssize_t>(sizeof(PosePacketV1))) {
                const PosePacketV1* packetV1 = reinterpret_cast<const PosePacketV1*>(buffer.data());
                
                // Check for V2 packet first (HED2 = 0x32444548)
                if (bytesReceived >= static_cast<ssize_t>(sizeof(PosePacketV2)) && packetV1->magic == 0x32444548) {
                    const PosePacketV2* packet = reinterpret_cast<const PosePacketV2*>(buffer.data());
                    ProcessPosePacketV2(packet, now);
                }
                // Check for V1 packet (HED1 = 0x31444548)
                else if (packetV1->magic == 0x31444548) {
                    double w = packetV1->qw;
                    double x = packetV1->qx;
                    double y = packetV1->qy;
                    double z = packetV1->qz;
                    
                    // Map AirPods coordinate system to X-Plane coordinate system
                    double mappedW, mappedX, mappedY, mappedZ;
                    MapAirPodsToXPlane(w, x, y, z, mappedW, mappedX, mappedY, mappedZ);
                    // Set quaternion atomically to prevent race conditions
                    SetCurrentQuaternion(mappedW, mappedX, mappedY, mappedZ);
                    
                    // Check if streaming just started (after processing valid data)
                    bool wasStreaming = m_isStreamingData.load(std::memory_order_acquire);
                    if (!wasStreaming) {
                        m_isStreamingData.store(true, std::memory_order_release);
                        // Enable head tracking if user wants it
                        if (m_userWantsHeadTracking.load(std::memory_order_acquire)) {
                            m_isHeadTrackingEnabled.store(true, std::memory_order_release);
                            m_streamingStartTime.store(now, std::memory_order_relaxed);  // Only set for recenter if user wants tracking
                            NPLLogger::Info("Data streaming started - head tracking enabled, will recenter in 1 second");
                        } else {
                            NPLLogger::Info("Data streaming started - head tracking disabled by user preference, no recenter");
                        }
                    }
                    
                    // Debug: Log first few packets (thread-safe with atomic counter)
                    static std::atomic<int> packetDebugCount{0};
                    int count = packetDebugCount.fetch_add(1, std::memory_order_relaxed);
                    if (count < AirHeadConstants::MAX_DEBUG_PACKET_LOGS) {
                        char debugMsg[AirHeadConstants::DEBUG_MSG_BUFFER_SIZE];
                        int written = snprintf(debugMsg, sizeof(debugMsg), 
                                             "Packet %d: w=%.3f, x=%.3f, y=%.3f, z=%.3f, recenterValid=%d, shouldInitFromFirst=%d",
                                             count + 1, w, x, y, z, 
                                             static_cast<int>(m_isRecenterQuaternionValid.load(std::memory_order_relaxed)),
                                             static_cast<int>(m_shouldInitializeCenterFromFirstPacket));
                        if (written > 0 && static_cast<size_t>(written) < sizeof(debugMsg)) {
                            NPLLogger::Debug(debugMsg);
                        }
                    }
                    
                    // Initialize center from first packet if enabled
                    if (m_shouldInitializeCenterFromFirstPacket && !m_isRecenterQuaternionValid.load(std::memory_order_acquire)) {
                        // Normalize quaternion before storing as recenter
                        double norm = sqrt(w*w + x*x + y*y + z*z);
                        if (norm > AirHeadConstants::QUATERNION_NORM_EPSILON) {
                            w /= norm;
                            x /= norm;
                            y /= norm;
                            z /= norm;
                        }
                        
                        m_recenterQuaternion[0] = w;
                        m_recenterQuaternion[1] = x;
                        m_recenterQuaternion[2] = y;
                        m_recenterQuaternion[3] = z;
                        m_isRecenterQuaternionValid.store(true, std::memory_order_release);
                        NPLLogger::Info("Auto-recentered from first packet");
                    }
                } else {
                    // Debug: Log magic number mismatch (thread-safe)
                    static std::atomic<int> magicFailCount{0};
                    int count = magicFailCount.fetch_add(1, std::memory_order_relaxed);
                    if (count < AirHeadConstants::MAX_DEBUG_MAGIC_LOGS) {
                        char debugMsg[AirHeadConstants::DEBUG_MSG_BUFFER_SIZE];
                        int written = snprintf(debugMsg, sizeof(debugMsg), 
                                             "Invalid magic number: 0x%08X (expected 0x31444548)", 
                                             packetV1->magic);
                        if (written > 0 && static_cast<size_t>(written) < sizeof(debugMsg)) {
                            NPLLogger::Debug(debugMsg);
                        }
                    }
                }
            } else {
                // Debug: Log packet size mismatch (thread-safe)
                static std::atomic<int> sizeFailCount{0};
                int count = sizeFailCount.fetch_add(1, std::memory_order_relaxed);
                if (count < AirHeadConstants::MAX_DEBUG_SIZE_LOGS) {
                    char debugMsg[AirHeadConstants::DEBUG_MSG_BUFFER_SIZE];
                    int written = snprintf(debugMsg, sizeof(debugMsg), 
                                         "Packet too small: %zd bytes (expected %zu)", 
                                         bytesReceived, sizeof(PosePacketV1));
                    if (written > 0 && static_cast<size_t>(written) < sizeof(debugMsg)) {
                        NPLLogger::Debug(debugMsg);
                    }
                }
            }
        } else if (bytesReceived < 0) {
            if (!m_isNetworkThreadRunning.load(std::memory_order_acquire)) {
                break;
            }

            int err = errno;
            if (err == EAGAIN || err == EWOULDBLOCK) {
                continue;
            }

            // Unexpected error; log and continue to avoid tight loop
            char errorMsg[256];
            snprintf(errorMsg, sizeof(errorMsg), "[AirHead] recvfrom error: %d\n", err);
            NPLLogger::Warn(errorMsg);
        }
    }
}

void NPLHeadTrackingManager::StartNetworkReceiving() {
    if (m_isNetworkThreadRunning.load(std::memory_order_acquire)) {
        return; // Already running
    }
    
    // Create UDP socket
    int socketFd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socketFd < 0) {
        NPLLogger::Error("Could not create UDP socket");
        return;
    }
    
    // Bind to port
    struct sockaddr_in serverAddr = {};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(m_udpPort);
    
    if (bind(socketFd, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        NPLLogger::Error("Could not bind UDP socket to port");
        close(socketFd);
        return;
    }

    // Set a receive timeout so the thread can exit promptly when stopping
    struct timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = AirHeadConstants::SOCKET_RECEIVE_TIMEOUT_US;
    if (setsockopt(socketFd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
        NPLLogger::Warn("Failed to set socket timeout; thread shutdown may lag");
        close(socketFd);
        return;
    }
    
    // All setup succeeded, store socket and start thread
    m_socketFileDescriptor = socketFd;
    m_isNetworkThreadRunning.store(true, std::memory_order_release);
    m_networkReceiveThread = std::thread(&NPLHeadTrackingManager::NetworkReceiveLoop, this);
    
    NPLLogger::Info("Network receiving started on port " + std::to_string(m_udpPort));
}

void NPLHeadTrackingManager::StopNetworkReceiving() {
    if (!m_isNetworkThreadRunning.load(std::memory_order_acquire)) {
        return; // Not running
    }
    
    m_isNetworkThreadRunning.store(false, std::memory_order_release);
    
    if (m_socketFileDescriptor >= 0) {
        close(m_socketFileDescriptor);
        m_socketFileDescriptor = -1;
    }

    if (m_networkReceiveThread.joinable()) {
        // Use a future to implement timeout-safe join
        // The network thread should exit quickly once the socket is closed
        // and m_isNetworkThreadRunning is false (socket timeout is 100ms)
        auto joinFuture = std::async(std::launch::async, [this]() {
            m_networkReceiveThread.join();
        });
        
        // Wait for join with timeout
        auto status = joinFuture.wait_for(std::chrono::milliseconds(AirHeadConstants::THREAD_JOIN_TIMEOUT_MS));
        if (status == std::future_status::timeout) {
            NPLLogger::Warn("Network thread did not exit within timeout, detaching (thread will exit when socket closes)");
            // Thread should exit on its own when socket is closed and timeout occurs
            // Detaching is safe here since we've already closed the socket
            m_networkReceiveThread.detach();
        } else {
            // Thread joined successfully
            joinFuture.get();  // Retrieve result (void)
        }
    }
    
    NPLLogger::Info("Network receiving stopped");
}

void NPLHeadTrackingManager::RestartNetwork() {
    StopNetworkReceiving();
    StartNetworkReceiving();
}

float NPLHeadTrackingManager::FlightLoopCallback(float elapsedSinceLastCall, [[maybe_unused]] float elapsedTimeSinceLastFlightLoop, [[maybe_unused]] int counter, void* refcon) {
    NPLHeadTrackingManager* manager = static_cast<NPLHeadTrackingManager*>(refcon);
    if (!manager) return 1.0f;
    
    // Update filter delta time to prevent drift
    double dt = static_cast<double>(elapsedSinceLastCall);
    if (dt > 0.0 && dt < 1.0) { // Sanity check for reasonable dt values
        manager->m_yawFilter.setDt(dt);
        manager->m_pitchFilter.setDt(dt);
        manager->m_rollFilter.setDt(dt);
    }
    
    // Check for streaming timeout
    if (manager->m_isStreamingData.load(std::memory_order_acquire)) {
        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        uint64_t lastPacketTime = manager->m_lastPacketTime.load(std::memory_order_relaxed);
        uint64_t streamingStartTime = manager->m_streamingStartTime.load(std::memory_order_relaxed);
        
        // Check for delayed recenter after streaming starts
        if (streamingStartTime > 0 && now - streamingStartTime > AirHeadConstants::RECENTER_DELAY_MS) {
            manager->m_streamingStartTime.store(0, std::memory_order_relaxed); // Reset to prevent repeated recenters
            NPLLogger::Info("Delayed recenter after streaming start");
            manager->RecenterHeadTracking();
        }
        
        if (now - lastPacketTime > AirHeadConstants::PACKET_TIMEOUT_MS) { // Packet timeout
            NPLLogger::Info("Data streaming stopped - resetting to default view and disabling head tracking");
            // Reset to default view using X-Plane command
            manager->ResetToDefaultView();
            // Then disable streaming and head tracking
            manager->m_isStreamingData.store(false, std::memory_order_release);
            manager->m_streamingStartTime.store(0, std::memory_order_relaxed);
            manager->m_isHeadTrackingEnabled.store(false, std::memory_order_release);
            NPLLogger::Info("Head tracking disabled after view reset");
        }
    }
    
    // Debug: Log periodically (thread-safe)
    static std::atomic<int> debugCounter{0};
    int count = debugCounter.fetch_add(1, std::memory_order_relaxed);
    if (count >= AirHeadConstants::DEBUG_LOG_INTERVAL_CALLS) {
        debugCounter.store(0, std::memory_order_relaxed);
        char debugMsg[AirHeadConstants::DEBUG_MSG_BUFFER_SIZE];
        int written = snprintf(debugMsg, sizeof(debugMsg), 
                             "Flight loop: userWants=%d, hasData=%d, enabled=%d, recenterValid=%d, packets=%llu",
                             manager->m_userWantsHeadTracking.load(std::memory_order_relaxed),
                             manager->m_isStreamingData.load(std::memory_order_relaxed),
                             manager->m_isHeadTrackingEnabled.load(std::memory_order_relaxed),
                             static_cast<int>(manager->m_isRecenterQuaternionValid.load(std::memory_order_relaxed)),
                             static_cast<unsigned long long>(manager->m_totalPacketCount.load(std::memory_order_relaxed)));
        if (written > 0 && static_cast<size_t>(written) < sizeof(debugMsg)) {
            NPLLogger::Debug(debugMsg);
        }
    }
    
        // Check if we're in external view - disable head tracking if so
        bool isExternalView = false;
        if (manager->m_isExternalViewDataRef) {
            isExternalView = XPLMGetDatai(manager->m_isExternalViewDataRef) != 0;
        }
        
        // Check for view switching: external -> internal (auto-recenter)
        if (manager->m_wasInExternalView && !isExternalView) {
            // Switched from external to internal view - auto-recenter
            NPLLogger::Info("Switched from external to internal view - auto-recentering");
            manager->RecenterHeadTracking();
        }
        manager->m_wasInExternalView = isExternalView;
        
        // Apply head tracking if user wants it, we have data, recenter quaternion is valid, and not in external view
        if (manager->m_userWantsHeadTracking.load(std::memory_order_acquire) && 
            manager->m_isStreamingData.load(std::memory_order_acquire) && 
            manager->m_isRecenterQuaternionValid.load(std::memory_order_acquire) && 
            !isExternalView) {
        // Get current quaternion atomically
        double w, x, y, z;
        manager->GetCurrentQuaternion(w, x, y, z);
        
        // Normalize quaternion to prevent drift
        double norm = sqrt(w*w + x*x + y*y + z*z);
        if (norm > 1e-8) {
            w /= norm;
            x /= norm;
            y /= norm;
            z /= norm;
        }
        
        // Apply recenter quaternion (inverse rotation)
        // m_recenterQuaternion is stored as [w, x, y, z]
        double rw = manager->m_recenterQuaternion[0];
        double rx = manager->m_recenterQuaternion[1];
        double ry = manager->m_recenterQuaternion[2];
        double rz = manager->m_recenterQuaternion[3];
        
        // Calculate inverse quaternion
        double inv_w = rw;
        double inv_x = -rx;
        double inv_y = -ry;
        double inv_z = -rz;
        
        // Multiply quaternions: adjusted = inverse_recenter * current
        double adj_w = inv_w * w - inv_x * x - inv_y * y - inv_z * z;
        double adj_x = inv_w * x + inv_x * w + inv_y * z - inv_z * y;
        double adj_y = inv_w * y - inv_x * z + inv_y * w + inv_z * x;
        double adj_z = inv_w * z + inv_x * y - inv_y * x + inv_z * w;
        
        // Convert to Euler angles (yaw, pitch, roll) - standard aerospace convention
        // Roll (x-axis rotation)
        double sinr_cosp = 2 * (adj_w * adj_x + adj_y * adj_z);
        double cosr_cosp = 1 - 2 * (adj_x * adj_x + adj_y * adj_y);
        double roll = atan2(sinr_cosp, cosr_cosp);
        
        // Pitch (y-axis rotation)
        double sinp = 2 * (adj_w * adj_y - adj_z * adj_x);
        double pitch = (abs(sinp) >= 1) ? copysign(NPLHeadTrackingManager::PI / 2, sinp) : asin(sinp);
        
        // Yaw (z-axis rotation)
        double siny_cosp = 2 * (adj_w * adj_z + adj_x * adj_y);
        double cosy_cosp = 1 - 2 * (adj_y * adj_y + adj_z * adj_z);
        double yaw = atan2(siny_cosp, cosy_cosp);
        
        // Convert to degrees
        yaw = NPLHeadTrackingManager::RadToDeg(yaw);
        pitch = NPLHeadTrackingManager::RadToDeg(pitch);
        roll = NPLHeadTrackingManager::RadToDeg(roll);
        
        // Apply gains
        yaw *= manager->m_yawSensitivityGain;
        pitch *= manager->m_pitchSensitivityGain;
        roll *= manager->m_rollSensitivityGain;
        
        // Apply One Euro filtering to reduce noise and drift
        yaw = manager->m_yawFilter.filter(yaw);
        pitch = manager->m_pitchFilter.filter(pitch);
        roll = manager->m_rollFilter.filter(roll);
        
        // Apply dead zone
        if (fabs(yaw) < manager->m_deadZoneDegrees) yaw = 0.0;
        if (fabs(pitch) < manager->m_deadZoneDegrees) pitch = 0.0;
        if (fabs(roll) < manager->m_deadZoneDegrees) roll = 0.0;
        
        // Apply response curve
        yaw = manager->ApplyCurve(yaw, manager->m_responseCurveK, manager->m_responseCurveP, 
                                 manager->m_responseCurveReferenceDegrees, manager->m_maximumYawDegrees);
        pitch = manager->ApplyCurve(pitch, manager->m_responseCurveK, manager->m_responseCurveP, 
                                   manager->m_responseCurveReferenceDegrees, manager->m_maximumPitchDegrees);
        roll = manager->ApplyCurve(roll, manager->m_responseCurveK, manager->m_responseCurveP, 
                                  manager->m_responseCurveReferenceDegrees, manager->m_maximumRollDegrees);
        
        // Apply axis inversions
        if (manager->m_shouldInvertYawAxis) yaw = -yaw;
        if (manager->m_shouldInvertPitchAxis) pitch = -pitch;
        if (manager->m_shouldInvertRollAxis) roll = -roll;
        
        // Note: ApplyCurve already clamps to maximum values, so no additional clamping needed
        
        // Set X-Plane datarefs
        if (manager->m_headYawDataRef) {
            XPLMSetDataf(manager->m_headYawDataRef, static_cast<float>(yaw));
        }
        if (manager->m_headPitchDataRef) {
            XPLMSetDataf(manager->m_headPitchDataRef, static_cast<float>(pitch));
        }
        if (manager->m_headRollDataRef) {
            XPLMSetDataf(manager->m_headRollDataRef, static_cast<float>(roll));
        }
        
        // Store current angles for status display
        manager->m_currentYaw.store(yaw, std::memory_order_relaxed);
        manager->m_currentPitch.store(pitch, std::memory_order_relaxed);
        manager->m_currentRoll.store(roll, std::memory_order_relaxed);
    }
    
        return AirHeadConstants::FLIGHT_LOOP_INTERVAL_SEC;
}

std::string NPLHeadTrackingManager::GetPluginFolder() const {
    char pluginPath[512];
    XPLMGetPluginInfo(XPLMGetMyID(), nullptr, pluginPath, nullptr, nullptr);
    
    // Convert macOS colon-separated path to Unix path
    std::string path(pluginPath);
    std::replace(path.begin(), path.end(), ':', '/');
    
    // Remove "Macintosh HD" prefix if present (with or without leading slash)
    if (path.substr(0, 13) == "/Macintosh HD") {
        path = path.substr(13);
    } else if (path.substr(0, 12) == "Macintosh HD") {
        path = path.substr(12);
    }
    
    // Find the last slash and remove everything after it
    size_t lastSlash = path.find_last_of('/');
    if (lastSlash != std::string::npos) {
        path = path.substr(0, lastSlash);
    }
    
    return path;
}

std::string NPLHeadTrackingManager::AutoFindHelperBundle() const {
    std::string pluginFolder = GetPluginFolder();
    
    char debugMsg[512];
        snprintf(debugMsg, sizeof(debugMsg), "Plugin folder: %s", pluginFolder.c_str());
        NPLLogger::Debug(debugMsg);
    
    // Try multiple possible paths
    std::vector<std::string> possiblePaths = {
        pluginFolder + "/AirHead.app/Contents/MacOS/AirHead",
        pluginFolder + "/AirHead.app",
        pluginFolder + "/AirHead",
        "/Users/noah/X-Plane 12/Resources/plugins/AirHead/mac_x64/AirHead.app/Contents/MacOS/AirHead"
    };
    
    for (const auto& path : possiblePaths) {
        snprintf(debugMsg, sizeof(debugMsg), "Checking helper path: %s", path.c_str());
        NPLLogger::Debug(debugMsg);
        
        if (std::filesystem::exists(path)) {
            snprintf(debugMsg, sizeof(debugMsg), "Helper app found at: %s", path.c_str());
            NPLLogger::Info(debugMsg);
            return path;
        }
    }
    
        NPLLogger::Warn("Helper app not found in any expected location");
    return "";
}

bool NPLHeadTrackingManager::LaunchHelperApplication() {
    std::string executablePath = AutoFindHelperBundle();
    if (executablePath.empty()) {
        NPLLogger::Error("Helper app binary not found");
        return false;
    }
    
    // Launch the helper application using posix_spawnp
    char* args[] = {const_cast<char*>(executablePath.c_str()), nullptr};
    char* env[] = {nullptr};
    
    int result = posix_spawnp(&m_helperProcessId, executablePath.c_str(), nullptr, nullptr, args, env);
    if (result != 0) {
        char errorMsg[256];
        snprintf(errorMsg, sizeof(errorMsg), "Failed to launch helper app: %s (error %d)", executablePath.c_str(), result);
        NPLLogger::Error(errorMsg);
        m_helperProcessId = -1;
        m_helperProcessStartTime = 0;
        return false;
    }
    
    // Store process start time to detect PID reuse
    m_helperProcessStartTime = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    
    char successMsg[256];
    snprintf(successMsg, sizeof(successMsg), "Helper app launched successfully: %s (PID: %d)", executablePath.c_str(), m_helperProcessId);
    NPLLogger::Info(successMsg);
    return true;
}

void NPLHeadTrackingManager::KillHelperApplication() {
    if (m_helperProcessId > 0) {
        // First try graceful termination with SIGTERM
        if (kill(m_helperProcessId, SIGTERM) == 0) {
        NPLLogger::Debug("Sent SIGTERM to helper app");
            
            // Wait up to timeout for graceful shutdown
            for (int i = 0; i < AirHeadConstants::HELPER_TERMINATE_CHECK_ITERATIONS; i++) {
                int status;
                pid_t result = waitpid(m_helperProcessId, &status, WNOHANG);
                if (result == m_helperProcessId) {
                    NPLLogger::Info("Helper app terminated gracefully");
                    m_helperProcessId = -1;
                    m_helperProcessStartTime = 0;
                    return;
                }
                usleep(AirHeadConstants::HELPER_TERMINATE_CHECK_INTERVAL_US);
            }
            
            // If still running, force kill with SIGKILL
            if (kill(m_helperProcessId, SIGKILL) == 0) {
                NPLLogger::Warn("Force killed helper app with SIGKILL");
            }
        }
        m_helperProcessId = -1;
        m_helperProcessStartTime = 0;
    }
}

bool NPLHeadTrackingManager::IsHelperApplicationRunning() const {
    if (m_helperProcessId <= 0 || m_helperProcessStartTime == 0) {
        return false;
    }
    
    // Check if the process is still running
    int status;
    pid_t result = waitpid(m_helperProcessId, &status, WNOHANG);
    
    if (result == 0) {
        // Process is still running - verify it hasn't been too long (PID could be reused)
        // On most systems, PID reuse is rare within reasonable timeframes, so this is a basic check
        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        // If process has been running for too long, be cautious (unlikely but possible PID reuse)
        if (now - m_helperProcessStartTime > AirHeadConstants::HELPER_PID_REUSE_THRESHOLD_MS) {
            NPLLogger::Warn("Helper process has been running for over 24 hours, PID may have been reused");
            return false;
        }
        return true;
    } else if (result == m_helperProcessId) {
        // Process has terminated - clear tracking
        const_cast<NPLHeadTrackingManager*>(this)->m_helperProcessId = -1;
        const_cast<NPLHeadTrackingManager*>(this)->m_helperProcessStartTime = 0;
        return false;
    } else {
        // Error checking process status (process doesn't exist or error)
        return false;
    }
}

double NPLHeadTrackingManager::ApplyCurve(double value, double k, double p, double ref, double max) const {
    // Use the working backup formula: a * (1 + k * (|a|/ref)^p), clamped
    double magnitude = std::abs(value);
    double scale = (ref > 1e-6) ? std::pow(magnitude / ref, p) : 0.0;
    double output = value * (1.0 + k * scale);
    
    // Clamp to maximum values
    if (output > max) output = max;
    if (output < -max) output = -max;
    return output;
}

void NPLHeadTrackingManager::RecenterHeadTracking() {
    // Get current quaternion atomically
    double w, x, y, z;
    GetCurrentQuaternion(w, x, y, z);
    
    // Normalize quaternion
    double norm = sqrt(w*w + x*x + y*y + z*z);
    if (norm > 1e-8) {
        w /= norm;
        x /= norm;
        y /= norm;
        z /= norm;
    }
    
    m_recenterQuaternion[0] = w;
    m_recenterQuaternion[1] = x;
    m_recenterQuaternion[2] = y;
    m_recenterQuaternion[3] = z;
    
    // Reset filters to prevent drift accumulation
    m_yawFilter.reset(0.0);
    m_pitchFilter.reset(0.0);
    m_rollFilter.reset(0.0);
    
    m_isRecenterQuaternionValid.store(true, std::memory_order_release);
    
    // Immediately set the view to current position (effectively recenters it)
    if (m_headYawDataRef && m_headPitchDataRef && m_headRollDataRef) {
        // Convert current quaternion to Euler angles for immediate recenter
        double yaw, pitch, roll;
        QuaternionToEuler(w, x, y, z, yaw, pitch, roll);
        
        // Apply sensitivity gains
        yaw *= m_yawSensitivityGain;
        pitch *= m_pitchSensitivityGain;
        roll *= m_rollSensitivityGain;
        
        // Apply axis inversions
        if (m_shouldInvertYawAxis) yaw = -yaw;
        if (m_shouldInvertPitchAxis) pitch = -pitch;
        if (m_shouldInvertRollAxis) roll = -roll;
        
        // Set the view immediately
        XPLMSetDataf(m_headYawDataRef, yaw);
        XPLMSetDataf(m_headPitchDataRef, pitch);
        XPLMSetDataf(m_headRollDataRef, roll);
        
        NPLLogger::Info("Head tracking recentered and view set immediately");
    } else {
        NPLLogger::Info("Head tracking recentered");
    }
}

void NPLHeadTrackingManager::ResetToDefaultView() {
    if (m_defaultViewCommandReference) {
        NPLLogger::Info("Resetting to default view using X-Plane command");
        XPLMCommandOnce(m_defaultViewCommandReference);
    } else {
        NPLLogger::Warn("Default view command not available, using manual recenter");
        RecenterHeadTracking();
    }
}

void NPLHeadTrackingManager::ProcessPosePacketV2(const PosePacketV2* packet, uint64_t timestamp) {
    double w = packet->qw;
    double x = packet->qx;
    double y = packet->qy;
    double z = packet->qz;
    
    // Map AirPods coordinate system to X-Plane coordinate system
    double mappedW, mappedX, mappedY, mappedZ;
    MapAirPodsToXPlane(w, x, y, z, mappedW, mappedX, mappedY, mappedZ);
    // Set quaternion atomically to prevent race conditions
    SetCurrentQuaternion(mappedW, mappedX, mappedY, mappedZ);
    
    // Store translation data
    m_userAccelerationX.store(packet->uax);
    m_userAccelerationY.store(packet->uay);
    m_userAccelerationZ.store(packet->uaz);
    m_gravityX.store(packet->gx);
    m_gravityY.store(packet->gy);
    m_gravityZ.store(packet->gz);
    
    // Check if streaming just started (after processing valid data)
    bool wasStreaming = m_isStreamingData.load(std::memory_order_acquire);
    if (!wasStreaming) {
        m_isStreamingData.store(true, std::memory_order_release);
        // Enable head tracking if user wants it
        if (m_userWantsHeadTracking.load(std::memory_order_acquire)) {
            m_isHeadTrackingEnabled.store(true, std::memory_order_release);
            m_streamingStartTime.store(timestamp, std::memory_order_relaxed);  // Only set for recenter if user wants tracking
            NPLLogger::Info("Data streaming started (V2) - head tracking enabled, will recenter in " + 
                          std::to_string(AirHeadConstants::RECENTER_DELAY_MS / 1000) + " second");
        } else {
            NPLLogger::Info("Data streaming started (V2) - head tracking disabled by user preference, no recenter");
        }
    }
    
    // Debug: Log first few packets (thread-safe)
    static std::atomic<int> packetDebugCount{0};
    int count = packetDebugCount.fetch_add(1, std::memory_order_relaxed);
    if (count < AirHeadConstants::MAX_DEBUG_PACKET_LOGS) {
        char debugMsg[AirHeadConstants::DEBUG_MSG_BUFFER_SIZE];
        int written = snprintf(debugMsg, sizeof(debugMsg), 
                             "V2 Packet: q=(w:%.3f x:%.3f y:%.3f z:%.3f) ua=(x:%.3f y:%.3f z:%.3f) g=(x:%.3f y:%.3f z:%.3f)",
                             w, x, y, z, packet->uax, packet->uay, packet->uaz, packet->gx, packet->gy, packet->gz);
        if (written > 0 && static_cast<size_t>(written) < sizeof(debugMsg)) {
            NPLLogger::Debug(debugMsg);
        }
    }
}

std::string NPLHeadTrackingManager::GetConfigFilePath() const {
    char preferencesPath[512];
    XPLMGetPrefsPath(preferencesPath);
    
    std::filesystem::path prefsPath(preferencesPath);
    std::filesystem::path prefsDir = prefsPath.parent_path();
    if (prefsDir.empty()) {
        prefsDir = "Output/preferences";
    }

    std::filesystem::create_directories(prefsDir);
    return (prefsDir / "AirHead.prf").string();
}

double NPLHeadTrackingManager::ApplyResponseCurve(double angle, double maxAbsDeg) const {
    double absAngle = std::abs(angle);
    if (absAngle < m_deadZoneDegrees) {
        return 0.0;
    }
    
    double out = angle * (1.0 + m_responseCurveK * std::pow(absAngle / m_responseCurveReferenceDegrees, m_responseCurveP));
    
    if (out < -maxAbsDeg) out = -maxAbsDeg;
    if (out > maxAbsDeg) out = maxAbsDeg;
    
    return out;
}

// Settings accessor methods
void NPLHeadTrackingManager::SetYawSensitivityGain(double gain) {
    m_yawSensitivityGain = gain;
}

void NPLHeadTrackingManager::SetPitchSensitivityGain(double gain) {
    m_pitchSensitivityGain = gain;
}

void NPLHeadTrackingManager::SetRollSensitivityGain(double gain) {
    m_rollSensitivityGain = gain;
}

void NPLHeadTrackingManager::SetInvertYawAxis(bool invert) {
    m_shouldInvertYawAxis = invert;
}

void NPLHeadTrackingManager::SetInvertPitchAxis(bool invert) {
    m_shouldInvertPitchAxis = invert;
}

void NPLHeadTrackingManager::SetInvertRollAxis(bool invert) {
    m_shouldInvertRollAxis = invert;
}

void NPLHeadTrackingManager::SetFilterMinimumCutoff(double cutoff) {
    m_filterMinimumCutoff = cutoff;
    // Update filter parameters with per-axis tuning
    UpdateFilterParameters(m_filterMinimumCutoff, m_filterBeta);
    NPLLogger::Info("Filter cutoff updated to: " + std::to_string(m_filterMinimumCutoff));
}

void NPLHeadTrackingManager::SetFilterBeta(double beta) {
    m_filterBeta = beta;
    // Update filter parameters with per-axis tuning
    UpdateFilterParameters(m_filterMinimumCutoff, m_filterBeta);
    NPLLogger::Info("Filter beta updated to: " + std::to_string(m_filterBeta));
}

void NPLHeadTrackingManager::SetDeadZoneDegrees(double degrees) {
    m_deadZoneDegrees = degrees;
    NPLLogger::Info("Dead zone updated to: " + std::to_string(m_deadZoneDegrees) + " degrees");
}

void NPLHeadTrackingManager::SetResponseCurveK(double k) {
    m_responseCurveK = k;
}

void NPLHeadTrackingManager::SetResponseCurveP(double p) {
    m_responseCurveP = p;
}

void NPLHeadTrackingManager::SetResponseCurveReferenceDegrees(double degrees) {
    m_responseCurveReferenceDegrees = degrees;
}

void NPLHeadTrackingManager::SetMaximumYawDegrees(double degrees) {
    m_maximumYawDegrees = degrees;
}

void NPLHeadTrackingManager::SetMaximumPitchDegrees(double degrees) {
    m_maximumPitchDegrees = degrees;
}

void NPLHeadTrackingManager::SetMaximumRollDegrees(double degrees) {
    m_maximumRollDegrees = degrees;
}

void NPLHeadTrackingManager::SetInitializeCenterFromFirstPacket(bool init) {
    m_shouldInitializeCenterFromFirstPacket = init;
}

void NPLHeadTrackingManager::GetCurrentQuaternion(double& w, double& x, double& y, double& z) const {
    std::lock_guard<std::mutex> lock(m_quaternionMutex);
    w = m_currentQuaternion.w;
    x = m_currentQuaternion.x;
    y = m_currentQuaternion.y;
    z = m_currentQuaternion.z;
}

void NPLHeadTrackingManager::SetCurrentQuaternion(double w, double x, double y, double z) {
    std::lock_guard<std::mutex> lock(m_quaternionMutex);
    m_currentQuaternion.w = w;
    m_currentQuaternion.x = x;
    m_currentQuaternion.y = y;
    m_currentQuaternion.z = z;
}

void NPLHeadTrackingManager::MapAirPodsToXPlane(double airpodsW, double airpodsX, double airpodsY, double airpodsZ,
                                                 double& outW, double& outX, double& outY, double& outZ) {
    // Map AirPods coordinate system to X-Plane coordinate system
    // AirPods: x=pitch, y=roll, z=yaw
    // X-Plane: x=roll, y=pitch, z=yaw
    // Swap x and y components to map AirPods axes correctly
    // Invert z component (yaw) at low level for natural behavior
    outW = airpodsW;
    outX = airpodsY;  // AirPods y -> X-Plane x (roll)
    outY = airpodsX;  // AirPods x -> X-Plane y (pitch)
    outZ = -airpodsZ; // AirPods z -> X-Plane z (yaw) - inverted
}

void NPLHeadTrackingManager::QuaternionToEuler(double w, double x, double y, double z,
                                                double& yaw, double& pitch, double& roll) {
    // Normalize quaternion to prevent drift
    double norm = sqrt(w*w + x*x + y*y + z*z);
    if (norm > AirHeadConstants::QUATERNION_NORM_EPSILON) {
        w /= norm;
        x /= norm;
        y /= norm;
        z /= norm;
    }
    
    // Convert to Euler angles (yaw, pitch, roll) - standard aerospace convention
    // Roll (x-axis rotation)
    double sinr_cosp = 2 * (w * x + y * z);
    double cosr_cosp = 1 - 2 * (x * x + y * y);
    roll = std::atan2(sinr_cosp, cosr_cosp);
    
    // Pitch (y-axis rotation)
    double sinp = 2 * (w * y - z * x);
    if (std::abs(sinp) >= 1) {
        pitch = std::copysign(PI / 2, sinp); // use 90 degrees if out of range
    } else {
        pitch = std::asin(sinp);
    }
    
    // Yaw (z-axis rotation)
    double siny_cosp = 2 * (w * z + x * y);
    double cosy_cosp = 1 - 2 * (y * y + z * z);
    yaw = std::atan2(siny_cosp, cosy_cosp);
    
    // Convert to degrees
    yaw = RadToDeg(yaw);
    pitch = RadToDeg(pitch);
    roll = RadToDeg(roll);
}

double NPLHeadTrackingManager::ParseDouble(const std::string& value, double defaultValue, double minValue, double maxValue) {
    if (value.empty()) {
        return defaultValue;
    }
    
    try {
        size_t pos = 0;
        double result = std::stod(value, &pos);
        
        // Check if entire string was consumed
        if (pos != value.length()) {
            NPLLogger::Warn("Invalid number format in config: '" + value + "', using default: " + std::to_string(defaultValue));
            return defaultValue;
        }
        
        // Check for NaN or Inf
        if (!std::isfinite(result)) {
            NPLLogger::Warn("Non-finite number in config: '" + value + "', using default: " + std::to_string(defaultValue));
            return defaultValue;
        }
        
        // Apply bounds checking if specified
        if (std::isfinite(minValue) && result < minValue) {
            NPLLogger::Warn("Value below minimum: " + value + " < " + std::to_string(minValue) + ", clamping to minimum");
            result = minValue;
        }
        if (std::isfinite(maxValue) && result > maxValue) {
            NPLLogger::Warn("Value above maximum: " + value + " > " + std::to_string(maxValue) + ", clamping to maximum");
            result = maxValue;
        }
        
        return result;
    } catch (const std::exception& e) {
        NPLLogger::Warn("Failed to parse config value '" + value + "': " + e.what() + ", using default: " + std::to_string(defaultValue));
        return defaultValue;
    }
}

