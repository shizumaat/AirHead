import Foundation
import AppKit
import Network
import os.log

/// Provides multiple ways to terminate the headless app from external controllers.
/// - Distributed notification: post name "com.novemberlima.airhead.terminate"
/// - Local TCP control: connect to 127.0.0.1:49111 and send "QUIT\n"
/// - Programmatic: call TerminationEndpoints.shared.requestTerminate()
final class TerminationEndpoints {
    static let shared = TerminationEndpoints()

    private var listener: NWListener?
    private let queue = DispatchQueue(label: "com.airhead.control", qos: .utility)
    private let logger = Logger(subsystem: "com.novemberlima.airhead", category: "TerminationEndpoints")
    
    // Rate limiting for termination requests
    private var lastTerminationTime: Date = .distantPast
    private let terminationRateLimit: TimeInterval = 1.0 // Minimum 1 second between terminations
    private let maxConnections: Int = 5
    private var activeConnections: Int = 0
    private let connectionsLock = NSLock()

    private init() {}

    /// Start all termination endpoints
    func start() {
        startDistributedNotificationListener()
        startTcpListener()
    }

    /// Request app termination (with rate limiting)
    func requestTerminate() {
        let now = Date()
        guard now.timeIntervalSince(lastTerminationTime) >= terminationRateLimit else {
            logger.warning("Termination rate limit exceeded, ignoring request")
            return
        }
        lastTerminationTime = now
        
        logger.info("Termination requested")
        DispatchQueue.main.async { NSApp.terminate(nil) }
    }

    // MARK: Distributed Notification
    private func startDistributedNotificationListener() {
        let center = DistributedNotificationCenter.default()
        // Use reverse DNS naming for better security
        let notificationName = Notification.Name("com.novemberlima.airhead.terminate")
        center.addObserver(
            forName: notificationName,
            object: nil,
            queue: .main
        ) { [weak self] notification in
            self?.logger.info("Received termination notification: \(notification.name.rawValue)")
            self?.requestTerminate()
        }
        logger.info("Distributed notification listener started for: \(notificationName.rawValue)")
    }

    // MARK: TCP Listener
    private func startTcpListener() {
        // Make port configurable via environment variable
        let port = UInt16(ProcessInfo.processInfo.environment["AIRHEAD_TERMINATION_PORT"] ?? String(NetworkConfig.terminationPort)) ?? NetworkConfig.terminationPort
        
        do {
            let params = NWParameters.tcp
            params.allowLocalEndpointReuse = true
            let endpointPort = NWEndpoint.Port(rawValue: port) ?? NWEndpoint.Port(rawValue: NetworkConfig.terminationPort)!
            let listener = try NWListener(using: params, on: endpointPort)
            self.listener = listener
            
            listener.newConnectionHandler = { [weak self] conn in
                self?.handle(connection: conn)
            }
            
            listener.start(queue: queue)
            logger.info("TCP termination listener started on port \(port)")
        } catch {
            logger.error("TCP termination listener failed to start on port \(port): \(error.localizedDescription)")
            logger.info("Plugin can still use distributed notifications for termination")
        }
    }

    private func handle(connection: NWConnection) {
        connectionsLock.lock()
        defer { connectionsLock.unlock() }
        
        guard activeConnections < self.maxConnections else {
            logger.warning("Maximum connections (\(self.maxConnections)) reached, rejecting new connection")
            connection.cancel()
            return
        }
        
        activeConnections += 1
        connection.start(queue: queue)
        receive(on: connection)
    }

    private func receive(on connection: NWConnection) {
        connection.receive(minimumIncompleteLength: 1, maximumLength: 1024) { [weak self] data, _, isComplete, error in
            guard let self = self else {
                connection.cancel()
                return
            }
            
            if let error = error {
                self.logger.error("TCP receive error: \(error.localizedDescription)")
                self.closeConnection(connection)
                return
            }
            
            if let data = data, let text = String(data: data, encoding: .utf8) {
                // Validate command format - must be exactly "QUIT\n" or "QUIT\r\n"
                let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
                if trimmed == "QUIT" {
                    self.logger.info("Received QUIT command via TCP")
                    self.requestTerminate()
                    self.closeConnection(connection)
                    return
                } else {
                    self.logger.warning("Received invalid command: \(trimmed)")
                }
            }
            
            if isComplete == false && error == nil {
                self.receive(on: connection)
            } else {
                self.closeConnection(connection)
            }
        }
    }
    
    private func closeConnection(_ connection: NWConnection) {
        connectionsLock.lock()
        activeConnections = max(0, activeConnections - 1)
        connectionsLock.unlock()
        connection.cancel()
    }
}
