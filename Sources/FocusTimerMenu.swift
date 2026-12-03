import AppKit

final class FocusTimerMenu: NSObject {
    private enum Action: Int {
        case countdown, pomodoro, pause, resume, next, cancel
    }

    private var timer = FocusTimer()
    private var updateTimer: Timer?
    private let presentAlert: (NSAlert) -> NSApplication.ModalResponse
    private let notify: (String) -> Void

    init(presentAlert: @escaping (NSAlert) -> NSApplication.ModalResponse, notify: @escaping (String) -> Void) {
        self.presentAlert = presentAlert
        self.notify = notify
    }

    deinit {
        updateTimer?.invalidate()
    }

    private var title: String { L("计时器", "Timer", "Таймер") }

    func makeItem() -> NSMenuItem {
        checkCompletion()
        let menu = NSMenu()
        func add(_ label: String, _ action: Action) {
            let item = NSMenuItem(title: label, action: #selector(performAction(_:)), keyEquivalent: "")
            item.target = self
            item.tag = action.rawValue
            menu.addItem(item)
        }

        var parentTitle = title
        switch timer.state {
        case .idle, .finished:
            add(L("开始倒计时…", "Start Countdown…", "Запустить отсчёт…"), .countdown)
            add(L("开始番茄钟（25 分钟）", "Start Pomodoro (25 min)", "Запустить Помодоро (25 мин)"), .pomodoro)
            if timer.state == .finished {
                parentTitle += " · " + completionText(for: .countdown)
                add(L("清除提醒", "Clear Reminder", "Скрыть напоминание"), .cancel)
            }
        case .running, .paused, .ready:
            addActiveItems(to: menu)
            switch timer.state {
            case .running:
                parentTitle += " · " + timer.remainingText(now: FocusTimer.now())
                add(L("暂停", "Pause", "Пауза"), .pause)
            case .paused:
                parentTitle += " · " + timer.remainingText(now: FocusTimer.now())
                    + " (" + L("已暂停", "Paused", "Пауза") + ")"
                add(L("继续", "Resume", "Продолжить"), .resume)
            case .ready:
                parentTitle += " · " + L("等待开始", "Ready", "Готово к запуску")
                add(L("开始此阶段", "Start This Phase", "Начать этап"), .next)
            default: break
            }
            add(L("取消计时", "Cancel Timer", "Отменить таймер"), .cancel)
        }
        let parent = NSMenuItem(title: parentTitle, action: nil, keyEquivalent: "")
        parent.submenu = menu
        return parent
    }

    private func addActiveItems(to menu: NSMenu) {
        let phase: String
        switch timer.phase {
        case .countdown: phase = L("倒计时", "Countdown", "Обратный отсчёт")
        case .focus: phase = L("专注", "Focus", "Фокус") + " \(timer.round)/\(FocusTimer.roundsPerCycle)"
        case .shortBreak: phase = L("短休息", "Short Break", "Короткий перерыв")
        case .longBreak: phase = L("长休息", "Long Break", "Длинный перерыв")
        }
        menu.addItem(NSMenuItem(title: phase, action: nil, keyEquivalent: ""))
    }

    @objc private func performAction(_ sender: NSMenuItem) {
        checkCompletion()
        let now = FocusTimer.now()
        guard let action = Action(rawValue: sender.tag) else { return }
        switch action {
        case .countdown:
            if let minutes = askForDuration() {
                timer.startCountdown(minutes: minutes, now: FocusTimer.now())
            }
        case .pomodoro: timer.startPomodoro(now: now)
        case .pause: timer.pause(now: now)
        case .resume: timer.resume(now: now)
        case .next: timer.startNext(now: now)
        case .cancel: timer.cancel()
        }
        if timer.state == .running, updateTimer == nil {
            let updates = Timer(timeInterval: 0.25, repeats: true) { [weak self] _ in self?.checkCompletion() }
            updateTimer = updates
            RunLoop.main.add(updates, forMode: .common)
        } else if timer.state != .running {
            stopUpdates()
        }
    }

    private func askForDuration() -> Int? {
        let alert = NSAlert()
        alert.messageText = L("开始倒计时", "Start Countdown", "Запустить отсчёт")
        let durationHint = L("请输入分钟数（1–1440）。", "Enter minutes (1–1440).", "Введите минуты (1–1440).")
        alert.informativeText = durationHint
        let input = NSTextField(frame: NSRect(x: 0, y: 0, width: 180, height: 24))
        input.stringValue = "10"
        alert.accessoryView = input
        alert.addButton(withTitle: L("开始", "Start", "Запустить"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        alert.window.initialFirstResponder = input
        while presentAlert(alert) == .alertFirstButtonReturn {
            if let minutes = Int(input.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)),
               (1...FocusTimer.maxMinutes).contains(minutes) {
                return minutes
            }
            alert.informativeText = L("请输入 1–1440 之间的整数。", "Enter a whole number from 1 to 1440.", "Введите целое число от 1 до 1440.")
        }
        return nil
    }

    private func stopUpdates() {
        updateTimer?.invalidate()
        updateTimer = nil
    }

    private func checkCompletion() {
        let phase = timer.phase
        guard timer.finishIfDue(now: FocusTimer.now()) else { return }
        stopUpdates()
        notify(completionText(for: phase))
    }

    private func completionText(for phase: FocusTimer.Phase) -> String {
        switch phase {
        case .countdown: return L("时间到！", "Time’s up!", "Время вышло!")
        case .focus: return L("专注结束", "Focus complete", "Фокус завершён")
        case .shortBreak, .longBreak: return L("休息结束", "Break complete", "Перерыв завершён")
        }
    }
}
