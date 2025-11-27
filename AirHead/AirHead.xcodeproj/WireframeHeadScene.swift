import SwiftUI

// A simple wireframe scene: a stylized head & shoulders in front of a wrap-around display.
// The blue rectangle represents the user's current viewport; it moves with AirPods orientation.
struct WireframeHeadScene: View {
    @EnvironmentObject var headposeData: HeadposeDataModel

    var body: some View {
        GeometryReader { geo in
            ZStack {
                // Background
                Color(nsColor: .windowBackgroundColor)
                    .ignoresSafeArea()

                // Wrap-around display (wireframe arc)
                WireframeWrapDisplay()
                    .stroke(style: StrokeStyle(lineWidth: 1.5, lineCap: .round, lineJoin: .round, dash: [4, 4]))
                    .foregroundStyle(.gray.opacity(0.7))

                // Head & shoulders wireframe
                WireframeHeadAndShoulders()
                    .stroke(style: StrokeStyle(lineWidth: 1.5, lineCap: .round, lineJoin: .round))
                    .foregroundStyle(.gray.opacity(0.9))

                // Blue viewport rectangle moving along the display
                ViewportIndicator()
                    .environmentObject(headposeData)
            }
            .padding(24)
        }
    }
}

private struct WireframeWrapDisplay: Shape {
    func path(in rect: CGRect) -> Path {
        var p = Path()
        let w = rect.width
        let h = rect.height
        let radius = min(w, h) * 0.6
        let center = CGPoint(x: rect.midX, y: rect.midY + h * 0.05)

        // Draw a large arc to represent a wrap-around display
        p.addArc(center: center, radius: radius, startAngle: .degrees(210), endAngle: .degrees(-30), clockwise: true)
        // Add subtle horizontal guide lines
        for i in 1...4 {
            let y = center.y + CGFloat(i) * (radius * -0.12)
            let start = CGPoint(x: center.x - radius * 0.95, y: y)
            let end = CGPoint(x: center.x + radius * 0.95, y: y)
            p.move(to: start)
            p.addLine(to: end)
        }
        return p
    }
}

private struct WireframeHeadAndShoulders: Shape {
    func path(in rect: CGRect) -> Path {
        var p = Path()
        let w = rect.width
        let h = rect.height
        let center = CGPoint(x: rect.midX, y: rect.midY - h * 0.1)
        let headR = min(w, h) * 0.08
        let shoulderW = headR * 3.2

        // Head circle
        p.addArc(center: center, radius: headR, startAngle: .degrees(0), endAngle: .degrees(360), clockwise: false)

        // Neck lines
        p.move(to: CGPoint(x: center.x - headR * 0.4, y: center.y - headR))
        p.addLine(to: CGPoint(x: center.x - headR * 0.6, y: center.y - headR * 1.8))
        p.move(to: CGPoint(x: center.x + headR * 0.4, y: center.y - headR))
        p.addLine(to: CGPoint(x: center.x + headR * 0.6, y: center.y - headR * 1.8))

        // Shoulders
        let baseY = center.y - headR * 1.8
        p.move(to: CGPoint(x: center.x - shoulderW/2, y: baseY))
        p.addQuadCurve(to: CGPoint(x: center.x + shoulderW/2, y: baseY), control: CGPoint(x: center.x, y: baseY - headR * 0.6))

        return p
    }
}

private struct ViewportIndicator: View {
    @EnvironmentObject var headposeData: HeadposeDataModel

    var body: some View {
        GeometryReader { geo in
            let size = geo.size

            // Map AirPods orientation to a position along the wrap-around display.
            let (yawNorm, pitchNorm) = normalizedYawPitch()

            // Compute viewport rectangle in scene coordinates.
            let displayRadius = min(size.width, size.height) * 0.6
            let center = CGPoint(x: size.width/2, y: size.height/2 + size.height * 0.05)

            // Map yaw to arc angle across -150º..+150º (wrap-around span)
            let angle = Angle.degrees(-150 + 300 * yawNorm)
            let arcPoint = CGPoint(
                x: center.x + CGFloat(cos(angle.radians)) * displayRadius,
                y: center.y + CGFloat(sin(angle.radians)) * displayRadius
            )

            // Map pitch to vertical offset within a small band
            let vOffset = CGFloat((pitchNorm - 0.5) * 120) // pixels up/down

            let viewportSize = CGSize(width: max(60, displayRadius * 0.18), height: max(40, displayRadius * 0.12))
            let viewportRect = CGRect(
                x: arcPoint.x - viewportSize.width/2,
                y: arcPoint.y - viewportSize.height/2 + vOffset,
                width: viewportSize.width,
                height: viewportSize.height
            )

            RoundedRectangle(cornerRadius: 6)
                .stroke(Color.blue, lineWidth: 2)
                .background(
                    RoundedRectangle(cornerRadius: 6)
                        .fill(Color.blue.opacity(0.08))
                )
                .frame(width: viewportSize.width, height: viewportSize.height)
                .position(x: viewportRect.midX, y: viewportRect.midY)
                .animation(.easeOut(duration: 0.12), value: yawNorm)
                .animation(.easeOut(duration: 0.12), value: pitchNorm)
        }
    }

    // Returns yaw and pitch normalized to 0..1 where 0.5 is neutral.
    private func normalizedYawPitch() -> (Double, Double) {
        guard let q = headposeData.quaternion else {
            return (0.5, 0.5)
        }
        // Convert quaternion to Euler angles (yaw, pitch, roll)
        let e = euler(from: q)

        // Clamp/normalize to a reasonable range: yaw [-90º, +90º], pitch [-45º, +45º]
        let yaw = max(-.pi/2, min(.pi/2, e.yaw))
        let pitch = max(-.pi/4, min(.pi/4, e.pitch))

        let yawNorm = (yaw + .pi/2) / (.pi)
        let pitchNorm = (pitch + .pi/4) / (.pi/2)
        return (yawNorm, pitchNorm)
    }

    private func euler(from q: (w: Double, x: Double, y: Double, z: Double)) -> (yaw: Double, pitch: Double, roll: Double) {
        // Standard aerospace sequence (yaw-Z, pitch-Y, roll-X)
        let sinr_cosp = 2 * (q.w * q.x + q.y * q.z)
        let cosr_cosp = 1 - 2 * (q.x * q.x + q.y * q.y)
        let roll = atan2(sinr_cosp, cosr_cosp)

        let sinp = 2 * (q.w * q.y - q.z * q.x)
        let pitch: Double
        if abs(sinp) >= 1 {
            pitch = copysign(.pi / 2, sinp)
        } else {
            pitch = asin(sinp)
        }

        let siny_cosp = 2 * (q.w * q.z + q.x * q.y)
        let cosy_cosp = 1 - 2 * (q.y * q.y + q.z * q.z)
        let yaw = atan2(siny_cosp, cosy_cosp)

        return (yaw, pitch, roll)
    }
}
