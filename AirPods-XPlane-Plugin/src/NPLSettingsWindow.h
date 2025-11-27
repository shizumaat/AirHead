#pragma once

#include "XPLMDisplay.h"
#include "XPLMGraphics.h"
#include "XPLMDataAccess.h"
#include "XPLMUtilities.h"
#include "XPLMPlugin.h"
#include "XPLMProcessing.h"

#include <string>
#include <atomic>
#include <memory>

// Forward declaration
class NPLHeadTrackingManager;

class NPLSettingsWindow {
private:
    // Layout constants
    static constexpr int LAYOUT_MARGIN = 15;
    static constexpr int LAYOUT_COL_WIDTH = 220;
    static constexpr int LAYOUT_ROW_HEIGHT = 25;
    static constexpr int LAYOUT_SECTION_SPACING = 30;
public:
    NPLSettingsWindow(NPLHeadTrackingManager* headTrackingManager);
    ~NPLSettingsWindow();

    void Show();
    void Hide();
    bool IsVisible() const;
    void OnWindowClose();

    // Static callbacks for X-Plane
    static void DrawCallback(XPLMWindowID windowID, void* refcon);
    static int MouseCallback(XPLMWindowID windowID, int x, int y, XPLMMouseStatus status, void* refcon);
    static void KeyCallback(XPLMWindowID windowID, char key, XPLMKeyFlags flags, char virtualKey, void* refcon, int losingFocus);
    static XPLMCursorStatus CursorCallback(XPLMWindowID windowID, int x, int y, void* refcon);

private:
    // Instance callbacks
    void HandleDraw(XPLMWindowID windowID);
    int HandleMouse(XPLMWindowID windowID, int x, int y, XPLMMouseStatus status);
    void HandleKey(XPLMWindowID windowID, char key, XPLMKeyFlags flags, char virtualKey, int losingFocus);
    XPLMCursorStatus HandleCursor(XPLMWindowID windowID, int x, int y);

    // UI helpers
    void DrawString(int x, int y, const char* text, float r = 1.0f, float g = 1.0f, float b = 1.0f);
    void DrawStringBold(int x, int y, const char* text, float r = 1.0f, float g = 1.0f, float b = 1.0f);
    bool HitTextButton(int mx, int my, int bx, int by, const char* label);
    void ClampDouble(double& value, double min, double max);

    // Settings management
    void LoadSettings();
    void SaveSettings();
    void ApplySettings();
    void UpdateStatus();

    // Window properties
    XPLMWindowID m_window;
    int m_winLeft, m_winTop, m_winRight, m_winBottom;
    bool m_isVisible;

    // Head tracking manager reference
    NPLHeadTrackingManager* m_headTrackingManager;

    // Settings
    bool m_trackingEnabled;
    double m_yawGain;
    double m_pitchGain;
    double m_rollGain;
    bool m_invertYaw;
    bool m_invertPitch;
    bool m_invertRoll;
    double m_deadDeg;
    double m_sensitivity;
    double m_curveK;
    double m_curveP;
    double m_curveRefDeg;
    double m_maxYawDeg;
    double m_maxPitchDeg;
    double m_maxRollDeg;
    int m_port;
    int m_portEditing;
    bool m_initCenterFromFirstPacket;

    // Status display
    int m_packetCount;
    bool m_centerValid;
    double m_currentYaw;
    double m_currentPitch;
    double m_currentRoll;

    // UI state
    bool m_sensitivityChanged;
};