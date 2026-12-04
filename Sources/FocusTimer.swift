import Foundation

struct PomodoroSettings {
    static let maxPhaseMinutes = 180
    static let maxRounds = 12

    var focusMinutes = 25
    var shortBreakMinutes = 5
    var longBreakMinutes = 15
    var rounds = 4

    var isValid: Bool {
        let minutes = 1...Self.maxPhaseMinutes
        return minutes.contains(focusMinutes) && minutes.contains(shortBreakMinutes)
            && minutes.contains(longBreakMinutes) && (1...Self.maxRounds).contains(rounds)
    }
}

struct FocusTimer {
    enum Phase {
        case countdown, stopwatch, focus, shortBreak, longBreak
    }

    enum State {
        case idle, running, paused, ready, finished
    }

    static let maxMinutes = 1440

    static func durationText(_ minutes: Int) -> String {
        String(format: "%d:%02d", minutes / 60, minutes % 60)
    }

    static func parseDuration(_ input: String, maximum: Int = maxMinutes) -> Int? {
        let parts = input.trimmingCharacters(in: .whitespacesAndNewlines).split(separator: ":", omittingEmptySubsequences: false)
        guard parts.count == 2, (1...2).contains(parts[0].utf8.count), parts[1].utf8.count == 2,
              parts.allSatisfy({ $0.utf8.allSatisfy { (48...57).contains($0) } }),
              let hours = Int(parts[0]), let minutes = Int(parts[1]), minutes < 60 else { return nil }
        let duration = hours * 60 + minutes
        return (1...maximum).contains(duration) ? duration : nil
    }

    private(set) var state = State.idle
    private(set) var phase = Phase.countdown
    private(set) var round = 1
    private var pomodoro = PomodoroSettings()

    var roundsPerCycle: Int { pomodoro.rounds }
    var phaseMinutes: Int {
        switch phase {
        case .focus: return pomodoro.focusMinutes
        case .shortBreak: return pomodoro.shortBreakMinutes
        case .longBreak: return pomodoro.longBreakMinutes
        case .countdown, .stopwatch: return 0
        }
    }

    private var deadline: TimeInterval = 0
    private var stopwatchStartedAt: TimeInterval = 0
    private var pausedSeconds: TimeInterval = 0
    private(set) var alarmPending = false
    private var nextMeow: TimeInterval = 0
    private var clockAcknowledgement: TimeInterval?
    var showsClock: Bool { alarmPending || state == .running || state == .paused }
    var isBreak: Bool {
        (state == .running || state == .paused) && (phase == .shortBreak || phase == .longBreak)
    }

    mutating func beginClockAcknowledgement(now: TimeInterval, doubleClickInterval: TimeInterval) -> Bool {
        guard alarmPending, clockAcknowledgement == nil else { return false }
        clockAcknowledgement = now + doubleClickInterval
        return true
    }

    mutating func acknowledgeClockIfDue(now: TimeInterval) -> Bool {
        guard let clockAcknowledgement, now >= clockAcknowledgement else { return false }
        return acknowledge(now: now)
    }

    mutating func takeMeow(now: TimeInterval, muted: Bool = false) -> Bool {
        guard !muted, alarmPending, clockAcknowledgement == nil, now >= nextMeow else { return false }
        nextMeow = now + 3
        return true
    }

    @discardableResult
    mutating func acknowledge(now: TimeInterval) -> Bool {
        guard alarmPending else { return false }
        alarmPending = false
        clockAcknowledgement = nil
        if state == .ready { start(minutes: phaseMinutes, now: now) }
        else { state = .idle }
        return true
    }

    @discardableResult
    mutating func startCountdown(minutes: Int, now: TimeInterval) -> Bool {
        guard state == .idle,
              (1...Self.maxMinutes).contains(minutes) else { return false }
        phase = .countdown
        start(minutes: minutes, now: now)
        return true
    }

    mutating func startPomodoro(now: TimeInterval, settings: PomodoroSettings = PomodoroSettings()) {
        guard state == .idle, settings.isValid else { return }
        pomodoro = settings
        round = 1
        phase = .focus
        start(minutes: phaseMinutes, now: now)
    }

    mutating func startStopwatch(now: TimeInterval) {
        guard state == .idle else { return }
        phase = .stopwatch
        stopwatchStartedAt = now
        state = .running
    }

    mutating func resetStopwatch(now: TimeInterval) {
        guard phase == .stopwatch else { return }
        stopwatchStartedAt = now
        pausedSeconds = 0
    }

    mutating func pause(now: TimeInterval) {
        guard state == .running else { return }
        if phase == .stopwatch {
            pausedSeconds = max(0, now - stopwatchStartedAt)
        } else {
            guard now < deadline else { return }
            pausedSeconds = deadline - now
        }
        state = .paused
    }

    mutating func resume(now: TimeInterval) {
        guard state == .paused else { return }
        if phase == .stopwatch { stopwatchStartedAt = now - pausedSeconds }
        else { deadline = now + pausedSeconds }
        state = .running
    }

    mutating func cancel() {
        self = FocusTimer()
    }

    func clockSeconds(now: TimeInterval) -> Int {
        if phase == .stopwatch {
            let elapsed = state == .paused ? pausedSeconds : max(0, now - stopwatchStartedAt)
            return Int(min(elapsed, Double(Int32.max)))
        }
        switch state {
        case .running: return Int(ceil(max(0, deadline - now)))
        case .paused: return Int(ceil(pausedSeconds))
        default: return 0
        }
    }

    func displayText(now: TimeInterval) -> String {
        Self.clockText(clockSeconds(now: now))
    }

    static func clockText(_ seconds: Int) -> String {
        if seconds >= 3600 {
            return String(format: "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60)
        }
        return String(format: "%02d:%02d", seconds / 60, seconds % 60)
    }

    @discardableResult
    mutating func finishIfDue(now: TimeInterval) -> Bool {
        guard state == .running, phase != .stopwatch, now >= deadline else { return false }
        alarmPending = true
        nextMeow = now
        state = .ready
        switch phase {
        case .stopwatch: break
        case .countdown: state = .finished
        case .focus: phase = round == pomodoro.rounds ? .longBreak : .shortBreak
        case .shortBreak:
            round += 1
            phase = .focus
        case .longBreak:
            round = 1
            phase = .focus
        }
        return true
    }

    static let secondsPerTick: Double = {
        var timebase = mach_timebase_info_data_t()
        mach_timebase_info(&timebase)
        return Double(timebase.numer) / Double(timebase.denom) / 1_000_000_000
    }()

    static func now() -> TimeInterval {
        Double(mach_continuous_time()) * secondsPerTick
    }

    private mutating func start(minutes: Int, now: TimeInterval) {
        deadline = now + TimeInterval(minutes * 60)
        state = .running
    }
}
