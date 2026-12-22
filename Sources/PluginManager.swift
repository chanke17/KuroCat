// KuroCat `.kuroplugin` v1 library & minimalist management UI for macOS.
// Stores imported `.kuroplugin` bundles in ~/Library/Application Support/KuroCat/plugins/
// alongside skins/, with per-plugin enabled state & config persisted in plugins-state.json.
import AppKit
import UniformTypeIdentifiers

struct InstalledPlugin {
    let spec: PluginSpec
    var enabled: Bool
    var config: [String: PluginConfigValue]
    var sourceURL: URL

    var id: String { spec.manifest.id }
}

enum PluginImportAction {
    case installed
    case updated
}

struct PluginImportOutcome {
    let spec: PluginSpec
    let action: PluginImportAction
    let previousVersion: String
    let newVersion: String
    let wasDisabled: Bool
}

final class PluginManager {
    static let shared = PluginManager()
    static let marketURLString = "https://workshop.kurocat.cc/#plugins"

    private struct PersistedEntry {
        var enabled: Bool
        var config: [String: PluginConfigValue]
    }

    private(set) var plugins: [InstalledPlugin] = []
    private var stateById: [String: PersistedEntry] = [:]
    /// Called on structural/list changes (import, enable/disable, reset, remove).
    var onChange: (() -> Void)?
    /// Called on incremental config value edits (slider/color/text/toggle/select) so live host syncs
    /// without destroying active controls in the Plugin Settings window.
    var onConfigChange: (() -> Void)?

    static var directory: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support")
        return base.appendingPathComponent("KuroCat/plugins", isDirectory: true)
    }

    private static var stateURL: URL {
        directory.appendingPathComponent("plugins-state.json")
    }

    private init() {
        reload()
    }

    var hasEnabledPlugins: Bool {
        plugins.contains(where: { $0.enabled })
    }

    func plugin(id: String) -> InstalledPlugin? {
        plugins.first(where: { $0.id == id })
    }

    func reload() {
        loadState()
        var loaded: [String: InstalledPlugin] = [:]
        if let files = try? FileManager.default.contentsOfDirectory(
            at: Self.directory,
            includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
        ) {
            for url in files where url.pathExtension.lowercased() == "kuroplugin" {
                guard let data = try? Data(contentsOf: url),
                      case .success(let spec) = PluginSpec.parse(data: data) else { continue }
                let st = stateById[spec.manifest.id]
                let merged = PluginSpec.normalizeConfig(
                    schema: spec.manifest.settingsSchema,
                    defaults: spec.manifest.defaultConfig,
                    patch: st?.config ?? [:]
                )
                loaded[spec.manifest.id] = InstalledPlugin(
                    spec: spec,
                    enabled: st?.enabled ?? false,
                    config: merged,
                    sourceURL: url
                )
            }
        }
        plugins = loaded.values.sorted { $0.id < $1.id }
    }

    /// Returns true iff both URLs currently exist and refer to the exact same underlying file/inode
    /// (prevents deleting the newly written bundle on case-insensitive APFS volumes).
    static func isSameUnderlyingFile(_ urlA: URL, _ urlB: URL) -> Bool {
        if let rvA = try? urlA.resourceValues(forKeys: [.fileResourceIdentifierKey]),
           let rvB = try? urlB.resourceValues(forKeys: [.fileResourceIdentifierKey]),
           let idA = rvA.fileResourceIdentifier,
           let idB = rvB.fileResourceIdentifier {
            return idA.isEqual(idB)
        }
        let fm = FileManager.default
        guard let attrA = try? fm.attributesOfItem(atPath: urlA.path),
              let attrB = try? fm.attributesOfItem(atPath: urlB.path),
              let devA = attrA[.systemNumber] as? NSNumber,
              let devB = attrB[.systemNumber] as? NSNumber,
              let inoA = attrA[.systemFileNumber] as? NSNumber,
              let inoB = attrB[.systemFileNumber] as? NSNumber else {
            return false
        }
        return devA == devB && inoA == inoB
    }

    @discardableResult
    func importFileEx(at url: URL, autoEnable: Bool = true) -> Result<PluginImportOutcome, PluginError> {
        if let attrs = try? FileManager.default.attributesOfItem(atPath: url.path),
           let fileSize = attrs[.size] as? NSNumber,
           fileSize.intValue > PluginSpec.maxBundleBytes {
            return .failure(PluginError(message: L(
                "插件文件超过 512 KB 上限",
                "The plugin file exceeds the 512 KB limit",
                "Файл плагина превышает лимит 512 КБ"
            )))
        }
        let data: Data
        do {
            data = try Data(contentsOf: url)
        } catch {
            return .failure(PluginError(message: L("无法读取这个插件文件", "Couldn't read this plugin file", "Не удалось прочитать файл плагина")))
        }
        let spec: PluginSpec
        switch PluginSpec.parse(data: data) {
        case .success(let parsed): spec = parsed
        case .failure(let err): return .failure(err)
        }

        let existing = plugin(id: spec.manifest.id)
        let isUpdate = (existing != nil)
        let prevVersion = existing?.spec.manifest.version ?? ""
        let prevEnabled = existing?.enabled ?? false
        let prevConfig = existing?.config ?? stateById[spec.manifest.id]?.config ?? [:]
        let prevSourceURL = existing?.sourceURL
        let canonicalName = "\(spec.manifest.id).kuroplugin"
        let target = Self.directory.appendingPathComponent(canonicalName)

        let fm = FileManager.default
        let hasDifferentPrev = (prevSourceURL != nil && prevSourceURL!.lastPathComponent != canonicalName)
        let backupURL = target.appendingPathExtension("casebak")
        var movedCaseAliasToBackup = false

        do {
            try fm.createDirectory(at: Self.directory, withIntermediateDirectories: true)
            // On case-insensitive APFS, a case-only filename mismatch aliases the same underlying file.
            // Stage it aside before writing so the filename normalizes cleanly and rolls back on failure.
            if let prevURL = prevSourceURL, hasDifferentPrev, Self.isSameUnderlyingFile(prevURL, target) {
                try? fm.removeItem(at: backupURL)
                if (try? fm.moveItem(at: prevURL, to: backupURL)) != nil {
                    movedCaseAliasToBackup = true
                }
            }
            try data.write(to: target, options: .atomic)
        } catch {
            if movedCaseAliasToBackup, let prevURL = prevSourceURL {
                try? fm.moveItem(at: backupURL, to: prevURL)
            }
            return .failure(PluginError(message: L("无法保存插件到插件目录", "Couldn't save plugin to the plugins folder", "Не удалось сохранить плагин в папку плагинов")))
        }

        if movedCaseAliasToBackup {
            if !Self.isSameUnderlyingFile(backupURL, target) {
                try? fm.removeItem(at: backupURL)
            }
        } else if let prevURL = prevSourceURL, hasDifferentPrev {
            // Mandatory file-identity check: NEVER delete prevURL if it resolves to the same underlying file as target.
            if fm.fileExists(atPath: prevURL.path), !Self.isSameUnderlyingFile(prevURL, target) {
                try? fm.removeItem(at: prevURL)
            }
        }

        var entry = stateById[spec.manifest.id] ?? PersistedEntry(enabled: autoEnable, config: [:])
        if autoEnable {
            entry.enabled = true
        } else if isUpdate {
            entry.enabled = prevEnabled
        }
        entry.config = PluginSpec.normalizeConfig(
            schema: spec.manifest.settingsSchema,
            defaults: spec.manifest.defaultConfig,
            patch: prevConfig
        )
        stateById[spec.manifest.id] = entry
        saveState()
        reload()
        onChange?()
        return .success(PluginImportOutcome(
            spec: spec,
            action: isUpdate ? .updated : .installed,
            previousVersion: prevVersion,
            newVersion: spec.manifest.version,
            wasDisabled: isUpdate && !prevEnabled
        ))
    }

    @discardableResult
    func importFile(at url: URL, autoEnable: Bool = true) -> Result<PluginSpec, PluginError> {
        switch importFileEx(at: url, autoEnable: autoEnable) {
        case .success(let outcome): return .success(outcome.spec)
        case .failure(let err): return .failure(err)
        }
    }

    @discardableResult
    func setEnabled(id: String, enabled: Bool) -> Bool {
        guard let idx = plugins.firstIndex(where: { $0.id == id }) else { return false }
        plugins[idx].enabled = enabled
        stateById[id] = PersistedEntry(enabled: enabled, config: plugins[idx].config)
        saveState()
        onChange?()
        return true
    }

    @discardableResult
    func patchConfig(id: String, patch: [String: Any], notify: Bool = false) -> [String: PluginConfigValue]? {
        guard let idx = plugins.firstIndex(where: { $0.id == id }) else { return nil }
        var merged = plugins[idx].config
        for (k, rawVal) in patch {
            if let cv = PluginConfigValue.fromJSON(rawVal) {
                merged[k] = cv
            }
        }
        let normalized = PluginSpec.normalizeConfig(
            schema: plugins[idx].spec.manifest.settingsSchema,
            defaults: plugins[idx].spec.manifest.defaultConfig,
            patch: merged
        )
        plugins[idx].config = normalized
        stateById[id] = PersistedEntry(enabled: plugins[idx].enabled, config: normalized)
        saveState()
        if notify { onConfigChange?() }
        return normalized
    }

    @discardableResult
    func resetConfig(id: String, notify: Bool = true) -> [String: PluginConfigValue]? {
        guard let idx = plugins.firstIndex(where: { $0.id == id }) else { return nil }
        let normalized = PluginSpec.normalizeConfig(
            schema: plugins[idx].spec.manifest.settingsSchema,
            defaults: plugins[idx].spec.manifest.defaultConfig,
            patch: [:]
        )
        plugins[idx].config = normalized
        stateById[id] = PersistedEntry(enabled: plugins[idx].enabled, config: normalized)
        saveState()
        if notify { onConfigChange?() }
        return normalized
    }

    @discardableResult
    func remove(id: String) -> Bool {
        guard PluginSpec.isValidSlug(id) else { return false }
        var removed = false
        if let existing = plugin(id: id) {
            if (try? FileManager.default.removeItem(at: existing.sourceURL)) != nil {
                removed = true
            }
        }
        let canonical = Self.directory.appendingPathComponent("\(id).kuroplugin")
        if (try? FileManager.default.removeItem(at: canonical)) != nil {
            removed = true
        }
        stateById.removeValue(forKey: id)
        saveState()
        reload()
        onChange?()
        return removed
    }

    func openPluginsFolder() {
        try? FileManager.default.createDirectory(at: Self.directory, withIntermediateDirectories: true)
        NSWorkspace.shared.open(Self.directory)
    }

    func openPluginMarket() {
        if let url = URL(string: Self.marketURLString) {
            NSWorkspace.shared.open(url)
        }
    }

    func configJSON(for plugin: InstalledPlugin) -> [String: Any] {
        var dict: [String: Any] = [:]
        for (k, v) in plugin.config {
            dict[k] = v.jsonObject
        }
        return dict
    }

    private func loadState() {
        stateById.removeAll()
        guard let data = try? Data(contentsOf: Self.stateURL),
              let root = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              let map = root["plugins"] as? [String: Any] else { return }
        for (id, rawEntry) in map {
            guard PluginSpec.isValidSlug(id), let dict = rawEntry as? [String: Any] else { continue }
            let enabled = PluginSpec.strictBool(dict["enabled"]) ?? false
            var cfg: [String: PluginConfigValue] = [:]
            if let cfgDict = dict["config"] as? [String: Any] {
                for (k, v) in cfgDict {
                    if let cv = PluginConfigValue.fromJSON(v) { cfg[k] = cv }
                }
            }
            stateById[id] = PersistedEntry(enabled: enabled, config: cfg)
        }
    }

    private func saveState() {
        try? FileManager.default.createDirectory(at: Self.directory, withIntermediateDirectories: true)
        var pluginsDict: [String: Any] = [:]
        for (id, entry) in stateById {
            var cfgObj: [String: Any] = [:]
            for (k, v) in entry.config { cfgObj[k] = v.jsonObject }
            pluginsDict[id] = [
                "enabled": entry.enabled,
                "config": cfgObj
            ]
        }
        let payload: [String: Any] = [
            "formatVersion": 1,
            "plugins": pluginsDict
        ]
        if let data = try? JSONSerialization.data(withJSONObject: payload, options: [.prettyPrinted, .sortedKeys]) {
            try? data.write(to: Self.stateURL, options: .atomic)
        }
    }
}

private final class FlippedPluginDocView: NSView {
    override var isFlipped: Bool { true }
}

private final class PluginRowView: NSView {
    var pluginId: String = ""
    var isSelected: Bool = false { didSet { needsDisplay = true } }
    var onSelect: ((String) -> Void)?

    override var isFlipped: Bool { true }

    override func draw(_ dirtyRect: NSRect) {
        if isSelected {
            let path = NSBezierPath(roundedRect: bounds.insetBy(dx: 2, dy: 1), xRadius: 7, yRadius: 7)
            NSColor.controlAccentColor.withAlphaComponent(0.14).setFill()
            path.fill()
            NSColor.controlAccentColor.withAlphaComponent(0.35).setStroke()
            path.lineWidth = 1
            path.stroke()
        }
    }

    override func mouseDown(with event: NSEvent) {
        onSelect?(pluginId)
        super.mouseDown(with: event)
    }
}

/// Visual, data-driven macOS Plugin Settings & Management window (list + toggle + schema/fallback editor + live hot-reload).
final class PluginManagerWindowController: NSWindowController, NSTextFieldDelegate {
    private let listScrollView = NSScrollView(frame: NSRect(x: 18, y: 58, width: 214, height: 328))
    private let listDocView = FlippedPluginDocView(frame: NSRect(x: 0, y: 0, width: 198, height: 328))
    private let detailScrollView = NSScrollView(frame: NSRect(x: 244, y: 58, width: 398, height: 328))
    private let detailDocView = FlippedPluginDocView(frame: NSRect(x: 0, y: 0, width: 382, height: 328))
    private let emptyContainer = NSView(frame: NSRect(x: 18, y: 58, width: 624, height: 328))
    private let emptyTitleLabel = NSTextField(labelWithString: "")
    private let emptySubtitleLabel = NSTextField(wrappingLabelWithString: "")
    private let emptyMarketBtn = NSButton(title: "", target: nil, action: nil)
    private let headerLabel = NSTextField(labelWithString: "")
    private let importBtn = NSButton(title: "", target: nil, action: nil)
    private let folderBtn = NSButton(title: "", target: nil, action: nil)
    private let marketBtn = NSButton(title: "", target: nil, action: nil)
    private var selectedPluginId: String?
    private var renderedVisibleKeys: [String] = []
    private var numberValueLabels: [String: NSTextField] = [:]
    private var numberItemsByKey: [String: PluginSettingItem] = [:]
    private var selectItemsByKey: [String: PluginSettingItem] = [:]
    private var colorHexLabels: [String: NSTextField] = [:]
    private var onRequestImport: (() -> Void)?

    init(onRequestImport: @escaping () -> Void) {
        self.onRequestImport = onRequestImport
        let win = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 660, height: 438),
            styleMask: [.titled, .closable],
            backing: .buffered,
            defer: false
        )
        win.title = L("插件设置与管理", "Plugin Settings", "Настройки плагинов")
        win.isReleasedWhenClosed = false
        win.level = .floating
        win.center()
        super.init(window: win)
        setupUI()
        refresh()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func setupUI() {
        guard let content = window?.contentView else { return }

        headerLabel.font = .systemFont(ofSize: 12)
        headerLabel.textColor = .secondaryLabelColor
        headerLabel.frame = NSRect(x: 18, y: 398, width: 624, height: 22)
        content.addSubview(headerLabel)

        for sv in [listScrollView, detailScrollView] {
            sv.hasVerticalScroller = true
            sv.autohidesScrollers = true
            sv.borderType = .bezelBorder
            sv.drawsBackground = true
            sv.backgroundColor = .controlBackgroundColor
            content.addSubview(sv)
        }
        listScrollView.documentView = listDocView
        detailScrollView.documentView = detailDocView

        // Friendly empty state
        emptyContainer.wantsLayer = true
        emptyContainer.layer?.backgroundColor = NSColor.controlBackgroundColor.cgColor
        emptyContainer.layer?.cornerRadius = 8
        emptyContainer.layer?.borderWidth = 1
        emptyContainer.layer?.borderColor = NSColor.separatorColor.cgColor

        emptyTitleLabel.font = .systemFont(ofSize: 14, weight: .semibold)
        emptyTitleLabel.alignment = .center
        emptyTitleLabel.frame = NSRect(x: 40, y: 186, width: 544, height: 24)
        emptyContainer.addSubview(emptyTitleLabel)

        emptySubtitleLabel.font = .systemFont(ofSize: 12)
        emptySubtitleLabel.textColor = .secondaryLabelColor
        emptySubtitleLabel.alignment = .center
        emptySubtitleLabel.frame = NSRect(x: 60, y: 140, width: 504, height: 40)
        emptyContainer.addSubview(emptySubtitleLabel)

        emptyMarketBtn.bezelStyle = .rounded
        emptyMarketBtn.target = self
        emptyMarketBtn.action = #selector(onOpenMarket)
        emptyMarketBtn.frame = NSRect(x: 212, y: 92, width: 200, height: 30)
        emptyContainer.addSubview(emptyMarketBtn)
        content.addSubview(emptyContainer)

        importBtn.bezelStyle = .rounded
        importBtn.target = self
        importBtn.action = #selector(onImport)
        importBtn.frame = NSRect(x: 18, y: 16, width: 126, height: 28)
        content.addSubview(importBtn)

        folderBtn.bezelStyle = .rounded
        folderBtn.target = self
        folderBtn.action = #selector(onOpenFolder)
        folderBtn.frame = NSRect(x: 152, y: 16, width: 112, height: 28)
        content.addSubview(folderBtn)

        marketBtn.bezelStyle = .rounded
        marketBtn.target = self
        marketBtn.action = #selector(onOpenMarket)
        marketBtn.frame = NSRect(x: 476, y: 16, width: 166, height: 28)
        content.addSubview(marketBtn)
    }

    private static func formatNumber(_ val: Double, step: Double?, unit: String) -> String {
        let numStr: String
        if let st = step, st < 1.0 {
            let decimals = st < 0.09 ? 2 : 1
            numStr = String(format: "%.\(decimals)f", val)
        } else if abs(val - val.rounded()) < 1e-6 {
            numStr = String(Int(val.rounded()))
        } else {
            numStr = String(format: "%.2f", val)
        }
        return unit.isEmpty ? numStr : "\(numStr) \(unit)"
    }

    private static func nsColor(fromHex hex: String) -> NSColor {
        let norm = PluginSpec.normalizeHexColor(hex) ?? "#B45309"
        let s = String(norm.dropFirst())
        guard s.count == 6, let v = UInt32(s, radix: 16) else {
            return NSColor(srgbRed: 180/255, green: 83/255, blue: 9/255, alpha: 1)
        }
        return NSColor(
            srgbRed: CGFloat((v >> 16) & 0xFF) / 255.0,
            green: CGFloat((v >> 8) & 0xFF) / 255.0,
            blue: CGFloat(v & 0xFF) / 255.0,
            alpha: 1.0
        )
    }

    private static func hexString(from color: NSColor) -> String {
        let c = color.usingColorSpace(.sRGB) ?? color
        let r = max(0, min(255, Int((c.redComponent * 255).rounded())))
        let g = max(0, min(255, Int((c.greenComponent * 255).rounded())))
        let b = max(0, min(255, Int((c.blueComponent * 255).rounded())))
        return String(format: "#%02X%02X%02X", r, g, b)
    }

    func refresh() {
        window?.title = L("插件设置与管理", "Plugin Settings", "Настройки плагинов")
        headerLabel.stringValue = L(
            "选择左侧插件即可实时调整参数并自动保存；支持直接拖入 .kuroplugin 文件安装。",
            "Select a plugin to customize settings live (auto-saved); drag .kuroplugin files onto KuroCat to install.",
            "Выберите плагин слева для настройки; перетащите .kuroplugin на кота для установки."
        )
        emptyTitleLabel.stringValue = L("还没有安装插件", "No Plugins Installed", "Плагины не установлены")
        emptySubtitleLabel.stringValue = L(
            "前往皮肤与插件工坊下载番茄钟、隐私捂眼、悬停半透等免费插件，或导入本地 .kuroplugin 文件。",
            "Download free plugins (Pomodoro, Privacy Cover, Hover Fade, etc.) from the Workshop, or import a .kuroplugin file.",
            "Скачайте бесплатные плагины в Мастерской или импортируйте локальный файл .kuroplugin."
        )
        emptyMarketBtn.title = L("浏览插件工坊…", "Browse Plugin Workshop…", "Открыть магазин плагинов…")
        importBtn.title = L("导入插件…", "Import Plugin…", "Импорт…")
        folderBtn.title = L("打开目录", "Open Folder", "Папка")
        marketBtn.title = L("浏览插件工坊…", "Plugin Workshop…", "Магазин плагинов…")

        let items = PluginManager.shared.plugins
        let isEmpty = items.isEmpty
        emptyContainer.isHidden = !isEmpty
        listScrollView.isHidden = isEmpty
        detailScrollView.isHidden = isEmpty

        if isEmpty {
            selectedPluginId = nil
            return
        }
        if selectedPluginId == nil || !items.contains(where: { $0.id == selectedPluginId }) {
            selectedPluginId = items.first?.id
        }

        rebuildPluginList(items)
        if let selId = selectedPluginId, let plugin = PluginManager.shared.plugin(id: selId) {
            rebuildDetailPane(for: plugin)
        }
    }

    private func rebuildPluginList(_ items: [InstalledPlugin]) {
        for v in listDocView.subviews { v.removeFromSuperview() }
        let pad: CGFloat = 6
        let rowH: CGFloat = 42
        let gap: CGFloat = 4
        let contentW = max(194, listScrollView.contentSize.width)
        let totalH = max(listScrollView.contentSize.height, pad * 2 + CGFloat(items.count) * rowH + CGFloat(max(0, items.count - 1)) * gap)
        listDocView.frame = NSRect(x: 0, y: 0, width: contentW, height: totalH)

        for (index, plugin) in items.enumerated() {
            let y = pad + CGFloat(index) * (rowH + gap)
            let row = PluginRowView(frame: NSRect(x: pad, y: y, width: contentW - pad * 2, height: rowH))
            row.pluginId = plugin.id
            row.isSelected = (plugin.id == selectedPluginId)
            row.onSelect = { [weak self] pid in
                guard let self, self.selectedPluginId != pid else { return }
                self.selectedPluginId = pid
                self.refresh()
            }

            let cb = NSButton(checkboxWithTitle: "", target: self, action: #selector(onTogglePlugin(_:)))
            cb.state = plugin.enabled ? .on : .off
            cb.identifier = NSUserInterfaceItemIdentifier(plugin.id)
            cb.frame = NSRect(x: 8, y: 12, width: 18, height: 18)
            row.addSubview(cb)

            let nameLbl = NSTextField(labelWithString: plugin.spec.manifest.localizedName)
            nameLbl.font = .systemFont(ofSize: 12, weight: .medium)
            nameLbl.lineBreakMode = .byTruncatingTail
            nameLbl.frame = NSRect(x: 28, y: 5, width: row.bounds.width - 34, height: 16)
            row.addSubview(nameLbl)

            let verLbl = NSTextField(labelWithString: "v\(plugin.spec.manifest.version) · \(plugin.enabled ? L("已启用", "On", "Вкл.") : L("已停用", "Off", "Выкл."))")
            verLbl.font = .systemFont(ofSize: 10)
            verLbl.textColor = .secondaryLabelColor
            verLbl.lineBreakMode = .byTruncatingTail
            verLbl.frame = NSRect(x: 28, y: 22, width: row.bounds.width - 34, height: 14)
            row.addSubview(verLbl)

            listDocView.addSubview(row)
        }
    }

    private func rebuildDetailPane(for plugin: InstalledPlugin) {
        for v in detailDocView.subviews { v.removeFromSuperview() }
        numberValueLabels.removeAll()
        numberItemsByKey.removeAll()
        selectItemsByKey.removeAll()
        colorHexLabels.removeAll()

        let w = max(376, detailScrollView.contentSize.width)
        let pad: CGFloat = 14
        let innerW = w - pad * 2
        var y: CGFloat = 12

        let titleLbl = NSTextField(labelWithString: "\(plugin.spec.manifest.localizedName)  v\(plugin.spec.manifest.version)")
        titleLbl.font = .systemFont(ofSize: 14, weight: .semibold)
        titleLbl.lineBreakMode = .byTruncatingTail
        titleLbl.frame = NSRect(x: pad, y: y, width: innerW - 144, height: 20)
        detailDocView.addSubview(titleLbl)

        let resetBtn = NSButton(title: L("恢复默认", "Reset", "Сброс"), target: self, action: #selector(onResetSelectedPlugin))
        resetBtn.bezelStyle = .rounded
        resetBtn.controlSize = .small
        resetBtn.frame = NSRect(x: w - pad - 134, y: y - 1, width: 72, height: 22)
        detailDocView.addSubview(resetBtn)

        let delBtn = NSButton(title: L("删除", "Delete", "Удалить"), target: self, action: #selector(onDeleteSelectedPlugin))
        delBtn.bezelStyle = .rounded
        delBtn.controlSize = .small
        delBtn.frame = NSRect(x: w - pad - 58, y: y - 1, width: 58, height: 22)
        detailDocView.addSubview(delBtn)
        y += 24

        let descText = plugin.spec.manifest.localizedDescription
        if !descText.isEmpty {
            let descLbl = NSTextField(wrappingLabelWithString: descText)
            descLbl.font = .systemFont(ofSize: 11)
            descLbl.textColor = .secondaryLabelColor
            descLbl.frame = NSRect(x: pad, y: y, width: innerW, height: 28)
            detailDocView.addSubview(descLbl)
            y += 30
        }

        let enableCb = NSButton(checkboxWithTitle: L("启用此插件", "Enable this plugin", "Включить этот плагин"),
                                target: self, action: #selector(onToggleSelectedPlugin(_:)))
        enableCb.state = plugin.enabled ? .on : .off
        enableCb.font = .systemFont(ofSize: 12, weight: .medium)
        enableCb.frame = NSRect(x: pad, y: y, width: innerW, height: 20)
        detailDocView.addSubview(enableCb)
        y += 26

        let sep = NSBox(frame: NSRect(x: pad, y: y, width: innerW, height: 1))
        sep.boxType = .separator
        detailDocView.addSubview(sep)
        y += 10

        let schemaItems = PluginSpec.effectiveSettingsSchema(manifest: plugin.spec.manifest, currentConfig: plugin.config)
        let visibleItems = schemaItems.filter { PluginSpec.isSettingVisible($0, config: plugin.config) }
        renderedVisibleKeys = visibleItems.map { $0.key }

        if visibleItems.isEmpty {
            let noneLbl = NSTextField(wrappingLabelWithString: L(
                "此插件暂无可调参数（启用后自动生效）。",
                "This plugin has no configurable parameters (takes effect automatically when enabled).",
                "У этого плагина нет настраиваемых параметров (работает автоматически при включении)."
            ))
            noneLbl.font = .systemFont(ofSize: 11.5)
            noneLbl.textColor = .secondaryLabelColor
            noneLbl.frame = NSRect(x: pad, y: y + 8, width: innerW, height: 34)
            detailDocView.addSubview(noneLbl)
            y += 48
        } else {
            let labelW: CGFloat = 140
            let ctrlX: CGFloat = pad + labelW + 8
            let ctrlW: CGFloat = innerW - labelW - 8

            for item in visibleItems {
                let itemLabel = (CatSettings.shared.appLanguage == .zh)
                    ? (item.label.isEmpty ? item.labelEn : item.label)
                    : (item.labelEn.isEmpty ? item.label : item.labelEn)
                let curVal = plugin.config[item.key] ?? plugin.spec.manifest.defaultConfig[item.key]

                let lbl = NSTextField(labelWithString: itemLabel)
                lbl.font = .systemFont(ofSize: 12)
                lbl.lineBreakMode = .byTruncatingTail
                lbl.frame = NSRect(x: pad, y: y + 4, width: labelW, height: 18)
                detailDocView.addSubview(lbl)

                switch item.type {
                case .boolean:
                    let cb = NSButton(checkboxWithTitle: "", target: self, action: #selector(onPluginBoolChanged(_:)))
                    cb.state = (curVal?.boolValue == true) ? .on : .off
                    cb.identifier = NSUserInterfaceItemIdentifier(item.key)
                    cb.frame = NSRect(x: ctrlX, y: y + 3, width: 24, height: 20)
                    detailDocView.addSubview(cb)
                    y += 30

                case .number:
                    let curNum = curVal?.numberValue ?? item.minVal
                    let valW: CGFloat = 64
                    let sliderW = max(80, ctrlW - valW - 6)
                    let slider = NSSlider(value: curNum, minValue: item.minVal, maxValue: item.maxVal,
                                          target: self, action: #selector(onPluginNumberChanged(_:)))
                    slider.identifier = NSUserInterfaceItemIdentifier(item.key)
                    slider.isContinuous = true
                    slider.frame = NSRect(x: ctrlX, y: y + 3, width: sliderW, height: 20)
                    detailDocView.addSubview(slider)

                    let valLbl = NSTextField(labelWithString: Self.formatNumber(curNum, step: item.stepVal, unit: item.unit))
                    valLbl.font = .monospacedDigitSystemFont(ofSize: 11.5, weight: .medium)
                    valLbl.textColor = .secondaryLabelColor
                    valLbl.alignment = .right
                    valLbl.frame = NSRect(x: ctrlX + sliderW + 6, y: y + 4, width: valW, height: 18)
                    detailDocView.addSubview(valLbl)
                    numberValueLabels[item.key] = valLbl
                    numberItemsByKey[item.key] = item
                    y += 30

                case .select:
                    let popup = NSPopUpButton(frame: NSRect(x: ctrlX, y: y + 1, width: ctrlW, height: 24), pullsDown: false)
                    popup.identifier = NSUserInterfaceItemIdentifier(item.key)
                    let isZh = (CatSettings.shared.appLanguage == .zh)
                    for opt in item.options {
                        popup.addItem(withTitle: isZh ? opt.label : opt.labelEn)
                    }
                    let curStr = curVal?.stringValue ?? ""
                    if let selIdx = item.options.firstIndex(where: { $0.value == curStr }) {
                        popup.selectItem(at: selIdx)
                    }
                    popup.target = self
                    popup.action = #selector(onPluginSelectChanged(_:))
                    detailDocView.addSubview(popup)
                    selectItemsByKey[item.key] = item
                    y += 32

                case .color:
                    let curHex = PluginSpec.normalizeHexColor(curVal?.stringValue ?? "#B45309") ?? "#B45309"
                    let well = NSColorWell(frame: NSRect(x: ctrlX, y: y + 2, width: 44, height: 22))
                    if #available(macOS 13.0, *) { well.colorWellStyle = .minimal }
                    if #available(macOS 14.0, *) { well.supportsAlpha = false }
                    well.color = Self.nsColor(fromHex: curHex)
                    well.identifier = NSUserInterfaceItemIdentifier(item.key)
                    well.target = self
                    well.action = #selector(onPluginColorChanged(_:))
                    detailDocView.addSubview(well)

                    let hexLbl = NSTextField(labelWithString: curHex)
                    hexLbl.font = .monospacedDigitSystemFont(ofSize: 11.5, weight: .regular)
                    hexLbl.textColor = .secondaryLabelColor
                    hexLbl.frame = NSRect(x: ctrlX + 52, y: y + 4, width: 84, height: 18)
                    detailDocView.addSubview(hexLbl)
                    colorHexLabels[item.key] = hexLbl
                    y += 30

                case .string:
                    let tf = NSTextField(string: curVal?.stringValue ?? "")
                    tf.identifier = NSUserInterfaceItemIdentifier(item.key)
                    tf.font = .systemFont(ofSize: 12)
                    tf.delegate = self
                    tf.target = self
                    tf.action = #selector(onPluginStringCommitted(_:))
                    tf.frame = NSRect(x: ctrlX, y: y + 2, width: ctrlW, height: 22)
                    detailDocView.addSubview(tf)
                    y += 30
                }
            }
        }

        detailDocView.frame = NSRect(x: 0, y: 0, width: w, height: max(detailScrollView.contentSize.height, y + 12))
    }

    private func visibleKeys(for plugin: InstalledPlugin) -> [String] {
        let schemaItems = PluginSpec.effectiveSettingsSchema(manifest: plugin.spec.manifest, currentConfig: plugin.config)
        return schemaItems.filter { PluginSpec.isSettingVisible($0, config: plugin.config) }.map { $0.key }
    }

    private func rebuildDetailPreservingScroll(for plugin: InstalledPlugin) {
        let savedOrigin = detailScrollView.contentView.bounds.origin
        rebuildDetailPane(for: plugin)
        let maxY = max(0, detailDocView.frame.height - detailScrollView.contentSize.height)
        detailScrollView.contentView.scroll(to: NSPoint(x: 0, y: min(savedOrigin.y, maxY)))
        detailScrollView.reflectScrolledClipView(detailScrollView.contentView)
    }

    @objc private func onTogglePlugin(_ sender: NSButton) {
        guard let id = sender.identifier?.rawValue else { return }
        PluginManager.shared.setEnabled(id: id, enabled: sender.state == .on)
        if PluginManager.shared.onChange == nil { refresh() }
    }

    @objc private func onToggleSelectedPlugin(_ sender: NSButton) {
        guard let id = selectedPluginId else { return }
        PluginManager.shared.setEnabled(id: id, enabled: sender.state == .on)
        if PluginManager.shared.onChange == nil { refresh() }
    }

    @objc private func onResetSelectedPlugin() {
        guard let id = selectedPluginId else { return }
        PluginManager.shared.resetConfig(id: id, notify: true)
        if PluginManager.shared.onChange == nil { refresh() }
    }

    @objc private func onDeleteSelectedPlugin() {
        guard let id = selectedPluginId, let plugin = PluginManager.shared.plugin(id: id) else { return }
        let pName = plugin.spec.manifest.localizedName
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = L(
            "删除插件「\(pName)」？",
            "Delete plugin “\(pName)”?",
            "Удалить плагин «\(pName)»?"
        )
        alert.informativeText = L(
            "此操作将从插件目录永久删除该 .kuroplugin 文件并清除其配置，删除后需重新导入。",
            "This will permanently remove the .kuroplugin file and its saved settings. You will need to import it again to use it.",
            "Файл .kuroplugin и его настройки будут удалены безвозвратно. Чтобы использовать плагин снова, его придётся импортировать заново."
        )
        let delBtn = alert.addButton(withTitle: L("🗑 删除", "🗑 Delete", "🗑 Удалить"))
        if #available(macOS 11.0, *) { delBtn.hasDestructiveAction = true }
        alert.addButton(withTitle: L("取消", "Cancel", "Отмена"))

        let performDelete: (NSApplication.ModalResponse) -> Void = { [weak self] resp in
            guard resp == .alertFirstButtonReturn else { return }
            PluginManager.shared.remove(id: id)
            if PluginManager.shared.onChange == nil { self?.refresh() }
        }
        if let win = window {
            alert.beginSheetModal(for: win, completionHandler: performDelete)
        } else {
            performDelete(alert.runModal())
        }
    }

    @objc private func onPluginBoolChanged(_ sender: NSButton) {
        guard let id = selectedPluginId, let key = sender.identifier?.rawValue else { return }
        PluginManager.shared.patchConfig(id: id, patch: [key: sender.state == .on], notify: true)
        if let plugin = PluginManager.shared.plugin(id: id),
           visibleKeys(for: plugin) != renderedVisibleKeys {
            rebuildDetailPreservingScroll(for: plugin)
        }
    }

    @objc private func onPluginNumberChanged(_ sender: NSSlider) {
        guard let id = selectedPluginId, let key = sender.identifier?.rawValue,
              let item = numberItemsByKey[key] else { return }
        var val = max(item.minVal, min(item.maxVal, sender.doubleValue))
        if let st = item.stepVal, st > 0 {
            let steps = ((val - item.minVal) / st).rounded()
            val = max(item.minVal, min(item.maxVal, item.minVal + steps * st))
            val = (val * 1_000_000.0).rounded() / 1_000_000.0
        }
        numberValueLabels[key]?.stringValue = Self.formatNumber(val, step: item.stepVal, unit: item.unit)
        PluginManager.shared.patchConfig(id: id, patch: [key: val], notify: true)
    }

    @objc private func onPluginSelectChanged(_ sender: NSPopUpButton) {
        guard let id = selectedPluginId, let key = sender.identifier?.rawValue,
              let item = selectItemsByKey[key] else { return }
        let idx = sender.indexOfSelectedItem
        guard idx >= 0 && idx < item.options.count else { return }
        PluginManager.shared.patchConfig(id: id, patch: [key: item.options[idx].value], notify: true)
        if let plugin = PluginManager.shared.plugin(id: id),
           visibleKeys(for: plugin) != renderedVisibleKeys {
            rebuildDetailPreservingScroll(for: plugin)
        }
    }

    @objc private func onPluginColorChanged(_ sender: NSColorWell) {
        guard let id = selectedPluginId, let key = sender.identifier?.rawValue else { return }
        let hex = Self.hexString(from: sender.color)
        colorHexLabels[key]?.stringValue = hex
        PluginManager.shared.patchConfig(id: id, patch: [key: hex], notify: true)
    }

    @objc private func onPluginStringCommitted(_ sender: NSTextField) {
        guard let id = selectedPluginId, let key = sender.identifier?.rawValue else { return }
        PluginManager.shared.patchConfig(id: id, patch: [key: sender.stringValue], notify: true)
    }

    func controlTextDidEndEditing(_ obj: Notification) {
        if let tf = obj.object as? NSTextField {
            onPluginStringCommitted(tf)
        }
    }

    @objc private func onImport() {
        onRequestImport?()
        if PluginManager.shared.onChange == nil { refresh() }
    }

    @objc private func onOpenFolder() {
        PluginManager.shared.openPluginsFolder()
    }

    @objc private func onOpenMarket() {
        PluginManager.shared.openPluginMarket()
    }
}
