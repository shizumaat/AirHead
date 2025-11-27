import Foundation
import CoreMotion
import AppKit
import os.log

/// Streams head motion data from AirPods to X-Plane plugin via UDP
final class HeadposeStreamer {
    private let motion = CMHeadphoneMotionManager()
    private let sender: UdpSender
    private let udpHost: String
    private let udpPort: UInt16
    weak var dataModel: HeadposeDataModel?
    private let logger = Logger(subsystem: "com.novemberlima.airhead", category: "HeadposeStreamer")
    
    // Thread-safe sample counting
    private let sampleCountLock = NSLock()
    private var _sampleCount: Int = 0
    private var sampleCount: Int {
        get {
            sampleCountLock.lock()
            defer { sampleCountLock.unlock() }
            return _sampleCount
        }
        set {
            sampleCountLock.lock()
            defer { sampleCountLock.unlock() }
            _sampleCount = newValue
        }
    }
    
    private let logLock = NSLock()
    private var _lastLog: Date = .distantPast
    private var lastLog: Date {
        get {
            logLock.lock()
            defer { logLock.unlock() }
            return _lastLog
        }
        set {
            logLock.lock()
            defer { logLock.unlock() }
            _lastLog = newValue
        }
    }
    
    // Thread-safe streaming state (accessed from main queue)
    private let streamingLock = NSLock()
    private var _shouldStream: Bool = true
    private var shouldStream: Bool {
        get {
            streamingLock.lock()
            defer { streamingLock.unlock() }
            return _shouldStream
        }
        set {
            streamingLock.lock()
            defer { streamingLock.unlock() }
            _shouldStream = newValue
        }
    }
    
    // Retry configuration
    private var retryTimer: Timer?
    private let retryInterval: TimeInterval = 5.0
    private var isRetrying: Bool = false

    /// Initialize head pose streamer
    /// - Parameter dataModel: Optional data model to update with motion data
    init(dataModel: HeadposeDataModel?) {
        self.dataModel = dataModel
        
        // Make network configuration configurable via environment variables
        self.udpHost = ProcessInfo.processInfo.environment["AIRHEAD_UDP_HOST"] ?? NetworkConfig.defaultUdpHost
        let envPort = ProcessInfo.processInfo.environment["AIRHEAD_UDP_PORT"]
        self.udpPort = envPort.flatMap { UInt16($0) } ?? NetworkConfig.defaultUdpPort
        
        self.sender = UdpSender(host: udpHost, port: udpPort)
    }

    /// Start streaming head motion data
    /// Automatically retries if motion is not immediately available
    func start() {
        // Cancel any existing retry timer
        DispatchQueue.main.async { [weak self] in
            self?.retryTimer?.invalidate()
            self?.retryTimer = nil
            self?.isRetrying = false
        }
        
        guard motion.isDeviceMotionAvailable else {
            logger.warning("Headphone motion not available")
            DispatchQueue.main.async { [weak self] in
                guard let self = self else { return }
                self.dataModel?.isAvailable = false
                self.dataModel?.isStreaming = false
                self.dataModel?.statusMessage = "Headphone motion not available - will retry..."
            }
            scheduleRetry()
            return
        }
        
        motion.startDeviceMotionUpdates(to: .main) { [weak self] dm, err in
            guard let self = self else { return }
            
            if let err = err {
                self.logger.error("Headphone motion error: \(err.localizedDescription)")
                DispatchQueue.main.async {
                    self.dataModel?.isStreaming = false
                    self.dataModel?.statusMessage = "Motion error: \(err.localizedDescription)"
                }
                return
            }
            
            guard let dm = dm else { return }
            
            DispatchQueue.main.async {
                self.dataModel?.isAvailable = true
                self.dataModel?.isStreaming = self.shouldStream
                self.dataModel?.lastUpdate = Date()
            }
            
            self.send(dm: dm)
        }
        
        logger.info("Headpose streaming started. Sending UDP to \(self.udpHost):\(self.udpPort)")
    }

    /// Stop streaming head motion data
    /// Ensures all resources are cleaned up properly
    func stop() {
        // Cancel retry timer
        DispatchQueue.main.async { [weak self] in
            self?.retryTimer?.invalidate()
            self?.retryTimer = nil
        }
        
        // Stop motion updates (prevents memory leaks)
        motion.stopDeviceMotionUpdates()
        
        logger.info("Headpose streaming stopped and cleaned up")
    }
    
    /// Enable or disable streaming (pauses packet sending but keeps motion updates)
    /// - Parameter enabled: True to enable streaming, false to pause
    func setStreamingEnabled(_ enabled: Bool) {
        let wasStreaming = shouldStream
        shouldStream = enabled
        logger.info("Headpose streaming \(enabled ? "enabled" : "disabled") (was: \(wasStreaming))")
        
        // Update data model immediately
        DispatchQueue.main.async { [weak self] in
            self?.dataModel?.isStreaming = enabled
            self?.dataModel?.statusMessage = enabled ? "Receiving Telemetry from AirPods" : "Paused - X-Plane not focused"
        }
    }
    
    /// Schedule a retry if motion is not available
    private func scheduleRetry() {
        guard !isRetrying else { return }
        isRetrying = true
        
        logger.info("Scheduling retry in \(self.retryInterval) seconds")
        DispatchQueue.main.async { [weak self] in
            guard let self = self else { return }
            self.retryTimer = Timer.scheduledTimer(withTimeInterval: self.retryInterval, repeats: false) { [weak self] _ in
                guard let self = self else { return }
                self.isRetrying = false
                self.logger.info("Retrying to start headphone motion...")
                self.start()
            }
        }
    }

    /// Send motion data as UDP packet
    /// - Parameter dm: Device motion data from CoreMotion
    private func send(dm: CMDeviceMotion) {
        let q = dm.attitude.quaternion
        
        // Validate quaternion before processing
        let norm = sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z)
        guard norm >= NetworkConfig.quaternionMinNorm && 
              norm <= NetworkConfig.quaternionMaxNorm &&
              q.w.isFinite && q.x.isFinite && q.y.isFinite && q.z.isFinite else {
            logger.warning("Invalid quaternion detected (norm=\(norm)), skipping packet")
            return
        }
        
        // Update data model with validated quaternion
        DispatchQueue.main.async { [weak self] in
            self?.dataModel?.quaternion = (w: q.w, x: q.x, y: q.y, z: q.z)
            self?.dataModel?.rotationRate = (x: dm.rotationRate.x, y: dm.rotationRate.y, z: dm.rotationRate.z)
            self?.dataModel?.userAcceleration = (x: dm.userAcceleration.x, y: dm.userAcceleration.y, z: dm.userAcceleration.z)
            self?.dataModel?.gravity = (x: dm.gravity.x, y: dm.gravity.y, z: dm.gravity.z)
        }
        
        // Check if streaming is enabled
        guard shouldStream else { return }
        
        // Periodic logging (reduced in production)
        #if DEBUG
        sampleCount += 1
        let now = Date()
        if now.timeIntervalSince(lastLog) >= NetworkConfig.logInterval {
            lastLog = now
            let count = sampleCount
            logger.debug("Headpose stream: q=(w:\(q.w, specifier: "%.3f") x:\(q.x, specifier: "%.3f") y:\(q.y, specifier: "%.3f") z:\(q.z, specifier: "%.3f")) samples=\(count)")
        }
        #else
        // Minimal logging in release builds
        sampleCount += 1
        #endif
        
        // Send UDP packet
        var pkt = PosePacketV2(
            magic: 0x32444548,  // 'HED2' for version 2
            sizeBytes: 104,     // Size of PosePacketV2
            monotonicNs: HeadposeStreamer.nowNs(),
            qw: q.w, qx: q.x, qy: q.y, qz: q.z,
            wx: dm.rotationRate.x, wy: dm.rotationRate.y, wz: dm.rotationRate.z,
            uax: dm.userAcceleration.x, uay: dm.userAcceleration.y, uaz: dm.userAcceleration.z,
            gx: dm.gravity.x, gy: dm.gravity.y, gz: dm.gravity.z
        )
        
        withUnsafeBytes(of: &pkt) { raw in
            sender.send(data: Data(raw))
        }
    }

    /// Get current monotonic time in nanoseconds
    /// - Returns: Monotonic timestamp in nanoseconds
    static func nowNs() -> UInt64 {
        var time = timespec()
        clock_gettime(CLOCK_MONOTONIC_RAW, &time)
        return UInt64(time.tv_sec) * 1_000_000_000 + UInt64(time.tv_nsec)
    }
}

/// Version 2 pose packet structure for UDP transmission
/// Contains quaternion orientation, rotation rate, user acceleration, and gravity
struct PosePacketV2 {
    var magic: UInt32        // 'HED2' = 0x32444548
    var sizeBytes: UInt32    // sizeof(PosePacketV2) = 104
    var monotonicNs: UInt64  // CLOCK_MONOTONIC
    var qw: Double; var qx: Double; var qy: Double; var qz: Double  // unit quaternion
    var wx: Double; var wy: Double; var wz: Double                 // angular velocity (rad/s)
    var uax: Double; var uay: Double; var uaz: Double              // user acceleration (m/s²)
    var gx: Double; var gy: Double; var gz: Double                 // gravity vector (m/s²)
}
