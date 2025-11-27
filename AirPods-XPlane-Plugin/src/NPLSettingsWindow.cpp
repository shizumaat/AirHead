#include "NPLSettingsWindow.h"
#include "NPLHeadTrackingManager.h"
#include "NPLLogger.h"
#include <XPLMGraphics.h>
#include <XPLMUtilities.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <filesystem>

NPLSettingsWindow::NPLSettingsWindow(NPLHeadTrackingManager* headTrackingManager)
    : m_headTrackingManager(headTrackingManager)
    , m_trackingEnabled(false)
    , m_yawGain(1.5)
    , m_pitchGain(1.6)
    , m_rollGain(0.6)
    , m_invertYaw(true)
    , m_invertPitch(false)
    , m_invertRoll(false)
    , m_deadDeg(0.0)
    , m_sensitivity(0.51)
    , m_curveK(4.7)
    , m_curveP(1.0)
    , m_curveRefDeg(90.0)
    , m_maxYawDeg(75.0)
    , m_maxPitchDeg(45.0)
    , m_maxRollDeg(60.0)
    , m_port(49011)
    , m_portEditing(49011)
    , m_initCenterFromFirstPacket(true)
    , m_packetCount(0)
    , m_centerValid(false)
    , m_currentYaw(0.0)
    , m_currentPitch(0.0)
    , m_currentRoll(0.0)
    , m_sensitivityChanged(false)
{
    // Initialize window dimensions based on content
    int screenWidth, screenHeight;
    XPLMGetScreenSize(&screenWidth, &screenHeight);
    
    // Calculate window size based on content layout
    // Width: Most content uses 3 columns, but some sections are single column
    // Use 2.5 columns + margins for better fit
    int windowWidth = LAYOUT_COL_WIDTH * 3 + LAYOUT_MARGIN * 2;  // 690px - width is correct
    int windowHeight = LAYOUT_MARGIN * 2 +  // Top and bottom margins
                      LAYOUT_ROW_HEIGHT +   // Status line
                      LAYOUT_SECTION_SPACING +  // After status
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // TRACKING CONTROL (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After tracking
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT + LAYOUT_ROW_HEIGHT +  // SENSITIVITY (header + desc + row + empty)
                      LAYOUT_SECTION_SPACING +  // After sensitivity
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // ADVANCED SETTINGS (header + desc + line)
                      LAYOUT_SECTION_SPACING +  // After advanced
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // AXIS INVERSION (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After inversion
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // GAIN SETTINGS (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After gains
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // FILTERING (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After filtering
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // RESPONSE CURVE (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After response curve
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT +  // MAXIMUM ANGLES (header + desc + row)
                      LAYOUT_SECTION_SPACING +  // After max angles
                      LAYOUT_ROW_HEIGHT + 20 + LAYOUT_ROW_HEIGHT - (LAYOUT_ROW_HEIGHT * 6);   // NETWORK & CONFIG minus 6 rows of extra space (150px total)
    
    // Center the window on screen
    m_winLeft = (screenWidth - windowWidth) / 2;
    m_winTop = (screenHeight + windowHeight) / 2;
    m_winRight = m_winLeft + windowWidth;
    m_winBottom = m_winTop - windowHeight;
    
    // Create X-Plane window
    XPLMCreateWindow_t windowParams = {};
    windowParams.structSize = sizeof(windowParams);
    windowParams.left = m_winLeft;
    windowParams.top = m_winTop;
    windowParams.right = m_winRight;
    windowParams.bottom = m_winBottom;
    windowParams.visible = 0;
    windowParams.drawWindowFunc = DrawCallback;
    windowParams.handleMouseClickFunc = MouseCallback;
    windowParams.handleKeyFunc = KeyCallback;
    windowParams.handleCursorFunc = CursorCallback;
    windowParams.handleRightClickFunc = nullptr;
    windowParams.refcon = this;
    windowParams.layer = xplm_WindowLayerFloatingWindows;
    
    m_window = XPLMCreateWindowEx(&windowParams);
    
    if (m_window) {
        XPLMSetWindowTitle(m_window, "AirHead Settings");
        LoadSettings();
    }
}

NPLSettingsWindow::~NPLSettingsWindow() {
    if (m_window) {
        OnWindowClose(); // Auto-save before destroying
        XPLMDestroyWindow(m_window);
    }
}

void NPLSettingsWindow::Show() {
    if (m_window) {
        XPLMSetWindowIsVisible(m_window, 1);
        LoadSettings();
    }
}

void NPLSettingsWindow::Hide() {
    if (m_window) {
        OnWindowClose(); // Auto-save before hiding
        XPLMSetWindowIsVisible(m_window, 0);
    }
}

bool NPLSettingsWindow::IsVisible() const {
    if (m_window) {
        return XPLMGetWindowIsVisible(m_window) != 0;
    }
    return false;
}

void NPLSettingsWindow::OnWindowClose() {
    // Auto-save settings when window is closed
    SaveSettings();
}

void NPLSettingsWindow::DrawCallback(XPLMWindowID windowID, void* refcon) {
    if (refcon) {
        static_cast<NPLSettingsWindow*>(refcon)->HandleDraw(windowID);
    }
}

int NPLSettingsWindow::MouseCallback(XPLMWindowID windowID, int x, int y, XPLMMouseStatus status, void* refcon) {
    if (refcon) {
        return static_cast<NPLSettingsWindow*>(refcon)->HandleMouse(windowID, x, y, status);
    }
    return 0;
}

void NPLSettingsWindow::KeyCallback(XPLMWindowID windowID, char key, XPLMKeyFlags flags, char virtualKey, void* refcon, int losingFocus) {
    if (refcon) {
        static_cast<NPLSettingsWindow*>(refcon)->HandleKey(windowID, key, flags, virtualKey, losingFocus);
    }
}

XPLMCursorStatus NPLSettingsWindow::CursorCallback(XPLMWindowID windowID, int x, int y, void* refcon) {
    if (refcon) {
        return static_cast<NPLSettingsWindow*>(refcon)->HandleCursor(windowID, x, y);
    }
    return xplm_CursorDefault;
}

void NPLSettingsWindow::HandleDraw(XPLMWindowID windowID) {
    UpdateStatus();
    
    int left, top, right, bottom;
    XPLMGetWindowGeometry(windowID, &left, &top, &right, &bottom);
    
    // Grid layout constants
    
    // Calculate exact width of longest label in each column + 2 spaces padding
    const char* col1LongestLabel = "Amplification:";
    const char* col2LongestLabel = "Filter Cutoff:";
    const char* col3LongestLabel = "Reference Angle:";
    
    float col1LabelWidth = XPLMMeasureString(xplmFont_Basic, col1LongestLabel, (int)strlen(col1LongestLabel));
    float col2LabelWidth = XPLMMeasureString(xplmFont_Basic, col2LongestLabel, (int)strlen(col2LongestLabel));
    float col3LabelWidth = XPLMMeasureString(xplmFont_Basic, col3LongestLabel, (int)strlen(col3LongestLabel));
    
    const int COL1_LABEL_WIDTH = (int)col1LabelWidth + 16;  // Add 16px padding
    const int COL2_LABEL_WIDTH = (int)col2LabelWidth + 16;  // Add 16px padding
    const int COL3_LABEL_WIDTH = (int)col3LabelWidth + 16;  // Add 16px padding
    
    
    // Define color scheme
    const float COLOR_WHITE[3] = {1.0f, 1.0f, 1.0f};
    const float COLOR_BLACK[3] = {0.0f, 0.0f, 0.0f};
    const float COLOR_LIGHT_GRAY[3] = {0.8f, 0.8f, 0.8f};
    const float COLOR_PALE_GOLD[3] = {0.93f, 0.87f, 0.51f};  // Like Cursor editor
    const float COLOR_RED[3] = {1.0f, 0.2f, 0.2f};           // Red for buttons
    
    int x = left + LAYOUT_MARGIN;
    int y = top - LAYOUT_MARGIN;
    
    // Title - Bold White
    // No title at top
    
    // Status - Black
    char statusMsg[256];
    snprintf(statusMsg, sizeof(statusMsg), "Packets: %llu | Center: %s | Yaw: %.1f° | Pitch: %.1f° | Roll: %.1f°",
             (unsigned long long)m_packetCount, m_centerValid ? "Valid" : "Invalid",
             m_currentYaw, m_currentPitch, m_currentRoll);
    DrawString(x, y, statusMsg, COLOR_BLACK[0], COLOR_BLACK[1], COLOR_BLACK[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // === TRACKING CONTROL ===
    DrawStringBold(x, y, "TRACKING CONTROL", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Enable/disable head tracking and center management", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    int col1_x = x;
    int col2_x = x + LAYOUT_COL_WIDTH;
    int col3_x = x + LAYOUT_COL_WIDTH * 2;
    
    DrawStringBold(col1_x, y, "Tracking:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, m_trackingEnabled ? "[On]" : "[Off]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col2_x, y, "Center:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH, y, "[Recenter]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col3_x, y, "Auto-Init:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH, y, m_initCenterFromFirstPacket ? "[ON]" : "[OFF]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    
    // === SENSITIVITY ===
    DrawStringBold(x, y, "SENSITIVITY", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Simple control: 0 = very smooth/stable, 2 = very responsive", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Sensitivity:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char sensitivityStr[32];
    snprintf(sensitivityStr, sizeof(sensitivityStr), "%.1f", m_sensitivity);
    float sensitivityValueWidth = XPLMMeasureString(xplmFont_Basic, sensitivityStr, (int)strlen(sensitivityStr));
    DrawString(col1_x + COL1_LABEL_WIDTH + 30, y, sensitivityStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH + 30 + (int)sensitivityValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    // Empty second and third columns for this row
    DrawString(col2_x, y, "", 0.0f, 0.0f, 0.0f);
    DrawString(col3_x, y, "", 0.0f, 0.0f, 0.0f);
    y -= LAYOUT_SECTION_SPACING;
    
    // Add empty row for spacing
    y -= LAYOUT_ROW_HEIGHT;
    
    // === ADVANCED SETTINGS ===
    DrawStringBold(x, y, "ADVANCED SETTINGS", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Fine-tune individual parameters", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    // Horizontal line
    DrawString(x, y, "────────────────────────────────────────────────────────────────────────────────", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    // === AXIS INVERSION ===
    DrawStringBold(x, y, "AXIS INVERSION", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Invert individual axes if movement feels backwards", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Invert Yaw:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, m_invertYaw ? "[Yes]" : "[No]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col2_x, y, "Invert Roll:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH, y, m_invertRoll ? "[Yes]" : "[No]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col3_x, y, "Invert Pitch:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH, y, m_invertPitch ? "[Yes]" : "[No]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // === GAIN SETTINGS ===
    DrawStringBold(x, y, "GAIN SETTINGS", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Sensitivity multipliers for each axis (higher = more sensitive)", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Yaw Gain:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char yawGainStr[32];
    snprintf(yawGainStr, sizeof(yawGainStr), "%.2f", m_yawGain);
    float valueWidth = XPLMMeasureString(xplmFont_Basic, yawGainStr, (int)strlen(yawGainStr));
    DrawString(col1_x + COL1_LABEL_WIDTH + 30, y, yawGainStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH + 30 + (int)valueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col2_x, y, "Roll Gain:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char rollGainStr[32];
    snprintf(rollGainStr, sizeof(rollGainStr), "%.2f", m_rollGain);
    float rollValueWidth = XPLMMeasureString(xplmFont_Basic, rollGainStr, (int)strlen(rollGainStr));
    DrawString(col2_x + COL2_LABEL_WIDTH + 30, y, rollGainStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH + 30 + (int)rollValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col3_x, y, "Pitch Gain:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char pitchGainStr[32];
    snprintf(pitchGainStr, sizeof(pitchGainStr), "%.2f", m_pitchGain);
    float pitchValueWidth = XPLMMeasureString(xplmFont_Basic, pitchGainStr, (int)strlen(pitchGainStr));
    DrawString(col3_x + COL3_LABEL_WIDTH + 30, y, pitchGainStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH + 30 + (int)pitchValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // === FILTERING ===
    DrawStringBold(x, y, "FILTERING", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Smooth head movement and reduce jitter", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Dead Zone:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char deadStr[32];
    snprintf(deadStr, sizeof(deadStr), "%.1f°", m_deadDeg);
    float deadValueWidth = XPLMMeasureString(xplmFont_Basic, deadStr, (int)strlen(deadStr));
    DrawString(col1_x + COL1_LABEL_WIDTH + 30, y, deadStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH + 30 + (int)deadValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    // Empty second and third columns for this row
    DrawString(col2_x, y, "", 0.0f, 0.0f, 0.0f);
    DrawString(col3_x, y, "", 0.0f, 0.0f, 0.0f);
    y -= LAYOUT_SECTION_SPACING;
    
    // === RESPONSE CURVE ===
    DrawStringBold(x, y, "RESPONSE CURVE", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Non-linear response: gentle center, amplified edges. Higher values = more curve", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Amplification:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char curveKStr[32];
    snprintf(curveKStr, sizeof(curveKStr), "%.1f", m_curveK);
    float curveKValueWidth = XPLMMeasureString(xplmFont_Basic, curveKStr, (int)strlen(curveKStr));
    DrawString(col1_x + COL1_LABEL_WIDTH + 30, y, curveKStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH + 30 + (int)curveKValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col2_x, y, "Curve Power:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char curvePStr[32];
    snprintf(curvePStr, sizeof(curvePStr), "%.1f", m_curveP);
    float curvePValueWidth = XPLMMeasureString(xplmFont_Basic, curvePStr, (int)strlen(curvePStr));
    DrawString(col2_x + COL2_LABEL_WIDTH + 30, y, curvePStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH + 30 + (int)curvePValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col3_x, y, "Reference Angle:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char curveRefStr[32];
    snprintf(curveRefStr, sizeof(curveRefStr), "%.0f°", m_curveRefDeg);
    float curveRefValueWidth = XPLMMeasureString(xplmFont_Basic, curveRefStr, (int)strlen(curveRefStr));
    DrawString(col3_x + COL3_LABEL_WIDTH + 30, y, curveRefStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH + 30 + (int)curveRefValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // === MAXIMUM ANGLES ===
    DrawStringBold(x, y, "MAXIMUM ANGLES", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "Limit head movement range to prevent extreme positions", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    DrawStringBold(col1_x, y, "Max Yaw:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char maxYawStr[32];
    snprintf(maxYawStr, sizeof(maxYawStr), "%.0f°", m_maxYawDeg);
    float maxYawValueWidth = XPLMMeasureString(xplmFont_Basic, maxYawStr, (int)strlen(maxYawStr));
    DrawString(col1_x + COL1_LABEL_WIDTH + 30, y, maxYawStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col1_x + COL1_LABEL_WIDTH + 30 + (int)maxYawValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col2_x, y, "Max Roll:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char maxRollStr[32];
    snprintf(maxRollStr, sizeof(maxRollStr), "%.0f°", m_maxRollDeg);
    float maxRollValueWidth = XPLMMeasureString(xplmFont_Basic, maxRollStr, (int)strlen(maxRollStr));
    DrawString(col2_x + COL2_LABEL_WIDTH + 30, y, maxRollStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col2_x + COL2_LABEL_WIDTH + 30 + (int)maxRollValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    
    DrawStringBold(col3_x, y, "Max Pitch:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH, y, "[-]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char maxPitchStr[32];
    snprintf(maxPitchStr, sizeof(maxPitchStr), "%.0f°", m_maxPitchDeg);
    float maxPitchValueWidth = XPLMMeasureString(xplmFont_Basic, maxPitchStr, (int)strlen(maxPitchStr));
    DrawString(col3_x + COL3_LABEL_WIDTH + 30, y, maxPitchStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(col3_x + COL3_LABEL_WIDTH + 30 + (int)maxPitchValueWidth + 10, y, "[+]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // === NETWORK & CONFIG ===
    DrawStringBold(x, y, "NETWORK & CONFIG", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    y -= 20;  // Tighter spacing
    DrawString(x, y, "UDP port settings and configuration management", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
    y -= LAYOUT_ROW_HEIGHT;
    
    // UDP Port on its own row
    DrawStringBold(x, y, "UDP Port:", COLOR_WHITE[0], COLOR_WHITE[1], COLOR_WHITE[2]);
    DrawString(x + 100, y, "[-1]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    DrawString(x + 140, y, "[-10]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    char portStr[32];
    snprintf(portStr, sizeof(portStr), "%d", m_portEditing);
    float portValueWidth = XPLMMeasureString(xplmFont_Basic, portStr, (int)strlen(portStr));
    DrawString(x + 200, y, portStr, COLOR_PALE_GOLD[0], COLOR_PALE_GOLD[1], COLOR_PALE_GOLD[2]);
    DrawString(x + 220 + (int)portValueWidth, y, "[+10]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    DrawString(x + 270 + (int)portValueWidth, y, "[+1]", COLOR_RED[0], COLOR_RED[1], COLOR_RED[2]);
    y -= LAYOUT_SECTION_SPACING;
    
    // Footer
    y -= 20;
    DrawString(x, y, "Joystick and key binding: airhead/recenter", COLOR_LIGHT_GRAY[0], COLOR_LIGHT_GRAY[1], COLOR_LIGHT_GRAY[2]);
}

int NPLSettingsWindow::HandleMouse(XPLMWindowID windowID, int x, int y, XPLMMouseStatus status) {
    if (status != xplm_MouseDown) return 0;

    int left, top, right, bottom;
    XPLMGetWindowGeometry(windowID, &left, &top, &right, &bottom);
    
    // Grid layout constants (must match HandleDraw)
    
    // Calculate exact width of longest label in each column + 2 spaces padding
    const char* col1LongestLabel = "Amplification:";
    const char* col2LongestLabel = "Filter Cutoff:";
    const char* col3LongestLabel = "Reference Angle:";
    
    float col1LabelWidth = XPLMMeasureString(xplmFont_Basic, col1LongestLabel, (int)strlen(col1LongestLabel));
    float col2LabelWidth = XPLMMeasureString(xplmFont_Basic, col2LongestLabel, (int)strlen(col2LongestLabel));
    float col3LabelWidth = XPLMMeasureString(xplmFont_Basic, col3LongestLabel, (int)strlen(col3LongestLabel));
    
    const int COL1_LABEL_WIDTH = (int)col1LabelWidth + 16;  // Add 16px padding
    const int COL2_LABEL_WIDTH = (int)col2LabelWidth + 16;  // Add 16px padding
    const int COL3_LABEL_WIDTH = (int)col3LabelWidth + 16;  // Add 16px padding
    
    int uiX = left + LAYOUT_MARGIN;
    int uiY = top - LAYOUT_MARGIN;
    
    // Skip status row
    uiY -= LAYOUT_ROW_HEIGHT;
    
    // === TRACKING CONTROL SECTION ===
    // Skip section header and description
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    
    // Row 1: Tracking controls
    int col1_x = uiX;
    int col2_x = uiX + LAYOUT_COL_WIDTH;
    int col3_x = uiX + LAYOUT_COL_WIDTH * 2;
    
    // Tracking controls
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, m_trackingEnabled ? "[On]" : "[Off]")) {
        m_trackingEnabled = !m_trackingEnabled;
        ApplySettings();
        NPLLogger::Info(m_trackingEnabled ? "Tracking ENABLED" : "Tracking DISABLED");
        return 1;
    }
    
    // Center controls
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH, uiY, "[Recenter]")) {
        if (m_headTrackingManager) {
            m_headTrackingManager->Recenter();
            m_centerValid = true;
        }
        return 1;
    }
    
    // Auto-Init
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH, uiY, m_initCenterFromFirstPacket ? "[ON]" : "[OFF]")) {
        m_initCenterFromFirstPacket = !m_initCenterFromFirstPacket;
        NPLLogger::Info(std::string("InitFromFirst ") + (m_initCenterFromFirstPacket ? "ON" : "OFF"));
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // === SENSITIVITY SECTION ===
    // Skip section header and description
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    
    // Row 2: Sensitivity
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, "[-]")) {
        m_sensitivity -= 0.1;
        if (m_sensitivity < 0.0) m_sensitivity = 0.0;
        m_sensitivityChanged = true;  // Mark that sensitivity was changed
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char sensitivityStr[32];
    snprintf(sensitivityStr, sizeof(sensitivityStr), "%.1f", m_sensitivity);
    float sensitivityValueWidth = XPLMMeasureString(xplmFont_Basic, sensitivityStr, (int)strlen(sensitivityStr));
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH + 30 + (int)sensitivityValueWidth + 10, uiY, "[+]")) {
        m_sensitivity += 0.1;
        if (m_sensitivity > 2.0) m_sensitivity = 2.0;
        m_sensitivityChanged = true;  // Mark that sensitivity was changed
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // Add empty row for spacing
    uiY -= LAYOUT_ROW_HEIGHT;
    
    // === ADVANCED SETTINGS SECTION ===
    // Skip section header and description
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    
    // Skip horizontal line
    uiY -= LAYOUT_ROW_HEIGHT;
    
    // === AXIS INVERSION ===
    // Skip section header and description
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, m_invertYaw ? "[Yes]" : "[No]")) {
        m_invertYaw = !m_invertYaw;
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH, uiY, m_invertRoll ? "[Yes]" : "[No]")) {
        m_invertRoll = !m_invertRoll;
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH, uiY, m_invertPitch ? "[Yes]" : "[No]")) {
        m_invertPitch = !m_invertPitch;
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // === GAIN SETTINGS ===
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, "[-]")) {
        m_yawGain -= 0.05;
        ClampDouble(m_yawGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char yawGainStr[32];
    snprintf(yawGainStr, sizeof(yawGainStr), "%.2f", m_yawGain);
    float yawValueWidth = XPLMMeasureString(xplmFont_Basic, yawGainStr, (int)strlen(yawGainStr));
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH + 30 + (int)yawValueWidth + 10, uiY, "[+]")) {
        m_yawGain += 0.05;
        ClampDouble(m_yawGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH, uiY, "[-]")) {
        m_rollGain -= 0.05;
        ClampDouble(m_rollGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char rollGainStr[32];
    snprintf(rollGainStr, sizeof(rollGainStr), "%.2f", m_rollGain);
    float rollValueWidth = XPLMMeasureString(xplmFont_Basic, rollGainStr, (int)strlen(rollGainStr));
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH + 30 + (int)rollValueWidth + 10, uiY, "[+]")) {
        m_rollGain += 0.05;
        ClampDouble(m_rollGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH, uiY, "[-]")) {
        m_pitchGain -= 0.05;
        ClampDouble(m_pitchGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char pitchGainStr[32];
    snprintf(pitchGainStr, sizeof(pitchGainStr), "%.2f", m_pitchGain);
    float pitchValueWidth = XPLMMeasureString(xplmFont_Basic, pitchGainStr, (int)strlen(pitchGainStr));
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH + 30 + (int)pitchValueWidth + 10, uiY, "[+]")) {
        m_pitchGain += 0.05;
        ClampDouble(m_pitchGain, 0.1, 4.0);
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // === FILTERING ===
    // Skip section header and description
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, "[-]")) {
        m_deadDeg -= 0.10;
        ClampDouble(m_deadDeg, 0.0, 5.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char deadStr[32];
    snprintf(deadStr, sizeof(deadStr), "%.1f°", m_deadDeg);
    float deadValueWidth = XPLMMeasureString(xplmFont_Basic, deadStr, (int)strlen(deadStr));
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH + 30 + (int)deadValueWidth + 10, uiY, "[+]")) {
        m_deadDeg += 0.10;
        ClampDouble(m_deadDeg, 0.0, 5.0);
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // Row 5: Curve parameters
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, "[-]")) {
        m_curveK = std::max(0.0, m_curveK - 0.5);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char curveKStr[32];
    snprintf(curveKStr, sizeof(curveKStr), "%.1f", m_curveK);
    float curveKValueWidth = XPLMMeasureString(xplmFont_Basic, curveKStr, (int)strlen(curveKStr));
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH + 30 + (int)curveKValueWidth + 10, uiY, "[+]")) {
        m_curveK += 0.5;
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH, uiY, "[-]")) {
        m_curveP = std::max(1.0, m_curveP - 0.1);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char curvePStr[32];
    snprintf(curvePStr, sizeof(curvePStr), "%.1f", m_curveP);
    float curvePValueWidth = XPLMMeasureString(xplmFont_Basic, curvePStr, (int)strlen(curvePStr));
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH + 30 + (int)curvePValueWidth + 10, uiY, "[+]")) {
        m_curveP += 0.1;
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH, uiY, "[-]")) {
        m_curveRefDeg = std::max(10.0, m_curveRefDeg - 5.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char curveRefStr[32];
    snprintf(curveRefStr, sizeof(curveRefStr), "%.0f°", m_curveRefDeg);
    float curveRefValueWidth = XPLMMeasureString(xplmFont_Basic, curveRefStr, (int)strlen(curveRefStr));
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH + 30 + (int)curveRefValueWidth + 10, uiY, "[+]")) {
        m_curveRefDeg = std::min(90.0, m_curveRefDeg + 5.0);
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // Row 6: Maximum angles
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH, uiY, "[-]")) {
        m_maxYawDeg = std::max(30.0, m_maxYawDeg - 5.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char maxYawStr[32];
    snprintf(maxYawStr, sizeof(maxYawStr), "%.0f°", m_maxYawDeg);
    float maxYawValueWidth = XPLMMeasureString(xplmFont_Basic, maxYawStr, (int)strlen(maxYawStr));
    if (HitTextButton(x, y, col1_x + COL1_LABEL_WIDTH + 30 + (int)maxYawValueWidth + 10, uiY, "[+]")) {
        m_maxYawDeg = std::min(180.0, m_maxYawDeg + 5.0);
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH, uiY, "[-]")) {
        m_maxRollDeg = std::max(10.0, m_maxRollDeg - 5.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char maxRollStr[32];
    snprintf(maxRollStr, sizeof(maxRollStr), "%.0f°", m_maxRollDeg);
    float maxRollValueWidth = XPLMMeasureString(xplmFont_Basic, maxRollStr, (int)strlen(maxRollStr));
    if (HitTextButton(x, y, col2_x + COL2_LABEL_WIDTH + 30 + (int)maxRollValueWidth + 10, uiY, "[+]")) {
        m_maxRollDeg = std::min(180.0, m_maxRollDeg + 5.0);
        ApplySettings();
        return 1;
    }
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH, uiY, "[-]")) {
        m_maxPitchDeg = std::max(20.0, m_maxPitchDeg - 5.0);
        ApplySettings();
        return 1;
    }
    // Calculate dynamic position for [+] button
    char maxPitchStr[32];
    snprintf(maxPitchStr, sizeof(maxPitchStr), "%.0f°", m_maxPitchDeg);
    float maxPitchValueWidth = XPLMMeasureString(xplmFont_Basic, maxPitchStr, (int)strlen(maxPitchStr));
    if (HitTextButton(x, y, col3_x + COL3_LABEL_WIDTH + 30 + (int)maxPitchValueWidth + 10, uiY, "[+]")) {
        m_maxPitchDeg = std::min(180.0, m_maxPitchDeg + 5.0);
        ApplySettings();
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;
    
    // UDP Port on its own row (new layout)
    uiY -= 20;  // Tighter spacing
    uiY -= LAYOUT_ROW_HEIGHT;  // Skip description line
    if (HitTextButton(x, y, uiX + 100, uiY, "[-1]")) {
        m_portEditing -= 1;
        return 1;
    }
    if (HitTextButton(x, y, uiX + 140, uiY, "[-10]")) {
        m_portEditing -= 10;
        return 1;
    }
    // Calculate dynamic position for [+] buttons
    char portStr[32];
    snprintf(portStr, sizeof(portStr), "%d", m_portEditing);
    float portValueWidth = XPLMMeasureString(xplmFont_Basic, portStr, (int)strlen(portStr));
    if (HitTextButton(x, y, uiX + 220 + (int)portValueWidth, uiY, "[+10]")) {
        m_portEditing += 10;
        return 1;
    }
    if (HitTextButton(x, y, uiX + 270 + (int)portValueWidth, uiY, "[+1]")) {
        m_portEditing += 1;
        return 1;
    }
    uiY -= LAYOUT_SECTION_SPACING;

    return 0;
}

void NPLSettingsWindow::HandleKey([[maybe_unused]] XPLMWindowID windowID, [[maybe_unused]] char key, [[maybe_unused]] XPLMKeyFlags flags, [[maybe_unused]] char virtualKey, [[maybe_unused]] int losingFocus) {
    // Handle keyboard shortcuts if needed
}

XPLMCursorStatus NPLSettingsWindow::HandleCursor([[maybe_unused]] XPLMWindowID windowID, [[maybe_unused]] int x, [[maybe_unused]] int y) {
    return xplm_CursorDefault;
}

void NPLSettingsWindow::DrawString(int x, int y, const char* text, float r, float g, float b) {
    float color[3] = {r, g, b};
    XPLMDrawString(color, x, y, (char*)text, nullptr, xplmFont_Basic);
}

void NPLSettingsWindow::DrawStringBold(int x, int y, const char* text, float r, float g, float b) {
    float color[3] = {r, g, b};
    // Use xplmFont_Basic for all text
    XPLMDrawString(color, x, y, (char*)text, nullptr, xplmFont_Basic);
}

bool NPLSettingsWindow::HitTextButton(int mouseX, int mouseY, int buttonX, int buttonY, const char* text) {
    // Precise hit testing using X-Plane's text measurement
    float textWidth = XPLMMeasureString(xplmFont_Basic, text, (int)strlen(text));
    int textHeight = 12; // Approximate character height
    
    return (mouseX >= buttonX && mouseX <= buttonX + (int)textWidth &&
            mouseY >= buttonY - textHeight && mouseY <= buttonY);
}

void NPLSettingsWindow::ClampDouble(double& value, double min, double max) {
    value = std::max(min, std::min(max, value));
}

void NPLSettingsWindow::LoadSettings() {
    if (!m_headTrackingManager) return;
    
    // Load from head tracking manager
    m_trackingEnabled = m_headTrackingManager->GetUserPreference();
    m_yawGain = m_headTrackingManager->m_yawSensitivityGain;
    m_rollGain = m_headTrackingManager->m_rollSensitivityGain;      // UI Column 2 = Roll
    m_pitchGain = m_headTrackingManager->m_pitchSensitivityGain;    // UI Column 3 = Pitch
    m_invertYaw = m_headTrackingManager->m_shouldInvertYawAxis;
    m_invertRoll = m_headTrackingManager->m_shouldInvertRollAxis;      // UI Column 2 = Roll
    m_invertPitch = m_headTrackingManager->m_shouldInvertPitchAxis;    // UI Column 3 = Pitch
    m_deadDeg = m_headTrackingManager->m_deadZoneDegrees;
    
    // Load sensitivity directly from head tracking manager
    m_sensitivity = m_headTrackingManager->m_sensitivity;
    
    // Clamp to valid range
    if (m_sensitivity < 0.0) m_sensitivity = 0.0;
    if (m_sensitivity > 2.0) m_sensitivity = 2.0;
    m_curveK = m_headTrackingManager->m_responseCurveK;
    m_curveP = m_headTrackingManager->m_responseCurveP;
    m_curveRefDeg = m_headTrackingManager->m_responseCurveReferenceDegrees;
    m_maxYawDeg = m_headTrackingManager->m_maximumYawDegrees;
    m_maxPitchDeg = m_headTrackingManager->m_maximumPitchDegrees;
    m_maxRollDeg = m_headTrackingManager->m_maximumRollDegrees;
    m_port = m_headTrackingManager->m_udpPort;
    m_portEditing = m_port;
    m_initCenterFromFirstPacket = m_headTrackingManager->m_shouldInitializeCenterFromFirstPacket;
}

void NPLSettingsWindow::SaveSettings() {
    if (!m_headTrackingManager) return;
    
    // Apply all settings to the manager first
    ApplySettings();
    
    // Then save configuration using the manager's SaveConfig method
    // This ensures consistency with LoadConfig and includes all fields (e.g., auto_launch)
    m_headTrackingManager->SaveConfig();
    NPLLogger::Info("Settings saved via SaveConfig()");
}

void NPLSettingsWindow::ApplySettings() {
    if (!m_headTrackingManager) return;
    
    // Apply to head tracking manager using setter methods
    m_headTrackingManager->SetEnabled(m_trackingEnabled);
    m_headTrackingManager->SetYawSensitivityGain(m_yawGain);
    m_headTrackingManager->SetRollSensitivityGain(m_rollGain);      // UI Column 2 = Roll
    m_headTrackingManager->SetPitchSensitivityGain(m_pitchGain);    // UI Column 3 = Pitch
    m_headTrackingManager->SetInvertYawAxis(m_invertYaw);
    m_headTrackingManager->SetInvertRollAxis(m_invertRoll);         // UI Column 2 = Roll
    m_headTrackingManager->SetInvertPitchAxis(m_invertPitch);       // UI Column 3 = Pitch
    
    // Only override advanced settings if sensitivity was changed
    if (m_sensitivityChanged) {
        // Convert sensitivity (0.0-2.0) to multiple parameters for comprehensive damping
        // At 0: extremely smooth, stable center, large dead zone, gentle curves
        // At 2: very responsive, minimal dead zone, aggressive curves
        
        double cutoff, beta, deadZone, curveK, curveP, curveRef;
        
        if (m_sensitivity <= 0.0) {
            // Extremely smooth/stable: very damped filters + large dead zone + gentle curves
            cutoff = 0.0005;      // Very low cutoff - heavily filtered
            beta = 0.0001;        // Very low beta - very stable
            deadZone = 1.5;       // Dead zone for center stability
            curveK = 1.0;         // Low amplification
            curveP = 1.0;         // Gentle curve power
            curveRef = 70.0;      // Reference angle
        } else if (m_sensitivity <= 1.0) {
            // Linear interpolation from extremely smooth to balanced
            double t = m_sensitivity; // 0.0 to 1.0
            cutoff = 0.0005 + t * 0.4995;  // 0.0005 to 0.5
            beta = 0.0001 + t * 0.2499;    // 0.0001 to 0.25
            deadZone = 1.5 - t * 1.0;      // 1.5 to 0.5 degrees
            curveK = 1.0 + t * 3.7;        // 1.0 to 4.7
            curveP = 1.0 + t * 1.0;        // 1.0 to 2.0
            curveRef = 70.0 - t * 10.0;    // 70.0 to 60.0 degrees
        } else {
            // Linear interpolation from balanced to very responsive
            double t = (m_sensitivity - 1.0); // 0.0 to 1.0
            cutoff = 0.5 + t * 4.5;      // 0.5 to 5.0
            beta = 0.25 + t * 0.75;      // 0.25 to 1.0
            deadZone = 0.5 - t * 0.4;    // 0.5 to 0.1 degrees
            curveK = 4.7 + t * 2.3;      // 4.7 to 7.0
            curveP = 2.0 + t * 1.0;      // 2.0 to 3.0
            curveRef = 60.0 - t * 30.0;  // 60.0 to 30.0 degrees
        }
        
        // Apply all parameters and update UI values
        m_headTrackingManager->SetFilterMinimumCutoff(cutoff);
        m_headTrackingManager->SetFilterBeta(beta);
        m_headTrackingManager->SetDeadZoneDegrees(deadZone);
        m_headTrackingManager->SetResponseCurveK(curveK);
        m_headTrackingManager->SetResponseCurveP(curveP);
        m_headTrackingManager->SetResponseCurveReferenceDegrees(curveRef);
        
        // Update UI values to reflect what sensitivity changed
        m_deadDeg = deadZone;
        m_curveK = curveK;
        m_curveP = curveP;
        m_curveRefDeg = curveRef;
        
        // Reset the flag
        m_sensitivityChanged = false;
    } else {
        // Use individual advanced settings (don't override with sensitivity)
        m_headTrackingManager->SetFilterMinimumCutoff(m_headTrackingManager->m_filterMinimumCutoff);
        m_headTrackingManager->SetFilterBeta(m_headTrackingManager->m_filterBeta);
        m_headTrackingManager->SetDeadZoneDegrees(m_deadDeg);
        m_headTrackingManager->SetResponseCurveK(m_curveK);
        m_headTrackingManager->SetResponseCurveP(m_curveP);
        m_headTrackingManager->SetResponseCurveReferenceDegrees(m_curveRefDeg);
    }
    
    // Debug logging
    NPLLogger::Info("Sensitivity: " + std::to_string(m_sensitivity) + 
                   " -> Cutoff: " + std::to_string(m_headTrackingManager->m_filterMinimumCutoff) + 
                   " Beta: " + std::to_string(m_headTrackingManager->m_filterBeta) +
                   " DeadZone: " + std::to_string(m_deadDeg) + "°" +
                   " CurveK: " + std::to_string(m_curveK) +
                   " CurveP: " + std::to_string(m_curveP) +
                   " CurveRef: " + std::to_string(m_curveRefDeg) + "°");
    
    // Apply maximum angles (not affected by sensitivity)
    m_headTrackingManager->SetMaximumYawDegrees(m_maxYawDeg);
    m_headTrackingManager->SetMaximumRollDegrees(m_maxRollDeg);      // UI Column 2 = Roll
    m_headTrackingManager->SetMaximumPitchDegrees(m_maxPitchDeg);    // UI Column 3 = Pitch
    
    // Update sensitivity in head tracking manager
    m_headTrackingManager->m_sensitivity = m_sensitivity;
    m_headTrackingManager->SetInitializeCenterFromFirstPacket(m_initCenterFromFirstPacket);
    
    // Update UI values to reflect what sensitivity changed
    m_deadDeg = m_headTrackingManager->m_deadZoneDegrees;
    m_curveK = m_headTrackingManager->m_responseCurveK;
    m_curveP = m_headTrackingManager->m_responseCurveP;
    m_curveRefDeg = m_headTrackingManager->m_responseCurveReferenceDegrees;
    
    // Update UDP port if changed
    if (m_port != m_headTrackingManager->m_udpPort) {
        m_headTrackingManager->m_udpPort = m_port;
        m_headTrackingManager->RestartNetwork();
    }
    
    // Filter parameters are now set directly above
}

void NPLSettingsWindow::UpdateStatus() {
    if (!m_headTrackingManager) return;
    
    m_packetCount = m_headTrackingManager->GetTotalPacketCount();
    m_centerValid = m_headTrackingManager->IsRecenterQuaternionValid();
    m_currentYaw = m_headTrackingManager->GetCurrentYaw();
    m_currentPitch = m_headTrackingManager->GetCurrentPitch();
    m_currentRoll = m_headTrackingManager->GetCurrentRoll();
}
