import AppKit
import SwiftUI

/// A tiny utility that procedurally draws a crisp, vector-based app icon at runtime.
/// This avoids having to manage .xcassets for the prototype and gives the app a distinct Dock icon.
final class IconFactory {
    func makeAppIcon(size: CGFloat = 512) -> NSImage {
        let image = NSImage(size: NSSize(width: size, height: size))
        image.lockFocus()

        // Background gradient circle
        let rect = NSRect(x: 0, y: 0, width: size, height: size)
        let circlePath = NSBezierPath(ovalIn: rect.insetBy(dx: size * 0.06, dy: size * 0.06))

        let gradient = NSGradient(colors: [
            NSColor.systemTeal.blended(withFraction: 0.25, of: .systemBlue)!,
            NSColor.systemIndigo
        ])
        gradient?.draw(in: circlePath, relativeCenterPosition: NSPoint(x: 0, y: 0.2))

        // Inner symbol: stylized "head pose" glyph using two arcs and a dot
        NSColor.white.withAlphaComponent(0.95).setStroke()
        NSColor.white.withAlphaComponent(0.98).setFill()

        let lineWidth = size * 0.06

        // Head outline (arc)
        let headRect = rect.insetBy(dx: size * 0.28, dy: size * 0.28)
        let headPath = NSBezierPath()
        headPath.appendArc(withCenter: NSPoint(x: rect.midX, y: rect.midY), radius: headRect.width * 0.9, startAngle: 210, endAngle: 330, clockwise: false)
        headPath.lineWidth = lineWidth
        headPath.lineCapStyle = .round
        headPath.stroke()

        // Nose/face direction (short arc)
        let facePath = NSBezierPath()
        facePath.appendArc(withCenter: NSPoint(x: rect.midX + size * 0.1, y: rect.midY + size * 0.03), radius: headRect.width * 0.45, startAngle: 340, endAngle: 20, clockwise: false)
        facePath.lineWidth = lineWidth * 0.75
        facePath.lineCapStyle = .round
        facePath.stroke()

        // Focus dot
        let dotSize = size * 0.08
        let dotRect = NSRect(x: rect.midX + size * 0.22 - dotSize/2, y: rect.midY + size * 0.05 - dotSize/2, width: dotSize, height: dotSize)
        let dotPath = NSBezierPath(ovalIn: dotRect)
        dotPath.fill()

        image.unlockFocus()
        return image
    }
}
