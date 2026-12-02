// Adapted from Cataclysm: Dark Days Ahead src/sdltiles.cpp (Android controls).
// Copyright CDDA contributors. Adaptation: Swift pure functions, without SDL/JNI.
// CC BY-SA 3.0: https://creativecommons.org/licenses/by-sa/3.0/
// Source: https://github.com/CleverRaven/Cataclysm-DDA/blob/0.I/src/sdltiles.cpp
import Foundation

/// The Android CDDA deflection curve and direction thresholds, separated from SDL/JNI.
public struct TouchSettings: Codable, Equatable, Sendable {
    public var deadzone = 0.03
    public var repeatRange = 0.10
    public var slowMilliseconds = 500.0
    public var fastMilliseconds = 100.0
    public var sensitivity = 0.75
    public var initialMilliseconds = 300.0
    public var followsFinger = false
    public var opacity = 0.65
    public var leftHanded = true
    public var haptics = true
    public var showJoystick = true
    public var hideShortcutsWhileHolding = true
    public var autoKeyboard = true
    public var scaleForKeyboard = true
    public var defaultShortcuts = "0mi"
    public var autoAddShortcuts = true
    public var contextualShortcutsFirst = false
    public var usedShortcutsFirst = false
    public var separateZoneShortcuts = true
    public var shortcutExpiry = 0
    public var persistShortcuts = true
    public var actionMenuAutoAdd = true
    public var inventoryAutoAdd = true
    public var tapKey = "."
    public var twoFingerTapKey = "i"
    public var twoFingerUpKey = "K"
    public var twoFingerDownKey = "J"
    public var twoFingerLeftKey = "H"
    public var twoFingerRightKey = "L"
    public var pinchInKey = "Z"
    public var pinchOutKey = "z"
    public var shortcutWidth = 48.0
    public var shortcutMinimumWidth = 36.0
    public var shortcutScreenFraction = 1.0
    public var shortcutBackgroundOpacity = 0.52
    public var shortcutTextOpacity = 1.0
    public var shortcutSpacing = 1.0
    public init() {}
    private enum CodingKeys: String, CodingKey {
        case deadzone, repeatRange, slowMilliseconds, fastMilliseconds, sensitivity, initialMilliseconds, followsFinger, opacity, leftHanded, haptics, showJoystick, hideShortcutsWhileHolding, autoKeyboard, scaleForKeyboard, defaultShortcuts, autoAddShortcuts, contextualShortcutsFirst, usedShortcutsFirst, separateZoneShortcuts, shortcutExpiry, persistShortcuts, actionMenuAutoAdd, inventoryAutoAdd, tapKey, twoFingerTapKey, twoFingerUpKey, twoFingerDownKey, twoFingerLeftKey, twoFingerRightKey, pinchInKey, pinchOutKey, shortcutWidth, shortcutMinimumWidth, shortcutScreenFraction, shortcutBackgroundOpacity, shortcutTextOpacity, shortcutSpacing
    }
    public var isValid: Bool {
        (0.01...0.2).contains(deadzone) && (0.05...0.5).contains(repeatRange)
        && (50...1000).contains(slowMilliseconds) && (50...1000).contains(fastMilliseconds)
        && (0.1...5).contains(sensitivity) && (150...1000).contains(initialMilliseconds)
        && (0.15...1).contains(opacity) && (0...1000).contains(shortcutExpiry)
        && defaultShortcuts.unicodeScalars.count <= 30
        && [tapKey, twoFingerTapKey, twoFingerUpKey, twoFingerDownKey, twoFingerLeftKey, twoFingerRightKey, pinchInKey, pinchOutKey].allSatisfy { $0.unicodeScalars.count == 1 }
        && (28...72).contains(shortcutWidth) && (28...72).contains(shortcutMinimumWidth)
        && shortcutMinimumWidth <= shortcutWidth && (0.1...1).contains(shortcutScreenFraction)
        && (0...1).contains(shortcutBackgroundOpacity) && (0.15...1).contains(shortcutTextOpacity)
        && (0...8).contains(shortcutSpacing)
    }
}

public enum MoveDirection: String, CaseIterable, Sendable {
    case north, northeast, east, southeast, south, southwest, west, northwest
    public var label: String {
        switch self {
        case .north: "↑"; case .northeast: "↗"; case .east: "→"; case .southeast: "↘"
        case .south: "↓"; case .southwest: "↙"; case .west: "←"; case .northwest: "↖"
        }
    }
}

public struct JoystickSample: Sendable, Equatable {
    public var direction: MoveDirection?
    public var repeatMilliseconds: Double
}

public enum AndroidJoystick {
    public static func sample(dx: Double, dy: Double, longestEdge: Double, diagonals: Bool, settings: TouchSettings) -> JoystickSample {
        guard longestEdge.isFinite, longestEdge > 0, dx.isFinite, dy.isFinite, settings.isValid else {
            return JoystickSample(direction: nil, repeatMilliseconds: 500)
        }
        let distance = hypot(dx, dy)
        let deadzone = settings.deadzone * longestEdge
        let t = min(1, max(0, (distance - deadzone) / (max(0.01, settings.repeatRange) * longestEdge)))
        let slow = max(settings.slowMilliseconds, settings.fastMilliseconds)
        let fast = min(settings.slowMilliseconds, settings.fastMilliseconds)
        let delay = slow + (fast - slow) * pow(t, settings.sensitivity)
        guard distance > deadzone else { return JoystickSample(direction: nil, repeatMilliseconds: delay) }
        let direction: MoveDirection
        if !diagonals {
            direction = abs(dx) > abs(dy) ? (dx >= 0 ? .east : .west) : (dy >= 0 ? .south : .north)
        } else if abs(dy) < abs(dx) * 0.5 {
            direction = dx > 0 ? .east : .west
        } else if abs(dy) < abs(dx) * 2 {
            direction = dx > 0 ? (dy < 0 ? .northeast : .southeast) : (dy < 0 ? .northwest : .southwest)
        } else {
            direction = dy < 0 ? .north : .south
        }
        return JoystickSample(direction: direction, repeatMilliseconds: delay)
    }

    public static func followedOrigin(x: Double, y: Double, originX: Double, originY: Double, longestEdge: Double, settings: TouchSettings) -> (Double, Double) {
        guard settings.followsFinger else { return (originX, originY) }
        let dx = x - originX, dy = y - originY, distance = hypot(dx, dy)
        let radius = (settings.deadzone + settings.repeatRange) * longestEdge
        guard distance > radius, distance > 0 else { return (originX, originY) }
        return (x - dx / distance * radius, y - dy / distance * radius)
    }
}

public struct TouchMovement: Sendable, Equatable {
    public var startX: Double, startY: Double, x: Double, y: Double
    public init(startX: Double, startY: Double, x: Double, y: Double) {
        self.startX = startX; self.startY = startY; self.x = x; self.y = y
    }
    var dx: Double { x - startX }
    var dy: Double { y - startY }
    var distance: Double { hypot(dx, dy) }
}
public enum TouchGesture: Sendable, Equatable {
    case key(String), navigation(String), toggleShortcuts
}
public enum AndroidTouchGestures {
    public static func resolve(_ fingers: [TouchMovement], longestEdge: Double, gameplay: Bool,
                               settings: TouchSettings) -> TouchGesture? {
        guard settings.isValid, longestEdge.isFinite, longestEdge > 0,
              (2...3).contains(fingers.count),
              fingers.allSatisfy({ [$0.x, $0.y, $0.startX, $0.startY].allSatisfy(\.isFinite) }) else { return nil }
        let first = fingers[0], second = fingers[1]
        let stationary = fingers.allSatisfy { $0.distance < settings.deadzone * longestEdge }
        if fingers.count == 3 {
            if stationary { return .toggleShortcuts }
            let third = fingers[2]
            guard first.dx * second.dx + first.dy * second.dy > 0,
                  first.dx * third.dx + first.dy * third.dy > 0,
                  second.distance > 0, first.distance / second.distance > 0.3,
                  first.distance / second.distance < 1 / 0.3 else { return nil }
            let dx = (first.dx + second.dx) * 0.5, dy = (first.dy + second.dy) * 0.5
            if abs(dx) > abs(dy) { return .navigation(dx > 0 ? "TAB" : "BACKTAB") }
            return .navigation(dy > 0 ? "PAGE_DOWN" : "PAGE_UP")
        }
        guard gameplay else { return nil }
        if stationary { return .key(settings.twoFingerTapKey) }
        if first.dx * second.dx + first.dy * second.dy > 0 {
            guard second.distance > 0, first.distance / second.distance > 0.3,
                  first.distance / second.distance < 1 / 0.3 else { return nil }
            let dx = (first.dx + second.dx) * 0.5, dy = (first.dy + second.dy) * 0.5
            if abs(dx) > abs(dy) { return .key(dx > 0 ? settings.twoFingerRightKey : settings.twoFingerLeftKey) }
            return .key(dy > 0 ? settings.twoFingerDownKey : settings.twoFingerUpKey)
        }
        let before = hypot(first.startX - second.startX, first.startY - second.startY)
        let after = hypot(first.x - second.x, first.y - second.y)
        if after < before * 0.9 { return .key(settings.pinchInKey) }
        if after > before / 0.9 { return .key(settings.pinchOutKey) }
        return nil
    }
}

public enum AndroidCharacterKey {
    /// SDL's Android character mode encodes Ctrl+A…Z as ASCII control codes;
    /// Shift changes the character, rather than adding a keycode modifier.
    public static func event(_ text: String, modifiers: [String]) -> TouchKeyEvent? {
        guard text.unicodeScalars.count == 1, let scalar = text.unicodeScalars.first else { return nil }
        var key = Int(scalar.value), remaining = modifiers
        if remaining.contains("ctrl"), let lower = text.lowercased().unicodeScalars.first,
           (97...122).contains(Int(lower.value)) {
            key = Int(lower.value) - 96
            remaining.removeAll { $0 == "ctrl" || $0 == "shift" }
        } else if remaining.contains("shift") {
            let base = "`1234567890-=[]\\;',./", shifted = "~!@#$%^&*()_+{}|:\"<>?"
            if let index = Array(base).firstIndex(of: Character(text)) { key = Int(Array(shifted)[index].unicodeScalars.first!.value) }
            else if text.uppercased().unicodeScalars.count == 1 { key = Int(text.uppercased().unicodeScalars.first!.value) }
            remaining.removeAll { $0 == "shift" }
        }
        return TouchKeyEvent(key: key, modifiers: remaining)
    }
}
