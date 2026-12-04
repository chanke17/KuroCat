import AppKit

final class FocusTimerMenu: NSObject {
    private enum Action: Int {
        case countdown, quick5, quick15, quick30, pomodoro, pause, resume, cancel, settings, acknowledge, clockStyle, toggleAlarmMute, stopwatch, resetStopwatch
    }

    private var timer = FocusTimer()
    private var updateTimer: Timer?
    private static let settingsKey = "KuroCat.PomodoroSettings"
    private var pomodoro = FocusTimerMenu.loadSettings()
    private let displayClock: (Int?, Bool, Bool, Bool) -> Void
    private let meow: (Bool) -> Void
    private let redrawClock: () -> Void
    private let presentAlert: (NSAlert) -> NSApplication.ModalResponse
    private let notify: (String) -> Void

    init(presentAlert: @escaping (NSAlert) -> NSApplication.ModalResponse,
         displayClock: @escaping (Int?, Bool, Bool, Bool) -> Void, meow: @escaping (Bool) -> Void,
         notify: @escaping (String) -> Void, redrawClock: @escaping () -> Void = {}) {
        self.presentAlert = presentAlert
        self.displayClock = displayClock
        self.meow = meow
        self.notify = notify
        self.redrawClock = redrawClock
    }

    deinit {
        updateTimer?.invalidate()
    }

    private var title: String { L("计时器", "Timer", "Таймер") }

    func makeItem() -> NSMenuItem {
        updateTimerState()
        let menu = NSMenu()
        func add(_ label: String, _ action: Action) {
            let item = NSMenuItem(title: label, action: #selector(performAction(_:)), keyEquivalent: "")
            item.target = self
            item.tag = action.rawValue
            menu.addItem(item)
        }

        func addClockHint(_ label: String) {
            let item = NSMenuItem(title: label, action: nil, keyEquivalent: "")
            item.isEnabled = false
            menu.addItem(item)
        }
        let endPomodoroHint = L("双击时钟结束番茄钟", "Double-click the clock to end Pomodoro",
                                "Двойной щелчок по часам завершает Помодоро")

        let muteLabel = CatSettings.shared.timerAlarmMuted
            ? L("取消闹钟静音", "Unmute Alarm", "Включить звук будильника")
            : L("闹钟静音", "Mute Alarm", "Отключить звук будильника")
        var parentTitle = title
        if timer.alarmPending {
            if timer.state == .ready {
                add(L("进入下一阶段", "Start Next Phase", "Начать следующий этап"), .acknowledge)
                add(L("结束番茄钟", "End Pomodoro", "Завершить Помодоро"), .cancel)
                addClockHint(endPomodoroHint)
            } else {
                add(L("停止闹钟", "Acknowledge Alarm", "Остановить будильник"), .acknowledge)
                addClockHint(L("双击时钟关闭闹钟", "Double-click the clock to dismiss the alarm",
                               "Двойной щелчок по часам выключает будильник"))
            }
            menu.addItem(.separator())
            add(muteLabel, .toggleAlarmMute)
            let parent = NSMenuItem(title: title + " · " + completionText(for: .countdown), action: nil, keyEquivalent: "")
            parent.submenu = menu
            return parent
        }
        switch timer.state {
        case .idle, .finished:
            for (minutes, action) in [(5, Action.quick5), (15, .quick15), (30, .quick30)] {
                add(L("倒计时 · \(minutes) 分钟", "Countdown · \(minutes) min", "Отсчёт · \(minutes) мин"), action)
            }
            add(L("自定义倒计时…", "Custom Countdown…", "Свой отсчёт…"), .countdown)
            add(L("启动秒表", "Start Stopwatch", "Запустить секундомер"), .stopwatch)
            menu.addItem(.separator())
            add(L("开始番茄钟", "Start Pomodoro", "Запустить Помодоро")
                + " · " + FocusTimer.durationText(pomodoro.focusMinutes), .pomodoro)
            add(L("番茄钟设置…", "Pomodoro Settings…", "Настройки Помодоро…"), .settings)
        case .running, .paused, .ready:
            let phase = phaseName(timer.phase)
            let phaseTitle = timer.phase == .focus ? phase + " \(timer.round)/\(timer.roundsPerCycle)" : phase
            menu.addItem(NSMenuItem(title: phaseTitle, action: nil, keyEquivalent: ""))
            switch timer.state {
            case .running:
                parentTitle += " · " + timer.displayText(now: FocusTimer.now())
                add(L("暂停", "Pause", "Пауза"), .pause)
            case .paused:
                parentTitle += " · " + timer.displayText(now: FocusTimer.now())
                    + " (" + L("已暂停", "Paused", "Пауза") + ")"
                add(L("继续", "Resume", "Продолжить"), .resume)
            default: break
            }
            if timer.phase == .stopwatch {
                add(L("秒表归零", "Reset Stopwatch", "Сбросить секундомер"), .resetStopwatch)
            }
            add(L("取消计时", "Cancel Timer", "Отменить таймер"), .cancel)
            addClockHint(timer.state == .paused
                ? L("单击时钟继续", "Click the clock to resume", "Щёлкните по часам, чтобы продолжить")
                : L("单击时钟暂停", "Click the clock to pause", "Щёлкните по часам, чтобы поставить на паузу"))
            switch timer.phase {
            case .countdown, .stopwatch:
                addClockHint(L("双击时钟结束计时", "Double-click the clock to end the timer",
                               "Двойной щелчок по часам останавливает таймер"))
            default: addClockHint(endPomodoroHint)
            }
        }
        menu.addItem(.separator())
        add(CatSettings.shared.timerAnalogue
            ? L("使用数字时钟", "Use Digital Clock", "Цифровые часы")
            : L("使用指针时钟", "Use Analogue Clock", "Аналоговые часы"), .clockStyle)
        add(muteLabel, .toggleAlarmMute)
        let parent = NSMenuItem(title: parentTitle, action: nil, keyEquivalent: "")
        parent.submenu = menu
        return parent
    }

    private func phaseName(_ phase: FocusTimer.Phase) -> String {
        switch phase {
        case .countdown: return L("倒计时", "Countdown", "Обратный отсчёт")
        case .stopwatch: return L("秒表", "Stopwatch", "Секундомер")
        case .focus: return L("专注", "Focus", "Фокус")
        case .shortBreak: return L("短休息", "Short Break", "Короткий перерыв")
        case .longBreak: return L("长休息", "Long Break", "Длинный перерыв")
        }
    }

    func acknowledgeAlarm() {
        guard timer.acknowledge(now: FocusTimer.now()) else { return }
        meow(false)
        updateTimerState()
    }

    func handleClockClick(count: Int) {
        if count >= 2 {
            endSession()
            return
        }
        let now = FocusTimer.now()
        if timer.alarmPending {
            if timer.beginClockAcknowledgement(now: now, doubleClickInterval: NSEvent.doubleClickInterval) {
                meow(false)
            }
            return
        }
        if timer.state == .paused { timer.resume(now: now) }
        else { timer.pause(now: now) }
        updateTimerState()
    }

    private func endSession() {
        if timer.alarmPending { meow(false) }
        timer.cancel()
        updateTimerState()
    }

    @objc private func performAction(_ sender: NSMenuItem) {
        guard let action = Action(rawValue: sender.tag) else { return }
        if action == .acknowledge {
            acknowledgeAlarm()
            return
        }
        if action == .cancel {
            endSession()
            return
        }
        if action == .toggleAlarmMute {
            CatSettings.shared.timerAlarmMuted.toggle()
            if CatSettings.shared.timerAlarmMuted && timer.alarmPending { meow(false) }
            updateTimerState()
            return
        }
        updateTimerState()
        guard !timer.alarmPending else { return }
        let now = FocusTimer.now()
        switch action {
        case .countdown:
            if let minutes = askForDuration() {
                timer.startCountdown(minutes: minutes, now: FocusTimer.now())
            }
        case .quick5: timer.startCountdown(minutes: 5, now: now)
        case .quick15: timer.startCountdown(minutes: 15, now: now)
        case .quick30: timer.startCountdown(minutes: 30, now: now)
        case .pomodoro: timer.startPomodoro(now: now, settings: pomodoro)
        case .stopwatch: timer.startStopwatch(now: now)
        case .resetStopwatch: timer.resetStopwatch(now: now)
        case .pause: timer.pause(now: now)
        case .resume: timer.resume(now: now)
        case .settings: editPomodoroSettings()
        case .clockStyle:
            CatSettings.shared.timerAnalogue.toggle()
            redrawClock()
        case .acknowledge, .cancel, .toggleAlarmMute: break
        }
        updateTimerState()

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

    private func updateTimerState() {
        let now = FocusTimer.now()
        if timer.acknowledgeClockIfDue(now: now) { meow(false) }
        let phase = timer.phase
        let finished = timer.finishIfDue(now: now)
        displayClock(timer.showsClock ? timer.clockSeconds(now: now) : nil,
                     timer.isBreak, timer.state == .paused, timer.alarmPending)
        if timer.takeMeow(now: now, muted: CatSettings.shared.timerAlarmMuted) { meow(true) }
        if finished { notify(completionText(for: phase)) }
        if timer.state == .running || timer.alarmPending {
            if updateTimer == nil {
                let updates = Timer(timeInterval: 0.25, repeats: true) { [weak self] _ in self?.updateTimerState() }
                updateTimer = updates
                RunLoop.main.add(updates, forMode: .common)
            }
        } else {
            updateTimer?.invalidate()
            updateTimer = nil
        }
    }

    private func completionText(for phase: FocusTimer.Phase) -> String {
        switch phase {
        case .countdown, .stopwatch: return L("时间到！", "Time’s up!", "Время вышло!")
        case .focus: return L("专注结束", "Focus complete", "Фокус завершён")
        case .shortBreak, .longBreak: return L("休息结束", "Break complete", "Перерыв завершён")
        }
    }
}
