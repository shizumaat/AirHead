import Foundation
import CoreMotion
import Combine

@MainActor class HeadposeDataModel: ObservableObject {
    @Published var quaternion: (w: Double, x: Double, y: Double, z: Double)?
    @Published var rotationRate: (x: Double, y: Double, z: Double)?
    @Published var userAcceleration: (x: Double, y: Double, z: Double)?
    @Published var gravity: (x: Double, y: Double, z: Double)?
    @Published var isAvailable: Bool = false
    @Published var isStreaming: Bool = false
    @Published var lastUpdate: Date?
    @Published var statusMessage: String = "Waiting for AirPods data..."
}

