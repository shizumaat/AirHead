/**
 * @file plugin.cpp
 * @brief AirHead X-Plane Plugin - Clean Entry/Exit Points
 * 
 * This file contains only the essential X-Plane plugin entry and exit points.
 * All functionality is delegated to appropriate manager classes.
 */

// Ensure modern APIs are visible before including headers
#ifndef XPLM300
#define XPLM300 1
#endif
#ifndef XPLM200
#define XPLM200 1
#endif

// X-Plane SDK Headers
#include "XPLMDisplay.h"
#include "XPLMGraphics.h"
#include "XPLMProcessing.h"
#include "XPLMPlugin.h"
#include "XPLMUtilities.h"
#include "XPLMDataAccess.h"
#include "XPLMMenus.h"

// Local Headers
#include "NPLHeadTrackingManager.h"
#include "NPLSettingsWindow.h"
#include "NPLLogger.h"

// =======================================================================
// Global Variables
// =======================================================================

static std::unique_ptr<NPLHeadTrackingManager> g_headTrackingManager = nullptr;
static std::unique_ptr<NPLSettingsWindow> g_settingsWindow = nullptr;
static XPLMMenuID g_airHeadMenu = nullptr;
static int g_settingsMenuItem = -1;
static XPLMCommandRef g_toggleSettingsCommand = nullptr;

// Menu handler function
static void AirHeadMenuHandler([[maybe_unused]] void* menuRef, [[maybe_unused]] void* itemRef) {
    NPLLogger::Info("AirHead menu handler called");
    if (g_settingsWindow) {
        if (g_settingsWindow->IsVisible()) {
            NPLLogger::Info("Hiding settings window");
            g_settingsWindow->Hide();
        } else {
            NPLLogger::Info("Showing settings window");
            g_settingsWindow->Show();
        }
    } else {
        NPLLogger::Error("Settings window is null in menu handler");
    }
}

// Toggle command handler
static int ToggleSettingsCommandHandler([[maybe_unused]] XPLMCommandRef command, XPLMCommandPhase phase, [[maybe_unused]] void* refcon) {
    
    if (phase == xplm_CommandBegin) {
        if (g_settingsWindow) {
            if (g_settingsWindow->IsVisible()) {
                g_settingsWindow->Hide();
                NPLLogger::Info("Settings window hidden via command");
            } else {
                g_settingsWindow->Show();
                NPLLogger::Info("Settings window shown via command");
            }
        }
    }
    return 1;
}

// =======================================================================
// Plugin Entry Points
// =======================================================================

#if defined(__APPLE__)
  #define AIRHEAD_EXPORT extern "C" __attribute__((visibility("default")))
#else
  #define AIRHEAD_EXPORT extern "C"
#endif

/**
 * @brief Plugin start entry point
 * @param name Plugin name buffer
 * @param sig Plugin signature buffer  
 * @param desc Plugin description buffer
 * @return 1 if successful, 0 if failed
 */
AIRHEAD_EXPORT int XPluginStart(char *name, char *sig, char *desc) {
    // Set plugin information
    std::strcpy(name, "AirHead");
    std::strcpy(sig,  "com.novemberlima.airhead");
    std::strcpy(desc, "Cockpit head tracking via pilot head datarefs.");
    
    // Enable debug logging immediately
    NPLLogger::SetLevel(NPLLogger::Level::Debug);
    NPLLogger::Info("AirHead plugin starting...");
    NPLLogger::Debug("Debug logging enabled");
    
    // Enable native widget windows for modern UI features
    XPLMEnableFeature("XPLM_USE_NATIVE_WIDGET_WINDOWS", 1);
    
    // Initialize head tracking manager
    g_headTrackingManager = std::make_unique<NPLHeadTrackingManager>();
    if (!g_headTrackingManager->Initialize()) {
        NPLLogger::Error("Failed to initialize head tracking manager");
        return 0;
    }
    
    // Initialize settings window
    g_settingsWindow = std::make_unique<NPLSettingsWindow>(g_headTrackingManager.get());
    NPLLogger::Info("Simple settings window initialized");
    
    // Create AirHead submenu in Plugins menu
    NPLLogger::Info("Creating AirHead menu...");
    XPLMMenuID pluginsMenu = XPLMFindPluginsMenu();
    if (pluginsMenu) {
        int itemIndex = XPLMAppendMenuItem(pluginsMenu, "AirHead", nullptr, 0);
        g_airHeadMenu = XPLMCreateMenu("AirHead", pluginsMenu, itemIndex, AirHeadMenuHandler, nullptr);
        if (g_airHeadMenu) {
            NPLLogger::Info("AirHead menu created successfully");
            g_settingsMenuItem = XPLMAppendMenuItem(g_airHeadMenu, "Settings", nullptr, 0);
            NPLLogger::Info("Settings menu item added");
        } else {
            NPLLogger::Error("Failed to create AirHead submenu");
        }
    } else {
        NPLLogger::Error("Plugins menu not available");
    }
    
    // Create toggle settings command
    g_toggleSettingsCommand = XPLMCreateCommand("airhead/toggle_settings", "Toggle AirHead Settings Window");
    if (g_toggleSettingsCommand) {
        XPLMRegisterCommandHandler(g_toggleSettingsCommand, ToggleSettingsCommandHandler, 1, nullptr);
        NPLLogger::Info("Toggle settings command created");
    } else {
        NPLLogger::Error("Failed to create toggle settings command");
    }
    
    NPLLogger::Info("Plugin started successfully");
    return 1;
}

/**
 * @brief Plugin stop entry point
 */
AIRHEAD_EXPORT void XPluginStop(void) {
    // Stop head tracking
    if (g_headTrackingManager) {
        g_headTrackingManager->Stop();
    }
    
    // Clean up settings window
    if (g_settingsWindow) {
        g_settingsWindow.reset();
    }
    
    // Clean up head tracking manager
    if (g_headTrackingManager) {
        g_headTrackingManager->Cleanup();
        g_headTrackingManager.reset();
    }
    
    // Clean up menu
    if (g_airHeadMenu) {
        XPLMDestroyMenu(g_airHeadMenu);
        g_airHeadMenu = nullptr;
    }
    g_settingsMenuItem = -1;
    
    NPLLogger::Info("Plugin stopped");
}

/**
 * @brief Plugin enable entry point
 * @return 1 if successful, 0 if failed
 */
AIRHEAD_EXPORT int XPluginEnable(void) {
    if (g_headTrackingManager) {
        g_headTrackingManager->Start();
    }
    
    NPLLogger::Info("Plugin enabled");
    return 1;
}

/**
 * @brief Plugin disable entry point
 */
AIRHEAD_EXPORT void XPluginDisable(void) {
    if (g_headTrackingManager) {
        g_headTrackingManager->Stop();
    }
    
    if (g_settingsWindow) {
        g_settingsWindow->Hide();
    }
    
    NPLLogger::Info("Plugin disabled");
}

/**
 * @brief Plugin message handler (not used)
 */
AIRHEAD_EXPORT void XPluginReceiveMessage(XPLMPluginID, int, void*) {
    // Not used
}
