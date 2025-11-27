import SwiftUI
import AppKit
import os.log

/// Main application delegate for AirHead helper app
final class AppDelegate: NSObject, NSApplicationDelegate {
    private var streamer: HeadposeStreamer?
    private let model = HeadposeDataModel()
    private var workspaceObserver: NSObjectProtocol?
    private var isXPlaneFocused: Bool = true
    private let logger = Logger(subsystem: "com.novemberlima.airhead", category: "AppDelegate")

    /// Called when application finishes launching
    func applicationDidFinishLaunching(_ notification: Notification) {
        logger.info("AirHead app starting...")
        
        // Run as a headless accessory app: no Dock icon, no menu bar, no windows
        NSApp.setActivationPolicy(.accessory)
        TerminationEndpoints.shared.start()

        // Start streaming immediately; this app is launched by the plugin
        let s = HeadposeStreamer(dataModel: model)
        s.start()
        streamer = s
        
        // Set up focus detection immediately
        setupFocusDetection()
        
        logger.info("AirHead app started successfully")
    }
    
    /// Called when application is about to terminate
    func applicationWillTerminate(_ notification: Notification) {
        logger.info("AirHead app terminating")
        
        // Stop streaming
        streamer?.stop()
        streamer = nil
        
        // Clean up workspace observer
        if let observer = workspaceObserver {
            NSWorkspace.shared.notificationCenter.removeObserver(observer)
            workspaceObserver = nil
        }
    }
    
    /// Set up workspace observer for application focus detection
    private func setupFocusDetection() {
        // Set up workspace observer for application activation changes
        workspaceObserver = NSWorkspace.shared.notificationCenter.addObserver(
            forName: NSWorkspace.didActivateApplicationNotification,
            object: nil,
            queue: .main
        ) { [weak self] notification in
            self?.handleApplicationActivation(notification)
        }
    }
    
    /// Handle application activation notification to detect X-Plane focus
    /// - Parameter notification: Workspace notification about application activation
    private func handleApplicationActivation(_ notification: Notification) {
        guard let app = notification.userInfo?[NSWorkspace.applicationUserInfoKey] as? NSRunningApplication else {
            logger.warning("Failed to get app from notification")
            return
        }
        
        let wasFocused = isXPlaneFocused
        let bundleId = app.bundleIdentifier ?? "nil"
        isXPlaneFocused = (bundleId == "com.laminar-research.X-Plane")
        
        logger.debug("Application activated: '\(app.localizedName ?? "Unknown")' (bundle: '\(bundleId)') - X-Plane focused: \(self.isXPlaneFocused)")
        
        // Update streaming state if focus changed
        if wasFocused != self.isXPlaneFocused {
            logger.info("Focus changed from \(wasFocused) to \(self.isXPlaneFocused), updating streamer")
            streamer?.setStreamingEnabled(isXPlaneFocused)
        }
    }
}

@main
struct AirHeadApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate

    var body: some Scene {
        // No windows. Declare only a Settings scene to satisfy SwiftUI.
        Settings {
            EmptyView()
        }
    }
}
