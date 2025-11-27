import Foundation
import Network
import os.log

/// Handles UDP transmission of head pose data to the X-Plane plugin
final class UdpSender {
    private let connection: NWConnection
    private var isReady: Bool = false
    private let logger = Logger(subsystem: "com.novemberlima.airhead", category: "UdpSender")
    
    /// Initialize UDP sender with host and port
    /// - Parameters:
    ///   - host: Target host (default: 127.0.0.1)
    ///   - port: Target port (default: 49011)
    init(host: String, port: UInt16) {
        guard let endpointPort = NWEndpoint.Port(rawValue: port) else {
            fatalError("Invalid UDP port: \(port)")
        }
        
        self.connection = NWConnection(
            host: NWEndpoint.Host(host),
            port: endpointPort,
            using: .udp
        )
        
        // Monitor connection state
        connection.stateUpdateHandler = { [weak self] state in
            guard let self = self else { return }
            switch state {
            case .ready:
                self.isReady = true
                self.logger.info("UDP connection ready to \(host):\(port)")
            case .waiting(let error):
                self.logger.warning("UDP connection waiting: \(error.localizedDescription)")
            case .failed(let error):
                self.isReady = false
                self.logger.error("UDP connection failed: \(error.localizedDescription)")
            case .cancelled:
                self.isReady = false
                self.logger.info("UDP connection cancelled")
            default:
                break
            }
        }
        
        connection.start(queue: .global(qos: .userInteractive))
    }
    
    /// Send data via UDP
    /// - Parameter data: Data to send
    func send(data: Data) {
        guard isReady else {
            logger.warning("UDP connection not ready, dropping packet")
            return
        }
        
        connection.send(content: data, completion: .contentProcessed { [weak self] error in
            if let error = error {
                self?.logger.error("UDP send error: \(error.localizedDescription)")
            }
        })
    }
    
    /// Check if connection is ready
    var ready: Bool { isReady }
}
