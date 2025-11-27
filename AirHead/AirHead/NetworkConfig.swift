import Foundation

/// Network configuration constants for AirHead helper app
enum NetworkConfig {
    /// Default UDP port for sending head pose data
    static let defaultUdpPort: UInt16 = 49011
    
    /// Default UDP host (localhost)
    static let defaultUdpHost: String = "127.0.0.1"
    
    /// TCP port for termination endpoint
    static let terminationPort: UInt16 = 49111
    
    /// Log interval in seconds for periodic status updates
    static let logInterval: TimeInterval = 1.0
    
    /// Quaternion normalization tolerance (must be between 0.9 and 1.1 to be valid)
    static let quaternionMinNorm: Double = 0.9
    static let quaternionMaxNorm: Double = 1.1
}


