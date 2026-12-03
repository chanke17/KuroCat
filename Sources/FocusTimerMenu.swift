import AppKit

final class FocusTimerMenu: NSObject {
    private enum Action: Int {
        case countdown, quick5, quick15, quick30, pomodoro, pause, resume, next, cancel, settings
    }

    private var timer = FocusTimer()
    private var updateTimer: Timer?
    private static let settingsKey = "KuroCat.PomodoroSettings"
    private var pomodoro = FocusTimerMenu.loadSettings()
    private let onRunningChange: (Bool) -> Void
    private let presentAlert: (NSAlert) -> NSApplication.ModalResponse
    private let notify: (String) -> Void

    init(presentAlert: @escaping (NSAlert) -> NSApplication.ModalResponse,
         onRunningChange: @escaping (Bool) -> Void, notify: @escaping (String) -> Void) {
        self.presentAlert = presentAlert
        self.onRunningChange = onRunningChange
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
            for (minutes, action) in [(5, Action.quick5), (15, .quick15), (30, .quick30)] {
                add(L("倒计时 · \(minutes) 分钟", "Countdown · \(minutes) min", "Отсчёт · \(minutes) мин"), action)
            }
            add(L("自定义倒计时…", "Custom Countdown…", "Свой отсчёт…"), .countdown)
            menu.addItem(.separator())
            add(L("开始番茄钟", "Start Pomodoro", "Запустить Помодоро")
                + " · " + FocusTimer.durationText(pomodoro.focusMinutes), .pomodoro)
            add(L("番茄钟设置…", "Pomodoro Settings…", "Настройки Помодоро…"), .settings)
            if timer.state == .finished {
                parentTitle += " · " + completionText(for: .countdown)
                add(L("清除提醒", "Clear Reminder", "Скрыть напоминание"), .cancel)
            }
        case .running, .paused, .ready:
            let phase = phaseName(timer.phase)
            let phaseTitle = timer.phase == .focus ? phase + " \(timer.round)/\(timer.roundsPerCycle)" : phase
            menu.addItem(NSMenuItem(title: phaseTitle, action: nil, keyEquivalent: ""))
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
                add(L("开始", "Start ", "Начать: ") + phase + " · "
                    + FocusTimer.durationText(timer.phaseMinutes), .next)
            default: break
            }
            add(L("取消计时", "Cancel Timer", "Отменить таймер"), .cancel)
        }
        let parent = NSMenuItem(title: parentTitle, action: nil, keyEquivalent: "")
        parent.submenu = menu
        return parent
    }

    private func phaseName(_ phase: FocusTimer.Phase) -> String {
        switch phase {
        case .countdown: return L("倒计时", "Countdown", "Обратный отсчёт")
        case .focus: return L("专注", "Focus", "Фокус")
        case .shortBreak: return L("短休息", "Short Break", "Короткий перерыв")
        case .longBreak: return L("长休息", "Long Break", "Длинный перерыв")
        }
    }

    @objc private func performAction(_ sender: NSMenuItem) {
        checkCompletion()
        let now = FocusTimer.now()
        let wasRunning = timer.state == .running
        guard let action = Action(rawValue: sender.tag) else { return }
        switch action {
        case .countdown:
            if let minutes = askForDuration() {
                timer.startCountdown(minutes: minutes, now: FocusTimer.now())
            }
        case .quick5: timer.startCountdown(minutes: 5, now: now)
        case .quick15: timer.startCountdown(minutes: 15, now: now)
        case .quick30: timer.startCountdown(minutes: 30, now: now)
        case .pomodoro: timer.startPomodoro(now: now, settings: pomodoro)
        case .pause: timer.pause(now: now)
        case .resume: timer.resume(now: now)
        case .next: timer.startNext(now: now)
        case .cancel: timer.cancel()
        case .settings: editPomodoroSettings()
        }
        if wasRunning != (timer.state == .running) { onRunningChange(timer.state == .running) }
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
        alert.messageText = L("自定义倒计时", "Custom Countdown", "Свой отсчёт")
        alert.informativeText = L("输入时长 h:mm（0:01–24:00）。", "Enter a duration in h:mm (0:01–24:00).",
                                  "Введите длительность в формате ч:мм (0:01–24:00).")
        let input = NSTextField(frame: NSRect(x: 0, y: 0, width: 100, height: 24))
        input.stringValue = "0:10"
        alert.accessoryView = input
        alert.addButton(withTitle: L("开始", "Start", "Запустить"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        alert.window.initialFirstResponder = input
        while presentAlert(alert) == .alertFirstButtonReturn {
            if let minutes = FocusTimer.parseDuration(input.stringValue) { return minutes }
            alert.informativeText = L("请输入 0:01–24:00 之间的有效时长。", "Enter a valid duration from 0:01 to 24:00.",
                                      "Введите допустимое время от 0:01 до 24:00.")
            alert.window.makeFirstResponder(input)
        }
        return nil
    }

    private static func loadSettings() -> PomodoroSettings {
        let values = UserDefaults.standard.dictionary(forKey: settingsKey) ?? [:]
        var settings = PomodoroSettings()
        let minutes = 1...PomodoroSettings.maxPhaseMinutes
        settings.focusMinutes = min(minutes.upperBound, max(minutes.lowerBound, values["focus"] as? Int ?? settings.focusMinutes))
        settings.shortBreakMinutes = min(minutes.upperBound, max(minutes.lowerBound, values["shortBreak"] as? Int ?? settings.shortBreakMinutes))
        settings.longBreakMinutes = min(minutes.upperBound, max(minutes.lowerBound, values["longBreak"] as? Int ?? settings.longBreakMinutes))
        settings.rounds = min(PomodoroSettings.maxRounds, max(1, values["rounds"] as? Int ?? settings.rounds))
        return settings
    }

    private func editPomodoroSettings() {
        let alert = NSAlert()
        alert.messageText = L("番茄钟设置", "Pomodoro Settings", "Настройки Помодоро")
        let hint = L("时长格式为 h:mm（0:01–3:00），轮数为 1–12。",
                     "Use h:mm for durations (0:01–3:00) and 1–12 for rounds.",
                     "Время в формате ч:мм (0:01–3:00), число раундов — от 1 до 12.")
        alert.informativeText = hint
        let labels = [phaseName(.focus), phaseName(.shortBreak), phaseName(.longBreak),
                      L("长休息前的专注轮数", "Focus rounds before a long break", "Раунды до длинного перерыва")]
        let values = [FocusTimer.durationText(pomodoro.focusMinutes), FocusTimer.durationText(pomodoro.shortBreakMinutes),
                      FocusTimer.durationText(pomodoro.longBreakMinutes), String(pomodoro.rounds)]
        let fields = values.map { value in
            let field = NSTextField(string: value)
            field.widthAnchor.constraint(equalToConstant: 72).isActive = true
            return field
        }
        let grid = NSGridView(views: zip(labels, fields).map { [NSTextField(labelWithString: $0.0), $0.1] as [NSView] })
        grid.rowSpacing = 7
        grid.columnSpacing = 12
        grid.frame.size = grid.fittingSize
        alert.accessoryView = grid
        alert.addButton(withTitle: L("保存", "Save", "Сохранить"))
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))
        alert.window.initialFirstResponder = fields[0]
        while presentAlert(alert) == .alertFirstButtonReturn {
            let max = PomodoroSettings.maxPhaseMinutes
            if let focus = FocusTimer.parseDuration(fields[0].stringValue, maximum: max),
               let shortBreak = FocusTimer.parseDuration(fields[1].stringValue, maximum: max),
               let longBreak = FocusTimer.parseDuration(fields[2].stringValue, maximum: max),
               let rounds = Int(fields[3].stringValue.trimmingCharacters(in: .whitespacesAndNewlines)),
               (1...PomodoroSettings.maxRounds).contains(rounds) {
                pomodoro = PomodoroSettings(focusMinutes: focus, shortBreakMinutes: shortBreak,
                                            longBreakMinutes: longBreak, rounds: rounds)
                UserDefaults.standard.set(["focus": focus, "shortBreak": shortBreak, "longBreak": longBreak,
                                           "rounds": rounds], forKey: Self.settingsKey)
                return
            }
            alert.informativeText = L("请检查输入。", "Check the values. ", "Проверьте значения. ") + hint
        }
    }

    private func stopUpdates() {
        updateTimer?.invalidate()
        updateTimer = nil
    }

    private func checkCompletion() {
        let phase = timer.phase
        guard timer.finishIfDue(now: FocusTimer.now()) else { return }
        stopUpdates()
        onRunningChange(false)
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
