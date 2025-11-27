import SwiftUI
import AppKit

/// Adds a standard App menu with About and Quit items, plus a minimal File menu.
struct AppMenuCommands: Commands {
    var body: some Commands {
        CommandGroup(replacing: .appInfo) {
            Button("About AirHead") {
                let icon = NSApplication.shared.applicationIconImage ?? NSImage()
                NSApp.orderFrontStandardAboutPanel(options: [.applicationIcon: icon])
                NSApp.activate(ignoringOtherApps: true)
            }
        }

        CommandGroup(replacing: .appTermination) {
            Button("Quit AirHead") {
                NSApp.terminate(nil)
            }
            .keyboardShortcut("q", modifiers: [.command])
        }

        CommandMenu("File") {
            Button("Close Window") {
                NSApp.keyWindow?.performClose(nil)
            }
            .keyboardShortcut("w", modifiers: [.command])
        }
    }
}
