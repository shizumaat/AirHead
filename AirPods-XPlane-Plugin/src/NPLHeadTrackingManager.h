#pragma once

#include "one_euro_filter.h"
#include "udp_pose.h"
#include "Constants.h"

#include <XPLMDataAccess.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>
#include <XPLMMenus.h>
#include <XPLMPlugin.h>
#include <atomic>
#include <thread>
#include <mutex>
#include <string>
#include <memory>
#include <cmath>
#include <chrono>
#include <limits>
#include <stdexcept>

// Forward declarations
typedef void* XPLMCommandRef;
typedef int XPLMCommandPhase;

extern "C" {
    XPLMCommandRef XPLMCreateCommand(const char* name, const char* description);
    void XPLMRegisterCommandHandler(XPLMCommandRef command, int (*handler)(XPLMCommandRef, XPLMCommandPhase, void*), int before, void* refcon);
}



/**
 * @brief Manages all head tracking functionality
 * 
 * This class handles network communication, data processing, filtering,
 * and X-Plane integration for head tracking.
 */
class NPLHeadTrackingManager {
public:
    /**
     * @brief Constructor
     */
    NPLHeadTrackingManager();
    
    /**
     * @brief Destructor
     */
    ~NPLHeadTrackingManager();
    
    /**
     * @brief Initialize the head tracking system
     * @return True if initialization was successful
     */
    bool Initialize();
    
    /**
     * @brief Clean up resources
     */
    void Cleanup();
    
    /**
     * @brief Start head tracking
     */
    void Start();
    
    /**
     * @brief Stop head tracking
     */
    void Stop();
    
    /**
     * @brief Check if head tracking is enabled
     * @return True if enabled
     */
    bool IsEnabled() const { 
        return m_isHeadTrackingEnabled.load(std::memory_order_acquire) && 
               m_userWantsHeadTracking.load(std::memory_order_acquire); 
    }
    bool GetUserPreference() const { return m_userWantsHeadTracking.load(std::memory_order_acquire); }
    
    /**
     * @brief Set head tracking enabled state
     * @param enabled True to enable, false to disable
     */
    void SetEnabled(bool enabled) { m_userWantsHeadTracking.store(enabled, std::memory_order_release); }
    
    // Additional accessors for settings window
    uint64_t GetTotalPacketCount() const { return m_totalPacketCount.load(std::memory_order_relaxed); }
    bool IsStreamingData() const { return m_isStreamingData.load(std::memory_order_acquire); }
    double GetCurrentYaw() const { return m_currentYaw.load(std::memory_order_relaxed); }
    double GetCurrentPitch() const { return m_currentPitch.load(std::memory_order_relaxed); }
    double GetCurrentRoll() const { return m_currentRoll.load(std::memory_order_relaxed); }
    
    /**
     * @brief Recenter the head tracking
     */
    void Recenter();
    
    /**
     * @brief Save current configuration to file
     */
    void SaveConfig();
    
    /**
     * @brief Load configuration from file
     */
    void LoadConfig();
    
    /**
     * @brief Get current packet count
     * @return Number of packets received
     */
    uint64_t GetPacketCount() const { return m_totalPacketCount.load(std::memory_order_relaxed); }
    
    /**
     * @brief Get current head position (for debug display)
     * @param yaw Output yaw angle in degrees
     * @param pitch Output pitch angle in degrees
     * @param roll Output roll angle in degrees
     */
    void GetCurrentHeadPosition(double& yaw, double& pitch, double& roll) const;
    
    /**
     * @brief Check if recenter quaternion is valid
     * @return True if valid
     */
    bool IsRecenterQuaternionValid() const { return m_isRecenterQuaternionValid.load(std::memory_order_relaxed); }
    
    /**
     * @brief Update filter parameters
     * @param minCutoff Minimum cutoff frequency
     * @param beta Beta parameter
     */
    void UpdateFilterParameters(double minCutoff, double beta);
    
    // Configuration properties
    double m_yawSensitivityGain;
    double m_pitchSensitivityGain;
    double m_rollSensitivityGain;
    double m_translationSensitivityGain;  // Translation sensitivity
    double m_deadZoneDegrees;
    double m_sensitivity;  // UI sensitivity setting (0.0-2.0)
    double m_filterMinimumCutoff;
    double m_filterBeta;
    double m_responseCurveK;
    double m_responseCurveP;
    double m_responseCurveReferenceDegrees;
    double m_maximumYawDegrees;
    double m_maximumPitchDegrees;
    double m_maximumRollDegrees;
    bool m_shouldInvertYawAxis;
    bool m_shouldInvertPitchAxis;
    bool m_shouldInvertRollAxis;
    bool m_shouldInitializeCenterFromFirstPacket;
    int m_udpPort;
    std::string m_portEditBuffer;
    bool m_isPortEditing;

    /**
     * @brief Network receive loop
     */
    void NetworkReceiveLoop();
    
    /**
     * @brief Start network receiving
     */
    void StartNetworkReceiving();
    
    /**
     * @brief Stop network receiving
     */
    void StopNetworkReceiving();
    
    /**
     * @brief Recenter head tracking
     */
    void RecenterHeadTracking();
    void ResetToDefaultView();
    void ProcessPosePacketV2(const PosePacketV2* packet, uint64_t timestamp);
    
    /**
     * @brief Restart network with current settings
     */
    void RestartNetwork();
    
    /**
     * @brief Toggle head tracking enabled state
     */
    void ToggleHeadTracking();
    
    // Settings accessors
    void SetYawSensitivityGain(double gain);
    void SetPitchSensitivityGain(double gain);
    void SetRollSensitivityGain(double gain);
    void SetInvertYawAxis(bool invert);
    void SetInvertPitchAxis(bool invert);
    void SetInvertRollAxis(bool invert);
    void SetFilterMinimumCutoff(double cutoff);
    void SetFilterBeta(double beta);
    void SetDeadZoneDegrees(double degrees);
    void SetResponseCurveK(double k);
    void SetResponseCurveP(double p);
    void SetResponseCurveReferenceDegrees(double degrees);
    void SetMaximumYawDegrees(double degrees);
    void SetMaximumPitchDegrees(double degrees);
    void SetMaximumRollDegrees(double degrees);
    void SetInitializeCenterFromFirstPacket(bool init);

private:
    // Network and threading
    std::atomic<bool> m_isNetworkThreadRunning;
    std::thread m_networkReceiveThread;
    int m_socketFileDescriptor;
    std::atomic<uint64_t> m_totalPacketCount;
    std::atomic<bool> m_isStreamingData;
    std::atomic<uint64_t> m_lastPacketTime;
    std::atomic<uint64_t> m_streamingStartTime;
    std::atomic<uint64_t> m_lastPacketTimestampNs;
    
    // Head tracking data
    std::atomic<bool> m_isHeadTrackingEnabled;
    std::atomic<bool> m_userWantsHeadTracking;  // User preference from settings
    
    // Thread-safe quaternion storage (mutex-protected for atomic updates)
    struct Quaternion {
        double w, x, y, z;
        Quaternion() : w(1.0), x(0.0), y(0.0), z(0.0) {}
        Quaternion(double w_, double x_, double y_, double z_) : w(w_), x(x_), y(y_), z(z_) {}
    };
    mutable std::mutex m_quaternionMutex;
    Quaternion m_currentQuaternion;
    
    std::atomic<double> m_currentYaw;
    std::atomic<double> m_currentPitch;
    std::atomic<double> m_currentRoll;
    
    // Translation data (spatial head movement)
    std::atomic<double> m_currentTranslationX;  // Forward/back movement
    std::atomic<double> m_currentTranslationY;  // Left/right movement  
    std::atomic<double> m_currentTranslationZ;  // Up/down movement
    std::atomic<double> m_userAccelerationX;
    std::atomic<double> m_userAccelerationY;
    std::atomic<double> m_userAccelerationZ;
    std::atomic<double> m_gravityX;
    std::atomic<double> m_gravityY;
    std::atomic<double> m_gravityZ;
    std::atomic<bool> m_isRecenterQuaternionValid;
    double m_recenterQuaternion[4];
    double m_lastYawFiltered;
    double m_lastPitchFiltered;
    double m_lastRollFiltered;
    OneEuroFilter m_yawFilter;
    OneEuroFilter m_pitchFilter;
    OneEuroFilter m_rollFilter;
    
    // X-Plane integration
    XPLMDataRef m_headYawDataRef;
    XPLMDataRef m_headPitchDataRef;
    XPLMDataRef m_headRollDataRef;
    XPLMDataRef m_isExternalViewDataRef;
    XPLMCommandRef m_recenterCommandReference;
    XPLMCommandRef m_defaultViewCommandReference;
    
    // View switching detection
    bool m_wasInExternalView;
    
    // Helper application
    int m_helperProcessId;
    uint64_t m_helperProcessStartTime;  // Track process start time to detect PID reuse
    std::string m_helperApplicationPath;
    bool m_shouldAutoLaunchHelper;
    
    
    /**
     * @brief Flight loop callback
     * @param elapsedSinceLastCall Time since last call
     * @param elapsedTimeSinceLastFlightLoop Time since last flight loop
     * @param counter Loop counter
     * @param refcon Reference data
     * @return Next call interval
     */
    static float FlightLoopCallback(float elapsedSinceLastCall, float elapsedTimeSinceLastFlightLoop, int counter, void* refcon);
    
    /**
     * @brief Get plugin folder path
     * @return Plugin folder path
     */
    std::string GetPluginFolder() const;
    
    /**
     * @brief Auto-find helper application
     * @return Path to helper application
     */
    std::string AutoFindHelperBundle() const;
    
    /**
     * @brief Launch helper application
     * @return True if successful
     */
    bool LaunchHelperApplication();
    
    /**
     * @brief Kill helper application
     */
    void KillHelperApplication();
    
    /**
     * @brief Check if helper application is running
     * @return True if running
     */
    bool IsHelperApplicationRunning() const;
    
    /**
     * @brief Apply response curve to a value
     * @param value Input value
     * @param k Curve parameter K
     * @param p Curve parameter P
     * @param ref Reference value
     * @param max Maximum value
     * @return Curved value
     */
    double ApplyCurve(double value, double k, double p, double ref, double max) const;
    
    /**
     * @brief Get configuration file path
     * @return Configuration file path
     */
    std::string GetConfigFilePath() const;
    
    /**
     * @brief Apply non-linear response curve
     * @param angle Input angle in degrees
     * @param maxAbsDeg Maximum absolute angle in degrees
     * @return Processed angle in degrees
     */
    double ApplyResponseCurve(double angle, double maxAbsDeg) const;
    
    /**
     * @brief Mathematical constant for Pi
     */
    static constexpr double PI = 3.14159265358979323846264338327950288;
    
    /**
     * @brief Convert radians to degrees
     * @param radians Angle in radians
     * @return Angle in degrees
     */
    static double RadToDeg(double radians) { return radians * 180.0 / PI; }
    
    /**
     * @brief Convert degrees to radians
     * @param degrees Angle in degrees
     * @return Angle in radians
     */
    static double DegToRad(double degrees) { return degrees * PI / 180.0; }
    
    /**
     * @brief Get current quaternion atomically
     * @param w Output w component
     * @param x Output x component
     * @param y Output y component
     * @param z Output z component
     */
    void GetCurrentQuaternion(double& w, double& x, double& y, double& z) const;
    
    /**
     * @brief Set current quaternion atomically
     * @param w W component
     * @param x X component
     * @param y Y component
     * @param z Z component
     */
    void SetCurrentQuaternion(double w, double x, double y, double z);
    
    /**
     * @brief Map AirPods coordinate system quaternion to X-Plane coordinate system
     * @param airpodsW AirPods quaternion W component
     * @param airpodsX AirPods quaternion X component (pitch)
     * @param airpodsY AirPods quaternion Y component (roll)
     * @param airpodsZ AirPods quaternion Z component (yaw)
     * @param outW Output X-Plane quaternion W component
     * @param outX Output X-Plane quaternion X component (roll)
     * @param outY Output X-Plane quaternion Y component (pitch)
     * @param outZ Output X-Plane quaternion Z component (yaw, inverted)
     */
    static void MapAirPodsToXPlane(double airpodsW, double airpodsX, double airpodsY, double airpodsZ,
                                   double& outW, double& outX, double& outY, double& outZ);
    
    /**
     * @brief Convert quaternion to Euler angles (yaw, pitch, roll in degrees)
     * @param w Quaternion W component
     * @param x Quaternion X component
     * @param y Quaternion Y component
     * @param z Quaternion Z component
     * @param yaw Output yaw angle in degrees
     * @param pitch Output pitch angle in degrees
     * @param roll Output roll angle in degrees
     */
    static void QuaternionToEuler(double w, double x, double y, double z,
                                  double& yaw, double& pitch, double& roll);
    
    /**
     * @brief Parse double from string with validation
     * @param value String value to parse
     * @param defaultValue Default value if parsing fails
     * @param minValue Minimum allowed value (NaN if no limit)
     * @param maxValue Maximum allowed value (NaN if no limit)
     * @return Parsed double value or defaultValue if invalid
     */
    static double ParseDouble(const std::string& value, double defaultValue, double minValue = std::numeric_limits<double>::quiet_NaN(), double maxValue = std::numeric_limits<double>::quiet_NaN());
};
