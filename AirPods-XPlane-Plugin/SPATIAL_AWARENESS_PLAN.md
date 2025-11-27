# Spatial Awareness Implementation Guide

## Overview

This document outlines the proper approach to implement spatial awareness (position tracking) for the AirHead head tracking plugin. This feature will allow pilots to lean forward/backward, left/right, and up/down to move closer to instruments or adjust their viewing position in the cockpit.

## Current State (as of restoration)

### ✅ What's Ready
- **PosePacketV2**: UDP packet format includes user acceleration (uax, uay, uaz) and gravity (gx, gy, gz)
- **Data Reception**: ProcessPosePacketV2() receives and stores acceleration/gravity data
- **Data Storage**: Member variables for translation data (m_currentTranslationX/Y/Z, etc.)
- **Configuration**: m_translationSensitivityGain variable for user adjustment

### ❌ What Was Removed (Caused Issues)
- Direct acceleration → camera position mapping (too simplistic, caused crashes)
- Translation filters without proper integration
- Incorrect X-Plane datarefs (pilots_head_x/y/z may not be writable)

## Implementation Strategy

### Phase 1: Research X-Plane Camera System (CRITICAL)

**Goal**: Understand how X-Plane handles camera positioning and which datarefs are actually usable.

**Tasks**:
1. Test writable datarefs:
   - `sim/graphics/view/pilots_head_x` (forward/back in meters)
   - `sim/graphics/view/pilots_head_y` (up/down in meters)  
   - `sim/graphics/view/pilots_head_z` (left/right in meters)
   - Alternative: `sim/graphics/view/view_x/y/z`
   
2. Test in different view modes:
   - 3D cockpit view (primary use case)
   - Chase view
   - Tower view
   - Verify datarefs work or are no-op in each

3. Determine coordinate system:
   - Forward = positive or negative X?
   - Up = positive or negative Y?
   - Document the mapping clearly

**Success Criteria**: Can programmatically move camera position and return to center.

### Phase 2: Acceleration Integration

**Goal**: Convert acceleration data to position changes with drift correction.

**The Problem**:
- Raw acceleration cannot be directly used as position
- Must integrate: acceleration → velocity → position
- Requires drift correction (accelerometers drift over time)
- Need to handle gravity vs. user motion

**Approach**:
```cpp
// Pseudo-code for integration
class PositionIntegrator {
    double velocity_x, velocity_y, velocity_z;
    double position_x, position_y, position_z;
    double drift_correction_rate = 0.98; // Gradually return to center
    
    void update(double dt, double accel_x, double accel_y, double accel_z) {
        // Remove gravity component (using gravity vector from packet)
        double linear_accel_x = accel_x - gravity_x;
        double linear_accel_y = accel_y - gravity_y;
        double linear_accel_z = accel_z - gravity_z;
        
        // Integrate acceleration to velocity
        velocity_x += linear_accel_x * dt;
        velocity_y += linear_accel_y * dt;
        velocity_z += linear_accel_z * dt;
        
        // Apply drift correction (gradually decay velocity)
        velocity_x *= drift_correction_rate;
        velocity_y *= drift_correction_rate;
        velocity_z *= drift_correction_rate;
        
        // Integrate velocity to position
        position_x += velocity_x * dt;
        position_y += velocity_y * dt;
        position_z += velocity_z * dt;
        
        // Apply limits to prevent excessive movement
        position_x = clamp(position_x, -0.5, 0.5); // meters
        position_y = clamp(position_y, -0.3, 0.3);
        position_z = clamp(position_z, -0.5, 0.5);
    }
};
```

**Alternative: Kalman Filter**
- Consider using a Kalman filter for better drift correction
- Can fuse multiple sensor inputs (if available)
- More complex but more robust

### Phase 3: Filtering and Smoothing

**Goal**: Apply appropriate filtering to position data without introducing lag.

**Filter Selection**:
1. **One Euro Filter** (already used for rotation):
   - Good for reducing jitter while maintaining responsiveness
   - Parameters will need to be different from rotation filters
   - Suggested starting point: minCutoff=0.5, beta=0.01

2. **Alternative: Complementary Filter**:
   - Combines high-pass filtered acceleration with low-pass filtered position
   - Good for drift correction
   - `position = alpha * integrated_position + (1-alpha) * center_position`

**Implementation**:
```cpp
// Add to NPLHeadTrackingManager.h
OneEuroFilter m_translationXFilter;
OneEuroFilter m_translationYFilter;
OneEuroFilter m_translationZFilter;

// Add to constructor
, m_translationXFilter(1.0/120.0, 0.50, 0.010, 1.0)
, m_translationYFilter(1.0/120.0, 0.50, 0.010, 1.0)
, m_translationZFilter(1.0/120.0, 0.30, 0.005, 1.0)  // Z (up/down) more conservative
```

### Phase 4: Integration with Rotation Tracking

**Goal**: Ensure translation doesn't interfere with rotation tracking.

**Coordinate System Considerations**:
- Rotation happens in head-relative coordinates
- Translation should be applied in world/cockpit coordinates
- May need to rotate acceleration vector by current head orientation before integration

**Testing Strategy**:
1. Test translation alone (disable rotation temporarily)
2. Test rotation alone (current working state)
3. Test both together
4. Verify no interference or drift

### Phase 5: User Controls and Safety

**Goal**: Give users control and prevent disorientation.

**Configuration**:
```cpp
// Add to configuration
double m_translationSensitivityGain;  // Already exists: 0.5 default
double m_maxTranslationMeters;        // New: 0.5m default
bool m_enableTranslation;             // New: false by default
```

**Safety Features**:
1. **Maximum translation limits**: Prevent moving outside cockpit bounds
2. **Recenter functionality**: Reset position to center on recenter command
3. **Disable in external views**: Only work in cockpit view
4. **Enable/disable toggle**: Let users turn feature on/off
5. **Visual feedback**: Show current position offset in settings UI

### Phase 6: Settings UI

**Goal**: Add controls to settings window for translation features.

**UI Elements**:
```
[x] Enable Spatial Awareness
    Translation Sensitivity: [========|  ] 50%
    Max Distance: [====|    ] 0.5m
    Current Position:
      Forward/Back: +0.12m
      Left/Right:   -0.03m
      Up/Down:      +0.08m
    [Reset Position]
```

## Implementation Checklist

### Step 1: Foundation
- [ ] Research and document X-Plane camera datarefs
- [ ] Create test branch: `feature/spatial-awareness`
- [ ] Test dataref writability in cockpit view
- [ ] Document coordinate system mapping

### Step 2: Core Integration
- [ ] Implement PositionIntegrator class
- [ ] Add gravity compensation
- [ ] Add velocity integration with drift correction
- [ ] Test with synthetic data first

### Step 3: Filtering
- [ ] Add translation One Euro filters
- [ ] Tune filter parameters for smoothness
- [ ] Test filter performance with real AirPods data

### Step 4: X-Plane Integration
- [ ] Find and set camera position datarefs
- [ ] Apply position offsets in FlightLoopCallback
- [ ] Test in 3D cockpit view
- [ ] Add safety limits

### Step 5: Polish
- [ ] Add enable/disable toggle
- [ ] Add configuration settings
- [ ] Add UI controls in settings window
- [ ] Update recenter to reset position
- [ ] Test thoroughly

### Step 6: Documentation
- [ ] Update README with spatial awareness feature
- [ ] Document configuration options
- [ ] Create user guide with tips
- [ ] Document known limitations

## Known Challenges

### Challenge 1: Accelerometer Drift
**Problem**: Accelerometers accumulate error over time, causing position to drift.

**Solutions**:
- Apply exponential decay to velocity
- Bias toward returning to center position
- Reset on recenter command
- Implement Kalman filter for better drift correction

### Challenge 2: Coordinate System Mapping
**Problem**: AirPods coordinate system may not match X-Plane's coordinate system.

**Solutions**:
- Document both coordinate systems clearly
- Test each axis independently
- Add configuration for axis mapping if needed
- Allow axis inversion per axis

### Challenge 3: Motion Sickness
**Problem**: Lag between head movement and view change can cause discomfort.

**Solutions**:
- Minimize filtering to reduce lag
- Start with conservative translation limits
- Make feature opt-in (disabled by default)
- Provide clear visual feedback

### Challenge 4: Dataref Availability
**Problem**: Camera position datarefs may not be writable in all views or X-Plane versions.

**Solutions**:
- Test with multiple X-Plane versions
- Provide fallback gracefully
- Document compatible versions
- Consider alternative approaches (view offsets, custom camera)

## Testing Plan

### Phase 1: Unit Testing
1. Test PositionIntegrator with known acceleration sequences
2. Verify drift correction works
3. Test filter behavior with synthetic data

### Phase 2: Integration Testing
1. Test with real AirPods data
2. Test rotation + translation together
3. Test in different aircraft
4. Test in different view modes

### Phase 3: User Testing
1. Get feedback on sensitivity
2. Adjust limits based on comfort
3. Test for motion sickness
4. Refine based on feedback

## Success Metrics

- ✅ Smooth translation without jitter
- ✅ Minimal drift (< 5cm over 60 seconds)
- ✅ No interference with rotation tracking
- ✅ No motion sickness reported
- ✅ User can lean forward 30cm to see instruments
- ✅ Recenter works for both rotation and translation

## References

- [X-Plane DataRef Documentation](http://www.xsquawkbox.net/xpsdk/docs/DataRefs.html)
- [One Euro Filter Paper](http://cristal.univ-lille.fr/~casiez/1euro/)
- [Kalman Filter for IMU](https://www.kalmanfilter.net/multiSummary.html)
- [Accelerometer Integration Techniques](https://www.nxp.com/docs/en/application-note/AN3397.pdf)

## Notes

- Start simple: Get basic translation working before optimizing
- Test frequently: Small incremental changes
- Isolate issues: Test translation separate from rotation initially
- Get feedback early: Have users test and report comfort levels
- Document everything: Future you will thank present you

