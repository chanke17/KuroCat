import Foundation

struct FocusTimer {
    enum Phase {
        case countdown, focus, shortBreak, longBreak
    }

    enum State {
        case idle, running, paused, ready, finished
    }

    static let maxMinutes = 1440
    static let focusMinutes = 25
    static let shortBreakMinutes = 5
    static let longBreakMinutes = 15
    static let roundsPerCycle = 4

    private(set) var state = State.idle
    private(set) var phase = Phase.countdown
    private(set) var round = 1
    private var deadline: TimeInterval = 0
    private var pausedSeconds: TimeInterval = 0

    @discardableResult
    mutating func startCountdown(minutes: Int, now: TimeInterval) -> Bool {
        guard state == .idle || state == .finished,
              (1...Self.maxMinutes).contains(minutes) else { return false }
        phase = .countdown
        start(minutes: minutes, now: now)
        return true
    }

    mutating func startPomodoro(now: TimeInterval) {
        guard state == .idle || state == .finished else { return }
        round = 1
        phase = .focus
        start(minutes: Self.focusMinutes, now: now)
    }

    mutating func startNext(now: TimeInterval) {
        guard state == .ready else { return }
        switch phase {
        case .focus: start(minutes: Self.focusMinutes, now: now)
        case .shortBreak: start(minutes: Self.shortBreakMinutes, now: now)
        case .longBreak: start(minutes: Self.longBreakMinutes, now: now)
        case .countdown: break
        }
    }

    mutating func pause(now: TimeInterval) {
        guard state == .running, now < deadline else { return }
        pausedSeconds = deadline - now
        state = .paused
    }

    mutating func resume(now: TimeInterval) {
        guard state == .paused else { return }
        deadline = now + pausedSeconds
        state = .running
    }

    mutating func cancel() {
        self = FocusTimer()
    }

    func secondsRemaining(now: TimeInterval) -> Int {
        switch state {
        case .running: return Int(ceil(max(0, deadline - now)))
        case .paused: return Int(ceil(pausedSeconds))
        default: return 0
        }
    }

    func remainingText(now: TimeInterval) -> String {
        let seconds = secondsRemaining(now: now)
        return String(format: "%d:%02d", seconds / 60, seconds % 60)
    }

    @discardableResult
    mutating func finishIfDue(now: TimeInterval) -> Bool {
        guard state == .running, now >= deadline else { return false }
        state = .ready
        switch phase {
        case .countdown: state = .finished
        case .focus: phase = round == Self.roundsPerCycle ? .longBreak : .shortBreak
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
