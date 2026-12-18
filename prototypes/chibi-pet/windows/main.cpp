#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <gdiplus.h>

#include "ChibiConfig.hpp"
#include "ChibiKeySound.hpp"
#include "ChibiPhysics.hpp"
#include "ChibiRenderer.hpp"
#include "ChibiRig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

constexpr UINT kWmTrayIcon = WM_APP + 101;
constexpr UINT_PTR kTimerFrame = 1;
constexpr UINT_PTR kTimerWatchdog = 2;
constexpr UINT_PTR kTimerSettingsStats = 3;

constexpr UINT kActiveFrameMs = 16;   // ~60 FPS
constexpr UINT kIdleFrameMs = 83;     // ~12 FPS
constexpr UINT kWatchdogMs = 400;     // Fullscreen / Alt-drag / stats flush

// Context / tray menu IDs
constexpr UINT kIdmStatsHeader = 1000;
constexpr UINT kIdmOpenSettings = 1001;
constexpr UINT kIdmToggleVisible = 1002;
constexpr UINT kIdmToggleAutoStart = 1003;
constexpr UINT kIdmToggleClickThrough = 1004;
constexpr UINT kIdmResetPosSize = 1005;
constexpr UINT kIdmQuit = 1006;
constexpr UINT kIdmAccBase = 2000;

// Settings dialog control IDs
constexpr int kIdcStatsLabel = 3001;
constexpr int kIdcResetBtn = 3002;
constexpr int kIdcScaleSlider = 3010;
constexpr int kIdcScaleVal = 3011;
constexpr int kIdcObsCombo = 3012;
constexpr int kIdcMirrorChk = 3013;
constexpr int kIdcCrownChk = 3014;
constexpr int kIdcWingsChk = 3015;
constexpr int kIdcSoundCombo = 3020;
constexpr int kIdcVolSlider = 3021;
constexpr int kIdcVolVal = 3022;
constexpr int kIdcKeyBubbleChk = 3023;
constexpr int kIdcKeyCharChk = 3024;
constexpr int kIdcMouseHlChk = 3025;
constexpr int kIdcAutoStartChk = 3030;
constexpr int kIdcTopmostChk = 3031;
constexpr int kIdcAutoHideFsChk = 3032;
constexpr int kIdcClickThroughChk = 3033;
constexpr int kIdcShockedChk = 3040;
constexpr int kIdcDizzyChk = 3041;
constexpr int kIdcPetChk = 3042;
constexpr int kIdcCloseBtn = 3050;

constexpr double kMinUserScale = 0.45;
constexpr double kMaxUserScale = 2.50;

constexpr wchar_t kAutoStartRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kAutoStartValueName[] = L"KuroChibiPet";

UINT g_wmTaskbarCreated = 0;

void enableBestDpiAwareness() {
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiCtxFn>(
            reinterpret_cast<void*>(GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"))
        );
        if (fn && fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) {
            return;
        }
    }
    if (HMODULE hShcore = LoadLibraryW(L"shcore.dll")) {
        using SetDpiAwareFn = HRESULT(WINAPI*)(int);
        auto fn = reinterpret_cast<SetDpiAwareFn>(
            reinterpret_cast<void*>(GetProcAddress(hShcore, "SetProcessDpiAwareness"))
        );
        const bool ok = (fn && SUCCEEDED(fn(2)));
        FreeLibrary(hShcore);
        if (ok) return;
    }
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        using SetSysDpiFn = BOOL(WINAPI*)();
        auto fn = reinterpret_cast<SetSysDpiFn>(
            reinterpret_cast<void*>(GetProcAddress(hUser32, "SetProcessDPIAware"))
        );
        if (fn) fn();
    }
}

UINT getWindowDpiSafe(HWND hwnd) {
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(hUser32, "GetDpiForWindow"))
        );
        if (fn && hwnd) {
            UINT dpi = fn(hwnd);
            if (dpi >= 48 && dpi <= 480) return dpi;
        }
    }
    HDC dc = GetDC(hwnd);
    UINT dpi = 96;
    if (dc) {
        int px = GetDeviceCaps(dc, LOGPIXELSX);
        if (px >= 48 && px <= 480) dpi = static_cast<UINT>(px);
        ReleaseDC(hwnd, dc);
    }
    return dpi;
}

double nowMilliseconds() {
    static LARGE_INTEGER freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    if (freq.QuadPart <= 0) return static_cast<double>(GetTickCount64());
    return static_cast<double>(counter.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

std::string getTodayDateString() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
                  static_cast<unsigned>(st.wYear),
                  static_cast<unsigned>(st.wMonth),
                  static_cast<unsigned>(st.wDay));
    return std::string(buf);
}

std::wstring getCurrentExeFullPath() {
    std::vector<wchar_t> buf(MAX_PATH * 4, L'\0');
    DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size() - 1));
    if (len == 0) return L"";
    return std::wstring(buf.data(), len);
}

std::wstring getExeDirectory() {
    std::wstring full = getCurrentExeFullPath();
    if (full.empty()) return L".";
    size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return L".";
    return full.substr(0, slash);
}

std::wstring getParentDirectory(const std::wstring& dir) {
    size_t end = dir.size();
    while (end > 1 && (dir[end - 1] == L'\\' || dir[end - 1] == L'/')) --end;
    size_t slash = dir.find_last_of(L"\\/", end - 1);
    if (slash == std::wstring::npos) return dir;
    return dir.substr(0, slash);
}

bool fileExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

bool readFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE hFile = CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }

    out.resize(static_cast<size_t>(fileSize.QuadPart));
    DWORD totalRead = 0;
    while (totalRead < static_cast<DWORD>(fileSize.QuadPart)) {
        DWORD chunk = 0;
        if (!ReadFile(hFile, &out[totalRead], static_cast<DWORD>(fileSize.QuadPart) - totalRead, &chunk, nullptr) || chunk == 0) {
            CloseHandle(hFile);
            return false;
        }
        totalRead += chunk;
    }
    CloseHandle(hFile);
    return true;
}

bool writeFileUtf8Atomic(const std::wstring& path, const std::string& content) {
    const std::wstring tmpPath = path + L".tmp";
    HANDLE hFile = CreateFileW(
        tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        // Fallback: direct overwrite
        hFile = CreateFileW(
            path.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
        );
        if (hFile == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const BOOL ok = WriteFile(hFile, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
        CloseHandle(hFile);
        return ok && written == static_cast<DWORD>(content.size());
    }

    DWORD written = 0;
    const BOOL ok = WriteFile(hFile, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    CloseHandle(hFile);
    if (!ok || written != static_cast<DWORD>(content.size())) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        CopyFileW(tmpPath.c_str(), path.c_str(), FALSE);
        DeleteFileW(tmpPath.c_str());
    }
    return true;
}

// --- Windows Auto-Start (HKCU\Software\Microsoft\Windows\CurrentVersion\Run\KuroChibiPet) ---

std::wstring stripWrappingQuotes(const std::wstring& raw) {
    size_t start = 0;
    while (start < raw.size() && (raw[start] == L' ' || raw[start] == L'\t')) ++start;
    size_t end = raw.size();
    while (end > start && (raw[end - 1] == L' ' || raw[end - 1] == L'\t' || raw[end - 1] == L'\0')) --end;
    if (end - start >= 2 && raw[start] == L'"' && raw[end - 1] == L'"') {
        ++start;
        --end;
    }
    return raw.substr(start, end - start);
}

bool isAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAutoStartRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD byteSize = 0;
    if (RegQueryValueExW(hKey, kAutoStartValueName, nullptr, &type, nullptr, &byteSize) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || byteSize == 0 || byteSize > 8192) {
        RegCloseKey(hKey);
        return false;
    }
    std::vector<wchar_t> buf(byteSize / sizeof(wchar_t) + 2, L'\0');
    const bool readOk = (RegQueryValueExW(
        hKey, kAutoStartValueName, nullptr, &type,
        reinterpret_cast<BYTE*>(buf.data()), &byteSize
    ) == ERROR_SUCCESS);
    RegCloseKey(hKey);
    if (!readOk) return false;

    const std::wstring regPath = stripWrappingQuotes(std::wstring(buf.data()));
    const std::wstring exePath = getCurrentExeFullPath();
    if (regPath.empty() || exePath.empty()) return false;
    return _wcsicmp(regPath.c_str(), exePath.c_str()) == 0;
}

bool setAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(
            HKEY_CURRENT_USER, kAutoStartRegPath, 0, nullptr, 0,
            KEY_WRITE | KEY_READ, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        const std::wstring exePath = getCurrentExeFullPath();
        if (!exePath.empty()) {
            const std::wstring quoted = L"\"" + exePath + L"\"";
            const DWORD bytes = static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t));
            ok = (RegSetValueExW(
                hKey, kAutoStartValueName, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(quoted.c_str()), bytes
            ) == ERROR_SUCCESS);
        }
    } else {
        LSTATUS st = RegDeleteValueW(hKey, kAutoStartValueName);
        ok = (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok && (isAutoStartEnabled() == enable);
}

// --- Fullscreen & topmost detection ---

bool isForegroundFullscreen(HWND selfHwnd, HWND settingsHwnd) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == selfHwnd || fg == settingsHwnd || fg == GetDesktopWindow() || fg == GetShellWindow()) {
        return false;
    }
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 63);
    if (wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Progman") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        return false;
    }
    RECT wr{};
    if (!GetWindowRect(fg, &wr)) return false;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return wr.left <= mi.rcMonitor.left + 2 &&
           wr.top <= mi.rcMonitor.top + 2 &&
           wr.right >= mi.rcMonitor.right - 2 &&
           wr.bottom >= mi.rcMonitor.bottom - 2;
}

bool hasVisibleWindowAbove(HWND hwnd) {
    if (!hwnd) return false;
    HWND prev = GetWindow(hwnd, GW_HWNDPREV);
    int steps = 0;
    while (prev && steps++ < 16) {
        if (IsWindowVisible(prev)) {
            RECT r{};
            if (GetWindowRect(prev, &r) && (r.right - r.left) > 4 && (r.bottom - r.top) > 4) {
                return true;
            }
        }
        prev = GetWindow(prev, GW_HWNDPREV);
    }
    return false;
}

bool isWideKeyVKey(unsigned int vkey) {
    switch (vkey) {
        case VK_SPACE:
        case VK_RETURN:
        case VK_BACK:
        case VK_TAB:
        case VK_SHIFT:
        case VK_LSHIFT:
        case VK_RSHIFT:
        case VK_CAPITAL:
            return true;
        default:
            return false;
    }
}

bool findRigInCharactersRoot(const std::wstring& charsRoot, const std::wstring& preferredSlug, std::wstring& outCharDir, std::wstring& outRigPath) {
    if (!preferredSlug.empty()) {
        std::wstring dir = charsRoot + L"\\" + preferredSlug;
        std::wstring rig = dir + L"\\rig.json";
        if (fileExists(rig)) {
            outCharDir = dir;
            outRigPath = rig;
            return true;
        }
    }

    std::wstring pattern = charsRoot + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return false;

    bool found = false;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            std::wstring name(fd.cFileName);
            if (name != L"." && name != L"..") {
                std::wstring dir = charsRoot + L"\\" + name;
                std::wstring rig = dir + L"\\rig.json";
                if (fileExists(rig)) {
                    outCharDir = dir;
                    outRigPath = rig;
                    found = true;
                    break;
                }
            }
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    return found;
}

bool discoverCharacterPack(const std::wstring& requestedSlug, std::wstring& outCharDir, std::wstring& outRigPath) {
    const std::wstring exeDir = getExeDirectory();
    const std::wstring parentDir = getParentDirectory(exeDir);
    const std::wstring slug = requestedSlug.empty() ? L"xhs-gold-oc" : requestedSlug;

    if (findRigInCharactersRoot(exeDir + L"\\characters", slug, outCharDir, outRigPath)) return true;
    if (parentDir != exeDir && findRigInCharactersRoot(parentDir + L"\\characters", slug, outCharDir, outRigPath)) return true;
    return false;
}

HICON createChibiTrayIcon(bool& outOwnsIcon) {
    outOwnsIcon = false;
    Gdiplus::Bitmap bmp(32, 32, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&bmp);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));

    Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, 255, 214, 88));
    Gdiplus::Pen borderPen(Gdiplus::Color(255, 59, 83, 123), 2.2f);
    g.FillEllipse(&bgBrush, 2.0f, 2.0f, 28.0f, 28.0f);
    g.DrawEllipse(&borderPen, 2.0f, 2.0f, 28.0f, 28.0f);

    Gdiplus::PointF tuft[3] = {{13.0f, 5.0f}, {17.0f, 1.0f}, {20.0f, 6.0f}};
    g.FillPolygon(&bgBrush, tuft, 3);

    Gdiplus::SolidBrush faceBrush(Gdiplus::Color(255, 255, 244, 232));
    g.FillEllipse(&faceBrush, 7.0f, 9.0f, 18.0f, 16.0f);

    Gdiplus::SolidBrush eyeBrush(Gdiplus::Color(255, 59, 83, 123));
    g.FillEllipse(&eyeBrush, 10.5f, 15.0f, 3.6f, 4.4f);
    g.FillEllipse(&eyeBrush, 17.9f, 15.0f, 3.6f, 4.4f);

    Gdiplus::SolidBrush glintBrush(Gdiplus::Color(255, 255, 232, 120));
    g.FillEllipse(&glintBrush, 11.4f, 15.7f, 1.6f, 1.6f);
    g.FillEllipse(&glintBrush, 18.8f, 15.7f, 1.6f, 1.6f);

    Gdiplus::Pen smilePen(Gdiplus::Color(255, 196, 108, 108), 1.5f);
    g.DrawArc(&smilePen, 13.5f, 18.2f, 5.0f, 3.5f, 15.0f, 150.0f);

    HICON hIcon = nullptr;
    if (bmp.GetHICON(&hIcon) == Gdiplus::Ok && hIcon != nullptr) {
        outOwnsIcon = true;
        return hIcon;
    }
    return LoadIconW(nullptr, IDI_APPLICATION);
}

struct AppState;
LRESULT CALLBACK settingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

struct AppState {
    HWND hwnd = nullptr;
    HWND settingsHwnd = nullptr;
    HFONT settingsFont = nullptr;
    HFONT settingsBoldFont = nullptr;
    bool syncingSettingsUi = false;
    HINSTANCE hInstance = nullptr;

    chibi::ChibiConfig config;
    std::wstring configPath;
    bool statsDirty = false;
    double lastStatsSaveMs = 0.0;

    chibi::ChibiPhysics physics;
    chibi::ChibiRenderer renderer;
    chibi::ChibiKeySoundPlayer keySound;

    // Offscreen 32bpp top-down DIB for UpdateLayeredWindow
    HDC memDC = nullptr;
    HBITMAP dibBmp = nullptr;
    HBITMAP oldBmp = nullptr;
    void* dibBits = nullptr;
    int bufW = 0;
    int bufH = 0;

    // Window geometry & interaction state
    int winX = 100;
    int winY = 100;
    double userScale = 1.0;
    double dpiScale = 1.0;
    bool visible = true;
    bool hiddenByFullscreen = false;
    bool effectiveClickThrough = false;

    bool isDragging = false;
    bool dragMoved = false;
    POINT dragStartCursor{};
    POINT dragStartWin{};
    POINT lastDragCursor{};
    double lastDragMoveMs = 0.0;

    // Active physical keys to filter OS auto-repeat
    std::unordered_set<uint32_t> downRawKeys;

    // Adaptive timer state
    UINT currentTimerMs = 0;
    double lastTickMs = 0.0;

    // Tray icon
    NOTIFYICONDATAW nid{};
    HICON trayIcon = nullptr;
    bool ownsTrayIcon = false;
    bool trayAdded = false;

    std::wstring formatTodayStatsText() const {
        wchar_t buf[128];
        std::swprintf(
            buf, sizeof(buf) / sizeof(buf[0]),
            L"今日敲键 %llu 次 · 点击 %llu 次",
            static_cast<unsigned long long>(config.todayKeys),
            static_cast<unsigned long long>(config.todayClicks)
        );
        return std::wstring(buf);
    }

    void loadConfigFromDisk() {
        configPath = getExeDirectory() + L"\\chibi-config.ini";
        std::string raw;
        if (readFileUtf8(configPath, raw)) {
            chibi::parseConfigIni(raw, config);
        }
        config.clampValues();
        config.ensureStatsDate(getTodayDateString());
        userScale = config.userScale;
    }

    void syncConfigFromRuntime() {
        config.hasSavedPos = true;
        config.posX = winX;
        config.posY = winY;
        config.userScale = userScale;
        for (const auto& acc : physics.rig.accessories) {
            config.accessories[acc.id] = physics.isAccessoryEnabled(acc.id);
        }
        config.clampValues();
    }

    void saveConfigToDisk() {
        if (configPath.empty()) return;
        syncConfigFromRuntime();
        config.ensureStatsDate(getTodayDateString());
        writeFileUtf8Atomic(configPath, chibi::serializeConfigIni(config));
        statsDirty = false;
        lastStatsSaveMs = nowMilliseconds();
    }

    void applyConfigToRuntime() {
        userScale = chibi::clampVal(config.userScale, kMinUserScale, kMaxUserScale);
        physics.enableShocked = config.enableShocked;
        physics.enableDizzy = config.enableDizzy;
        physics.enablePet = config.enablePet;
        for (const auto& acc : physics.rig.accessories) {
            auto it = config.accessories.find(acc.id);
            if (it != config.accessories.end()) {
                physics.accessoryEnabled[acc.id] = it->second;
            }
        }
        keySound.configure(config.keySoundProfile, config.keySoundVolume);
        applyWindowZOrderAndClickThrough();
    }

    chibi::RenderOptions currentRenderOptions() const {
        chibi::RenderOptions opts;
        opts.mirrorX = config.mirrorX;
        opts.showKeyBubble = config.showKeyBubble;
        opts.showKeyChar = config.showKeyChar;
        opts.showMouseHighlight = config.showMouseHighlight;
        opts.obsBgMode = static_cast<chibi::ObsBgMode>(config.obsBgMode);
        return opts;
    }

    void destroyBuffer() {
        if (memDC && oldBmp) {
            SelectObject(memDC, oldBmp);
            oldBmp = nullptr;
        }
        if (dibBmp) {
            DeleteObject(dibBmp);
            dibBmp = nullptr;
            dibBits = nullptr;
        }
        if (memDC) {
            DeleteDC(memDC);
            memDC = nullptr;
        }
        bufW = 0;
        bufH = 0;
    }

    bool ensureBuffer(int w, int h) {
        w = std::max(64, w);
        h = std::max(64, h);
        if (dibBmp && bufW == w && bufH == h) return true;
        destroyBuffer();

        HDC screenDC = GetDC(nullptr);
        memDC = CreateCompatibleDC(screenDC);
        ReleaseDC(nullptr, screenDC);
        if (!memDC) return false;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down 32bpp DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        dibBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
        if (!dibBmp || !dibBits) {
            destroyBuffer();
            return false;
        }
        oldBmp = static_cast<HBITMAP>(SelectObject(memDC, dibBmp));
        bufW = w;
        bufH = h;
        return true;
    }

    void computeTargetWindowSize(int& outW, int& outH) const {
        const double totalScale = userScale * dpiScale;
        outW = std::max(64, static_cast<int>(std::round(physics.rig.canvasWidth * totalScale)));
        outH = std::max(64, static_cast<int>(std::round(physics.rig.canvasHeight * totalScale)));
    }

    void clampPositionToVirtualScreen() {
        int w = 360, h = 320;
        computeTargetWindowSize(w, h);
        const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int vw = std::max(640, GetSystemMetrics(SM_CXVIRTUALSCREEN));
        const int vh = std::max(480, GetSystemMetrics(SM_CYVIRTUALSCREEN));
        const int minX = vx - w + 48;
        const int maxX = vx + vw - 48;
        const int minY = vy - h + 48;
        const int maxY = vy + vh - 48;
        winX = std::max(minX, std::min(maxX, winX));
        winY = std::max(minY, std::min(maxY, winY));
    }

    void placeDefaultPosition() {
        int w = 360;
        int h = 320;
        computeTargetWindowSize(w, h);
        RECT workArea{};
        if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
            workArea.left = 0;
            workArea.top = 0;
            workArea.right = GetSystemMetrics(SM_CXSCREEN);
            workArea.bottom = GetSystemMetrics(SM_CYSCREEN);
        }
        const int margin = static_cast<int>(std::round(24.0 * dpiScale));
        winX = workArea.right - w - margin;
        winY = workArea.bottom - h - margin;
    }

    bool isEffectivelyVisible() const {
        return visible && !hiddenByFullscreen;
    }

    void updateTimerRate(bool forceActive = false) {
        if (!hwnd) return;
        if (!isEffectivelyVisible()) {
            if (currentTimerMs != 0) {
                KillTimer(hwnd, kTimerFrame);
                currentTimerMs = 0;
            }
            return;
        }
        const double now = nowMilliseconds();
        const bool idle = !forceActive && physics.isIdle(now);
        const UINT desired = idle ? kIdleFrameMs : kActiveFrameMs;
        if (desired != currentTimerMs) {
            SetTimer(hwnd, kTimerFrame, desired, nullptr);
            currentTimerMs = desired;
        }
    }

    void syncEffectiveClickThrough() {
        if (!hwnd) return;
        const bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        const bool wantTransparent = config.clickThrough && !altHeld && !isDragging;
        if (wantTransparent == effectiveClickThrough) return;
        effectiveClickThrough = wantTransparent;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (wantTransparent) {
            ex |= WS_EX_TRANSPARENT;
        } else {
            ex &= ~WS_EX_TRANSPARENT;
        }
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(
            hwnd,
            config.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED
        );
    }

    void applyWindowZOrderAndClickThrough() {
        if (!hwnd) return;
        const bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        effectiveClickThrough = config.clickThrough && !altHeld && !isDragging;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (effectiveClickThrough) {
            ex |= WS_EX_TRANSPARENT;
        } else {
            ex &= ~WS_EX_TRANSPARENT;
        }
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(
            hwnd,
            config.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED
        );
    }

    void presentFrame(double nowMs) {
        if (!hwnd || !isEffectivelyVisible()) return;
        int targetW = 0;
        int targetH = 0;
        computeTargetWindowSize(targetW, targetH);
        if (!ensureBuffer(targetW, targetH)) return;

        renderer.renderToDIB(dibBits, bufW, bufH, physics, nowMs, currentRenderOptions());

        HDC screenDC = GetDC(nullptr);
        if (!screenDC) return;
        POINT ptDst{winX, winY};
        SIZE szWnd{bufW, bufH};
        POINT ptSrc{0, 0};
        BLENDFUNCTION blend{};
        blend.BlendOp = AC_SRC_OVER;
        blend.BlendFlags = 0;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(hwnd, screenDC, &ptDst, &szWnd, memDC, &ptSrc, 0, &blend, ULW_ALPHA);
        ReleaseDC(nullptr, screenDC);
    }

    void addOrRestoreTrayIcon() {
        if (!hwnd) return;
        nid = {};
        nid.cbSize = sizeof(NOTIFYICONDATAW);
        nid.hWnd = hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = kWmTrayIcon;
        nid.hIcon = trayIcon;
        std::wstring tip = chibi::utf8ToWide(physics.rig.name.empty() ? "Q版桌宠" : physics.rig.name);
        tip += L" · 桌宠（右键设置）";
        wcsncpy(nid.szTip, tip.c_str(), (sizeof(nid.szTip) / sizeof(nid.szTip[0])) - 1);

        if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        }
        trayAdded = true;
    }

    void removeTrayIcon() {
        if (trayAdded && hwnd) {
            Shell_NotifyIconW(NIM_DELETE, &nid);
            trayAdded = false;
        }
    }

    void showContextMenu(POINT screenPt) {
        config.ensureStatsDate(getTodayDateString());
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        const std::wstring statsLine = formatTodayStatsText();
        AppendMenuW(menu, MF_STRING | MF_DISABLED | MF_GRAYED, kIdmStatsHeader, statsLine.c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING, kIdmOpenSettings, L"桌宠设置…");
        AppendMenuW(menu, MF_STRING, kIdmToggleVisible, visible ? L"隐藏桌宠" : L"显示桌宠");
        AppendMenuW(menu, MF_STRING | (isAutoStartEnabled() ? MF_CHECKED : MF_UNCHECKED), kIdmToggleAutoStart, L"开机自动启动");
        AppendMenuW(menu, MF_STRING | (config.clickThrough ? MF_CHECKED : MF_UNCHECKED), kIdmToggleClickThrough, L"鼠标穿透（按住 Alt+左键可拖动）");

        if (!physics.rig.accessories.empty()) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            for (size_t i = 0; i < physics.rig.accessories.size(); ++i) {
                const auto& acc = physics.rig.accessories[i];
                const bool enabled = physics.isAccessoryEnabled(acc.id);
                std::wstring label = chibi::utf8ToWide(acc.label);
                AppendMenuW(
                    menu,
                    MF_STRING | (enabled ? MF_CHECKED : MF_UNCHECKED),
                    kIdmAccBase + static_cast<UINT>(i),
                    label.c_str()
                );
            }
        }

        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kIdmResetPosSize, L"重置位置与大小");
        AppendMenuW(menu, MF_STRING, kIdmQuit, L"退出");

        SetForegroundWindow(hwnd);
        TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_BOTTOMALIGN, screenPt.x, screenPt.y, hwnd, nullptr);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    void registerRawInput() {
        RAWINPUTDEVICE devs[2]{};
        devs[0].usUsagePage = 0x01;
        devs[0].usUsage = 0x06;
        devs[0].dwFlags = RIDEV_INPUTSINK;
        devs[0].hwndTarget = hwnd;
        devs[1].usUsagePage = 0x01;
        devs[1].usUsage = 0x02;
        devs[1].dwFlags = RIDEV_INPUTSINK;
        devs[1].hwndTarget = hwnd;
        RegisterRawInputDevices(devs, 2, sizeof(RAWINPUTDEVICE));
    }

    void handleRawInput(HRAWINPUT hRawInput) {
        UINT size = 0;
        if (GetRawInputData(hRawInput, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0) {
            return;
        }
        std::vector<BYTE> buffer(size);
        if (GetRawInputData(hRawInput, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) {
            return;
        }

        const auto* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
        const double now = nowMilliseconds();

        if (raw->header.dwType == RIM_TYPEKEYBOARD) {
            const RAWKEYBOARD& kb = raw->data.keyboard;
            if (kb.VKey == 0xFF) return;
            const bool isBreak = (kb.Flags & RI_KEY_BREAK) != 0;
            const bool isE0 = (kb.Flags & RI_KEY_E0) != 0;
            const uint32_t rawKeyId = (static_cast<uint32_t>(kb.VKey) << 16) |
                                      (static_cast<uint32_t>(kb.MakeCode & 0x7FFFu) << 1) |
                                      (isE0 ? 1u : 0u);
            const chibi::KeyMapping km = chibi::vkToDomCode(kb.VKey, kb.MakeCode, kb.Flags);
            const bool wide = isWideKeyVKey(kb.VKey);

            if (kb.VKey == VK_MENU || kb.VKey == VK_LMENU || kb.VKey == VK_RMENU) {
                syncEffectiveClickThrough();
            }

            if (!isBreak) {
                if (downRawKeys.insert(rawKeyId).second) {
                    config.ensureStatsDate(getTodayDateString());
                    ++config.todayKeys;
                    statsDirty = true;
                    physics.triggerKeyPress(km.code, km.label, now);
                    keySound.keyDown(wide);
                    updateTimerRate(true);
                }
            } else {
                if (downRawKeys.erase(rawKeyId) > 0) {
                    keySound.keyUp(wide);
                }
                physics.onKeyRelease(km.code);
            }
        } else if (raw->header.dwType == RIM_TYPEMOUSE) {
            const RAWMOUSE& m = raw->data.mouse;
            const USHORT bf = m.usButtonFlags;
            const bool anyDown = (bf & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_DOWN)) != 0;
            const bool anyUp = (bf & (RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP)) != 0;

            if (anyDown) {
                config.ensureStatsDate(getTodayDateString());
                ++config.todayClicks;
                statsDirty = true;
            }
            if (!isDragging) {
                if ((bf & RI_MOUSE_LEFT_BUTTON_DOWN) || (bf & RI_MOUSE_RIGHT_BUTTON_DOWN)) {
                    physics.onMouseButton(true, now);
                    updateTimerRate(true);
                } else if ((bf & RI_MOUSE_LEFT_BUTTON_UP) || (bf & RI_MOUSE_RIGHT_BUTTON_UP)) {
                    physics.onMouseButton(false, now);
                    updateTimerRate(true);
                }
            } else if (anyUp) {
                physics.mousePressed = false;
            }
            if (m.lLastX != 0 || m.lLastY != 0) {
                physics.markActive(now);
                updateTimerRate(true);
            }
        }
    }

    void tickWatchdog() {
        const double now = nowMilliseconds();
        config.ensureStatsDate(getTodayDateString());
        syncEffectiveClickThrough();

        // Periodically flush daily stats so counts survive unexpected logouts/reboots
        if (statsDirty && (now - lastStatsSaveMs) >= 15000.0) {
            saveConfigToDisk();
        }

        const bool fullscreenFg = isForegroundFullscreen(hwnd, settingsHwnd);
        if (config.autoHideFullscreen) {
            if (fullscreenFg && visible && !hiddenByFullscreen) {
                hiddenByFullscreen = true;
                ShowWindow(hwnd, SW_HIDE);
                updateTimerRate(false);
            } else if (!fullscreenFg && hiddenByFullscreen) {
                hiddenByFullscreen = false;
                if (visible) {
                    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                    SetWindowPos(
                        hwnd,
                        config.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                        0, 0, 0, 0,
                        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE
                    );
                    lastTickMs = now;
                    presentFrame(now);
                    updateTimerRate(true);
                }
            }
        } else {
            if (hiddenByFullscreen) {
                hiddenByFullscreen = false;
                if (visible) {
                    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                    lastTickMs = now;
                    presentFrame(now);
                    updateTimerRate(true);
                }
            }
            if (config.alwaysOnTop && isEffectivelyVisible() && (fullscreenFg || hasVisibleWindowAbove(hwnd))) {
                SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
    }

    void tickFrame() {
        if (!isEffectivelyVisible()) return;
        syncEffectiveClickThrough();
        const double now = nowMilliseconds();
        const double dtSec = (lastTickMs > 0.0) ? ((now - lastTickMs) / 1000.0) : (1.0 / 60.0);
        lastTickMs = now;

        POINT pt{};
        if (GetCursorPos(&pt)) {
            int curW = std::max(64, bufW);
            int curH = std::max(64, bufH);
            const double centerX = static_cast<double>(winX) + static_cast<double>(curW) * 0.5;
            const double centerY = static_cast<double>(winY) + static_cast<double>(curH) * 0.44;
            const double spanX = std::max(static_cast<double>(curW) * 1.35, 340.0 * dpiScale);
            const double spanY = std::max(static_cast<double>(curH) * 1.35, 300.0 * dpiScale);

            double nx = chibi::clampVal((static_cast<double>(pt.x) - centerX) / spanX, -1.0, 1.0);
            const double ny = chibi::clampVal((static_cast<double>(pt.y) - centerY) / spanY, -1.0, 1.0);
            if (config.mirrorX) nx = -nx;
            const double screenXLogical = static_cast<double>(pt.x) / std::max(0.5, dpiScale);

            const bool insideWin =
                pt.x >= winX && pt.x <= (winX + curW) &&
                pt.y >= winY && pt.y <= (winY + curH);
            double localX = insideWin
                ? ((static_cast<double>(pt.x - winX) / static_cast<double>(curW)) * physics.rig.canvasWidth)
                : 0.0;
            if (insideWin && config.mirrorX) {
                localX = physics.rig.canvasWidth - localX;
            }
            const double localY = insideWin
                ? ((static_cast<double>(pt.y - winY) / static_cast<double>(curH)) * physics.rig.canvasHeight)
                : 0.0;

            physics.onCursorSample(
                screenXLogical, nx, ny,
                insideWin, localX, localY,
                !isDragging && !effectiveClickThrough,
                now
            );
        }

        physics.step(dtSec, now);
        presentFrame(now);
        updateTimerRate(false);
    }

    void setUserScaleKeepCenter(double nextScale) {
        nextScale = chibi::clampVal(nextScale, kMinUserScale, kMaxUserScale);
        if (std::abs(nextScale - userScale) <= 1e-4) return;

        int oldW = 0, oldH = 0;
        computeTargetWindowSize(oldW, oldH);
        const double centerX = static_cast<double>(winX) + static_cast<double>(oldW) * 0.5;
        const double centerY = static_cast<double>(winY) + static_cast<double>(oldH) * 0.5;

        userScale = nextScale;
        config.userScale = nextScale;
        int newW = 0, newH = 0;
        computeTargetWindowSize(newW, newH);
        winX = static_cast<int>(std::round(centerX - static_cast<double>(newW) * 0.5));
        winY = static_cast<int>(std::round(centerY - static_cast<double>(newH) * 0.5));
        clampPositionToVirtualScreen();

        const double now = nowMilliseconds();
        physics.markActive(now);
        presentFrame(now);
        updateTimerRate(true);
        syncSettingsWindowControls();
    }

    void syncSettingsWindowControls() {
        if (!settingsHwnd || !IsWindow(settingsHwnd)) return;
        syncingSettingsUi = true;

        SetDlgItemTextW(settingsHwnd, kIdcStatsLabel, formatTodayStatsText().c_str());

        const int scalePct = static_cast<int>(std::round(userScale * 100.0));
        SendDlgItemMessageW(settingsHwnd, kIdcScaleSlider, TBM_SETPOS, TRUE, scalePct);
        wchar_t pctBuf[32];
        std::swprintf(pctBuf, 32, L"%d%%", scalePct);
        SetDlgItemTextW(settingsHwnd, kIdcScaleVal, pctBuf);

        SendDlgItemMessageW(settingsHwnd, kIdcObsCombo, CB_SETCURSEL, static_cast<WPARAM>(config.obsBgMode), 0);
        CheckDlgButton(settingsHwnd, kIdcMirrorChk, config.mirrorX ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcCrownChk, physics.isAccessoryEnabled("crown") ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcWingsChk, physics.isAccessoryEnabled("wings") ? BST_CHECKED : BST_UNCHECKED);

        SendDlgItemMessageW(settingsHwnd, kIdcSoundCombo, CB_SETCURSEL, static_cast<WPARAM>(config.keySoundProfile), 0);
        SendDlgItemMessageW(settingsHwnd, kIdcVolSlider, TBM_SETPOS, TRUE, config.keySoundVolume);
        std::swprintf(pctBuf, 32, L"%d%%", config.keySoundVolume);
        SetDlgItemTextW(settingsHwnd, kIdcVolVal, pctBuf);

        CheckDlgButton(settingsHwnd, kIdcKeyBubbleChk, config.showKeyBubble ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcKeyCharChk, config.showKeyChar ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(settingsHwnd, kIdcKeyCharChk), config.showKeyBubble ? TRUE : FALSE);
        CheckDlgButton(settingsHwnd, kIdcMouseHlChk, config.showMouseHighlight ? BST_CHECKED : BST_UNCHECKED);

        CheckDlgButton(settingsHwnd, kIdcAutoStartChk, isAutoStartEnabled() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcTopmostChk, config.alwaysOnTop ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcAutoHideFsChk, config.autoHideFullscreen ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcClickThroughChk, config.clickThrough ? BST_CHECKED : BST_UNCHECKED);

        CheckDlgButton(settingsHwnd, kIdcShockedChk, config.enableShocked ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcDizzyChk, config.enableDizzy ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(settingsHwnd, kIdcPetChk, config.enablePet ? BST_CHECKED : BST_UNCHECKED);

        syncingSettingsUi = false;
    }

    void openSettingsWindow() {
        if (settingsHwnd && IsWindow(settingsHwnd)) {
            syncSettingsWindowControls();
            ShowWindow(settingsHwnd, SW_RESTORE);
            SetForegroundWindow(settingsHwnd);
            return;
        }

        static bool registered = false;
        if (!registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(WNDCLASSEXW);
            wc.lpfnWndProc = settingsWndProc;
            wc.hInstance = hInstance;
            wc.hIcon = trayIcon;
            wc.hIconSm = trayIcon;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
            wc.lpszClassName = L"KuroChibiSettingsWindowClass";
            RegisterClassExW(&wc);
            registered = true;
        }

        const UINT dpi = getWindowDpiSafe(hwnd);
        const double s = static_cast<double>(dpi) / 96.0;
        auto S = [s](int px) { return static_cast<int>(std::round(static_cast<double>(px) * s)); };

        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        RECT rc{0, 0, S(452), S(564)};
        AdjustWindowRectEx(&rc, style, FALSE, 0);
        const int winW = rc.right - rc.left;
        const int winH = rc.bottom - rc.top;

        RECT wa{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        const int sx = wa.left + ((wa.right - wa.left) - winW) / 2;
        const int sy = wa.top + ((wa.bottom - wa.top) - winH) / 2;

        settingsHwnd = CreateWindowExW(
            WS_EX_DLGMODALFRAME,
            L"KuroChibiSettingsWindowClass",
            L"KuroChibi · 桌宠设置",
            style,
            sx, sy, winW, winH,
            nullptr, nullptr, hInstance, this
        );
        if (settingsHwnd) {
            ShowWindow(settingsHwnd, SW_SHOW);
            UpdateWindow(settingsHwnd);
            SetForegroundWindow(settingsHwnd);
        }
    }

    void handleMenuCommand(UINT cmdId) {
        const double now = nowMilliseconds();
        if (cmdId == kIdmOpenSettings) {
            openSettingsWindow();
            return;
        }
        if (cmdId == kIdmToggleVisible) {
            visible = !visible;
            hiddenByFullscreen = false;
            if (visible) {
                ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                SetWindowPos(
                    hwnd,
                    config.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                    0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE
                );
                physics.markActive(now);
                lastTickMs = now;
                presentFrame(now);
                updateTimerRate(true);
            } else {
                ShowWindow(hwnd, SW_HIDE);
                updateTimerRate(false);
            }
            return;
        }
        if (cmdId == kIdmToggleAutoStart) {
            const bool next = !isAutoStartEnabled();
            if (!setAutoStartEnabled(next)) {
                MessageBoxW(
                    settingsHwnd ? settingsHwnd : hwnd,
                    L"写入开机自启动注册表项失败，请检查安全软件拦截或权限设置。",
                    L"KuroChibi",
                    MB_OK | MB_ICONWARNING
                );
            }
            syncSettingsWindowControls();
            return;
        }
        if (cmdId == kIdmToggleClickThrough) {
            config.clickThrough = !config.clickThrough;
            applyWindowZOrderAndClickThrough();
            saveConfigToDisk();
            syncSettingsWindowControls();
            return;
        }
        if (cmdId == kIdmResetPosSize) {
            userScale = 1.0;
            config.userScale = 1.0;
            dpiScale = static_cast<double>(getWindowDpiSafe(hwnd)) / 96.0;
            placeDefaultPosition();
            if (!visible) {
                visible = true;
                hiddenByFullscreen = false;
                ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            }
            physics.markActive(now);
            presentFrame(now);
            updateTimerRate(true);
            saveConfigToDisk();
            syncSettingsWindowControls();
            return;
        }
        if (cmdId == kIdmQuit) {
            saveConfigToDisk();
            if (settingsHwnd && IsWindow(settingsHwnd)) {
                DestroyWindow(settingsHwnd);
            }
            DestroyWindow(hwnd);
            return;
        }
        if (cmdId >= kIdmAccBase && cmdId < kIdmAccBase + static_cast<UINT>(physics.rig.accessories.size())) {
            const size_t idx = static_cast<size_t>(cmdId - kIdmAccBase);
            physics.toggleAccessory(physics.rig.accessories[idx].id, now);
            presentFrame(now);
            updateTimerRate(true);
            saveConfigToDisk();
            syncSettingsWindowControls();
        }
    }
};

LRESULT CALLBACK settingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_CREATE: {
            app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (!app) return -1;

            const UINT dpi = getWindowDpiSafe(hwnd);
            const double s = static_cast<double>(dpi) / 96.0;
            auto S = [s](int px) { return static_cast<int>(std::round(static_cast<double>(px) * s)); };

            if (app->settingsFont) DeleteObject(app->settingsFont);
            if (app->settingsBoldFont) DeleteObject(app->settingsBoldFont);
            app->settingsFont = CreateFontW(
                -S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
            );
            app->settingsBoldFont = CreateFontW(
                -S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI"
            );

            auto makeCtrl = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, bool bold = false) -> HWND {
                HWND c = CreateWindowExW(
                    0, cls, text, WS_CHILD | WS_VISIBLE | style,
                    S(x), S(y), S(w), S(h),
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), app->hInstance, nullptr
                );
                if (c) {
                    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(bold ? app->settingsBoldFont : app->settingsFont), TRUE);
                }
                return c;
            };

            // Top stats strip
            makeCtrl(L"STATIC", app->formatTodayStatsText().c_str(), SS_LEFT | SS_CENTERIMAGE, 16, 12, 286, 24, kIdcStatsLabel, true);
            makeCtrl(L"BUTTON", L"重置位置与大小", BS_PUSHBUTTON | WS_TABSTOP, 310, 10, 126, 28, kIdcResetBtn);

            // Group 1: 外观与配饰
            makeCtrl(L"BUTTON", L"外观与配饰", BS_GROUPBOX, 14, 46, 424, 134, 0, true);
            makeCtrl(L"STATIC", L"桌宠缩放比例", SS_LEFT | SS_CENTERIMAGE, 28, 72, 92, 22, 0);
            HWND scaleSlider = makeCtrl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 124, 70, 246, 26, kIdcScaleSlider);
            SendMessageW(scaleSlider, TBM_SETRANGE, TRUE, MAKELONG(45, 250));
            SendMessageW(scaleSlider, TBM_SETPAGESIZE, 0, 10);
            makeCtrl(L"STATIC", L"100%", SS_RIGHT | SS_CENTERIMAGE, 374, 72, 48, 22, kIdcScaleVal);

            makeCtrl(L"STATIC", L"OBS 抠像底色", SS_LEFT | SS_CENTERIMAGE, 28, 106, 92, 22, 0);
            HWND obsCombo = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 126, 104, 294, 140, kIdcObsCombo);
            SendMessageW(obsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"透明悬浮（默认）"));
            SendMessageW(obsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"绿幕抠像 (#00FF00)"));
            SendMessageW(obsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"蓝幕抠像 (#0000FF)"));
            SendMessageW(obsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"品红抠像 (#FF00FF)"));

            makeCtrl(L"BUTTON", L"水平镜像翻转", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 142, 122, 22, kIdcMirrorChk);
            makeCtrl(L"BUTTON", L"樱花花环", BS_AUTOCHECKBOX | WS_TABSTOP, 166, 142, 108, 22, kIdcCrownChk);
            makeCtrl(L"BUTTON", L"天使羽翼", BS_AUTOCHECKBOX | WS_TABSTOP, 290, 142, 108, 22, kIdcWingsChk);

            // Group 2: 机械键盘音效与按键显示
            makeCtrl(L"BUTTON", L"机械键盘音效与按键显示", BS_GROUPBOX, 14, 190, 424, 134, 0, true);
            makeCtrl(L"STATIC", L"机械键盘音效", SS_LEFT | SS_CENTERIMAGE, 28, 216, 92, 22, 0);
            HWND soundCombo = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 126, 214, 294, 150, kIdcSoundCombo);
            SendMessageW(soundCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"关闭"));
            SendMessageW(soundCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"茶轴（温润段落感）"));
            SendMessageW(soundCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"青轴（清脆机械声）"));
            SendMessageW(soundCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"红轴（轻柔线性闷音）"));
            SendMessageW(soundCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"气泡音（空灵麻将音）"));

            makeCtrl(L"STATIC", L"音效音量", SS_LEFT | SS_CENTERIMAGE, 28, 250, 92, 22, 0);
            HWND volSlider = makeCtrl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 124, 248, 246, 26, kIdcVolSlider);
            SendMessageW(volSlider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(volSlider, TBM_SETPAGESIZE, 0, 10);
            makeCtrl(L"STATIC", L"60%", SS_RIGHT | SS_CENTERIMAGE, 374, 250, 48, 22, kIdcVolVal);

            makeCtrl(L"BUTTON", L"按键高亮/气泡", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 286, 126, 22, kIdcKeyBubbleChk);
            makeCtrl(L"BUTTON", L"显示具体字符", BS_AUTOCHECKBOX | WS_TABSTOP, 166, 286, 118, 22, kIdcKeyCharChk);
            makeCtrl(L"BUTTON", L"鼠标点击高亮", BS_AUTOCHECKBOX | WS_TABSTOP, 290, 286, 128, 22, kIdcMouseHlChk);

            // Group 3: 窗口与系统
            makeCtrl(L"BUTTON", L"窗口与系统", BS_GROUPBOX, 14, 334, 424, 110, 0, true);
            makeCtrl(L"BUTTON", L"开机自动启动", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 360, 178, 22, kIdcAutoStartChk);
            makeCtrl(L"BUTTON", L"全屏上方置顶", BS_AUTOCHECKBOX | WS_TABSTOP, 228, 360, 178, 22, kIdcTopmostChk);
            makeCtrl(L"BUTTON", L"全屏应用时自动隐藏", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 388, 240, 22, kIdcAutoHideFsChk);
            makeCtrl(L"BUTTON", L"鼠标穿透（按住 Alt + 左键仍可直接拖动）", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 414, 392, 22, kIdcClickThroughChk);

            // Group 4: 表情互动开关
            makeCtrl(L"BUTTON", L"表情互动开关", BS_GROUPBOX, 14, 454, 424, 68, 0, true);
            makeCtrl(L"BUTTON", L"震惊表情", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 478, 110, 22, kIdcShockedChk);
            makeCtrl(L"BUTTON", L"晃鼠晕头", BS_AUTOCHECKBOX | WS_TABSTOP, 166, 478, 110, 22, kIdcDizzyChk);
            makeCtrl(L"BUTTON", L"摸头笑眼", BS_AUTOCHECKBOX | WS_TABSTOP, 290, 478, 110, 22, kIdcPetChk);

            // Footer hint + close button
            makeCtrl(L"STATIC", L"配置保存在程序同目录 chibi-config.ini，重启自动恢复", SS_LEFT | SS_CENTERIMAGE, 16, 530, 326, 22, 0);
            makeCtrl(L"BUTTON", L"关闭", BS_PUSHBUTTON | WS_TABSTOP, 354, 526, 84, 28, kIdcCloseBtn);

            app->settingsHwnd = hwnd;
            app->syncSettingsWindowControls();
            SetTimer(hwnd, kTimerSettingsStats, 1000, nullptr);
            return 0;
        }
        case WM_TIMER:
            if (app && wParam == kTimerSettingsStats) {
                app->config.ensureStatsDate(getTodayDateString());
                SetDlgItemTextW(hwnd, kIdcStatsLabel, app->formatTodayStatsText().c_str());
                return 0;
            }
            break;

        case WM_HSCROLL:
            if (app && !app->syncingSettingsUi) {
                HWND slider = reinterpret_cast<HWND>(lParam);
                const int id = GetDlgCtrlID(slider);
                const int code = LOWORD(wParam);
                if (id == kIdcScaleSlider) {
                    const int pos = static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0));
                    app->setUserScaleKeepCenter(static_cast<double>(pos) / 100.0);
                    if (code == TB_ENDTRACK || code == TB_THUMBPOSITION) {
                        app->saveConfigToDisk();
                    }
                    return 0;
                }
                if (id == kIdcVolSlider) {
                    const int pos = static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0));
                    app->config.keySoundVolume = std::max(0, std::min(100, pos));
                    wchar_t pctBuf[32];
                    std::swprintf(pctBuf, 32, L"%d%%", app->config.keySoundVolume);
                    SetDlgItemTextW(hwnd, kIdcVolVal, pctBuf);
                    app->keySound.configure(app->config.keySoundProfile, app->config.keySoundVolume);
                    if (code == TB_ENDTRACK || code == TB_THUMBPOSITION) {
                        if (app->config.keySoundProfile != 0) app->keySound.preview();
                        app->saveConfigToDisk();
                    }
                    return 0;
                }
            }
            break;

        case WM_COMMAND:
            if (app && !app->syncingSettingsUi) {
                const int id = LOWORD(wParam);
                const int notify = HIWORD(wParam);
                const double now = nowMilliseconds();

                if (id == kIdcCloseBtn) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                if (id == kIdcResetBtn) {
                    app->handleMenuCommand(kIdmResetPosSize);
                    return 0;
                }
                if (id == kIdcObsCombo && notify == CBN_SELCHANGE) {
                    const int sel = static_cast<int>(SendDlgItemMessageW(hwnd, kIdcObsCombo, CB_GETCURSEL, 0, 0));
                    if (sel >= 0 && sel <= 3) {
                        app->config.obsBgMode = sel;
                        app->presentFrame(now);
                        app->saveConfigToDisk();
                    }
                    return 0;
                }
                if (id == kIdcSoundCombo && notify == CBN_SELCHANGE) {
                    const int sel = static_cast<int>(SendDlgItemMessageW(hwnd, kIdcSoundCombo, CB_GETCURSEL, 0, 0));
                    if (sel >= 0 && sel <= 4) {
                        app->config.keySoundProfile = sel;
                        app->keySound.configure(app->config.keySoundProfile, app->config.keySoundVolume);
                        if (sel != 0) app->keySound.preview();
                        app->saveConfigToDisk();
                    }
                    return 0;
                }
                if (notify == BN_CLICKED) {
                    const bool checked = (IsDlgButtonChecked(hwnd, id) == BST_CHECKED);
                    switch (id) {
                        case kIdcMirrorChk:
                            app->config.mirrorX = checked;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcCrownChk:
                            app->physics.accessoryEnabled["crown"] = checked;
                            app->physics.markActive(now);
                            app->presentFrame(now);
                            app->updateTimerRate(true);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcWingsChk:
                            app->physics.accessoryEnabled["wings"] = checked;
                            app->physics.markActive(now);
                            app->presentFrame(now);
                            app->updateTimerRate(true);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcKeyBubbleChk:
                            app->config.showKeyBubble = checked;
                            EnableWindow(GetDlgItem(hwnd, kIdcKeyCharChk), checked ? TRUE : FALSE);
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcKeyCharChk:
                            app->config.showKeyChar = checked;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcMouseHlChk:
                            app->config.showMouseHighlight = checked;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcAutoStartChk:
                            if (!setAutoStartEnabled(checked)) {
                                MessageBoxW(
                                    hwnd,
                                    L"写入开机自启动注册表项失败，请检查安全软件拦截或权限设置。",
                                    L"KuroChibi",
                                    MB_OK | MB_ICONWARNING
                                );
                            }
                            app->syncSettingsWindowControls();
                            return 0;
                        case kIdcTopmostChk:
                            app->config.alwaysOnTop = checked;
                            app->applyWindowZOrderAndClickThrough();
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcAutoHideFsChk:
                            app->config.autoHideFullscreen = checked;
                            app->tickWatchdog();
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcClickThroughChk:
                            app->config.clickThrough = checked;
                            app->applyWindowZOrderAndClickThrough();
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcShockedChk:
                            app->config.enableShocked = checked;
                            app->physics.enableShocked = checked;
                            if (!checked) app->physics.shockedUntil = 0.0;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcDizzyChk:
                            app->config.enableDizzy = checked;
                            app->physics.enableDizzy = checked;
                            if (!checked) app->physics.dizzyUntil = 0.0;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        case kIdcPetChk:
                            app->config.enablePet = checked;
                            app->physics.enablePet = checked;
                            if (!checked) app->physics.happyUntil = 0.0;
                            app->presentFrame(now);
                            app->saveConfigToDisk();
                            return 0;
                        default:
                            break;
                    }
                }
            }
            break;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerSettingsStats);
            if (app) {
                app->settingsHwnd = nullptr;
                if (app->settingsFont) {
                    DeleteObject(app->settingsFont);
                    app->settingsFont = nullptr;
                }
                if (app->settingsBoldFont) {
                    DeleteObject(app->settingsBoldFont);
                    app->settingsBoldFont = nullptr;
                }
            }
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (g_wmTaskbarCreated != 0 && msg == g_wmTaskbarCreated && app) {
        app->addOrRestoreTrayIcon();
        return 0;
    }

    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_ERASEBKGND:
            return 1;

        case WM_TIMER:
            if (app) {
                if (wParam == kTimerFrame) {
                    app->tickFrame();
                    return 0;
                }
                if (wParam == kTimerWatchdog) {
                    app->tickWatchdog();
                    return 0;
                }
            }
            break;

        case WM_INPUT:
            if (app) {
                app->handleRawInput(reinterpret_cast<HRAWINPUT>(lParam));
                return 0;
            }
            break;

        case WM_LBUTTONDOWN:
            if (app) {
                GetCursorPos(&app->dragStartCursor);
                app->lastDragCursor = app->dragStartCursor;
                app->lastDragMoveMs = nowMilliseconds();
                app->dragStartWin.x = app->winX;
                app->dragStartWin.y = app->winY;
                app->isDragging = true;
                app->dragMoved = false;
                SetCapture(hwnd);
                return 0;
            }
            break;

        case WM_MOUSEMOVE:
            if (app && app->isDragging) {
                POINT cur{};
                GetCursorPos(&cur);
                const double now = nowMilliseconds();
                const int dxTotal = cur.x - app->dragStartCursor.x;
                const int dyTotal = cur.y - app->dragStartCursor.y;
                if (std::abs(dxTotal) >= 4 || std::abs(dyTotal) >= 4) {
                    app->dragMoved = true;
                }

                // Scenario 2: Lift & Drag Surprise when dragging pet rapidly
                const double invDpi = 1.0 / std::max(0.5, app->dpiScale);
                const double stepDx = static_cast<double>(cur.x - app->lastDragCursor.x) * invDpi;
                const double stepDy = static_cast<double>(cur.y - app->lastDragCursor.y) * invDpi;
                const double dtMs = now - app->lastDragMoveMs;
                if (app->dragMoved && (std::abs(stepDx) > 0.5 || std::abs(stepDy) > 0.5)) {
                    app->physics.onDragMotion(stepDx, stepDy, dtMs, now);
                    app->updateTimerRate(true);
                }
                app->lastDragCursor = cur;
                app->lastDragMoveMs = now;

                app->winX = app->dragStartWin.x + dxTotal;
                app->winY = app->dragStartWin.y + dyTotal;
                SetWindowPos(
                    hwnd,
                    app->config.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                    app->winX, app->winY, 0, 0,
                    SWP_NOSIZE | SWP_NOACTIVATE
                );
                return 0;
            }
            break;

        case WM_LBUTTONUP:
            if (app && app->isDragging) {
                const bool wasMoved = app->dragMoved;
                app->isDragging = false;
                app->dragMoved = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                const double now = nowMilliseconds();
                app->physics.onDragEnd(now);
                app->syncEffectiveClickThrough();

                if (wasMoved) {
                    app->saveConfigToDisk();
                } else {
                    const int cx = GET_X_LPARAM(lParam);
                    const int cy = GET_Y_LPARAM(lParam);
                    if (app->bufW > 0 && app->bufH > 0) {
                        double lx = (static_cast<double>(cx) / static_cast<double>(app->bufW)) * app->physics.rig.canvasWidth;
                        if (app->config.mirrorX) {
                            lx = app->physics.rig.canvasWidth - lx;
                        }
                        const double ly = (static_cast<double>(cy) / static_cast<double>(app->bufH)) * app->physics.rig.canvasHeight;
                        if (chibi::isInPetZone(app->physics.rig.petZone, lx, ly)) {
                            app->physics.triggerPet(1600.0, now);
                            app->updateTimerRate(true);
                        }
                    }
                }
                return 0;
            }
            break;

        case WM_CAPTURECHANGED:
            if (app) {
                const bool wasMoved = app->dragMoved;
                app->isDragging = false;
                app->dragMoved = false;
                app->physics.onDragEnd(nowMilliseconds());
                app->syncEffectiveClickThrough();
                if (wasMoved) {
                    app->saveConfigToDisk();
                }
            }
            return 0;

        case WM_LBUTTONDBLCLK:
            if (app) {
                app->physics.triggerPet(1800.0, nowMilliseconds());
                app->updateTimerRate(true);
                return 0;
            }
            break;

        case WM_MOUSEWHEEL:
            if (app) {
                const short delta = GET_WHEEL_DELTA_WPARAM(wParam);
                const double steps = static_cast<double>(delta) / 120.0;
                const double nextScale = chibi::clampVal(app->userScale * std::pow(1.08, steps), kMinUserScale, kMaxUserScale);
                app->setUserScaleKeepCenter(nextScale);
                app->saveConfigToDisk();
                return 0;
            }
            break;

        case WM_RBUTTONUP:
            if (app) {
                POINT pt{};
                GetCursorPos(&pt);
                app->showContextMenu(pt);
                return 0;
            }
            break;

        case WM_DPICHANGED:
            if (app) {
                const UINT newDpi = HIWORD(wParam);
                if (newDpi >= 48 && newDpi <= 480) {
                    app->dpiScale = static_cast<double>(newDpi) / 96.0;
                    app->presentFrame(nowMilliseconds());
                }
                return 0;
            }
            break;

        case kWmTrayIcon:
            if (app) {
                const UINT ev = static_cast<UINT>(LOWORD(lParam));
                if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                    POINT pt{};
                    GetCursorPos(&pt);
                    app->showContextMenu(pt);
                } else if (ev == WM_LBUTTONDBLCLK) {
                    app->openSettingsWindow();
                } else if (ev == WM_LBUTTONUP) {
                    app->handleMenuCommand(kIdmToggleVisible);
                }
                return 0;
            }
            break;

        case WM_COMMAND:
            if (app) {
                app->handleMenuCommand(LOWORD(wParam));
                return 0;
            }
            break;

        case WM_ENDSESSION:
            if (app && wParam) {
                app->saveConfigToDisk();
            }
            return 0;

        case WM_DESTROY:
            if (app) {
                app->saveConfigToDisk();
                KillTimer(hwnd, kTimerWatchdog);
                if (app->currentTimerMs != 0) {
                    KillTimer(hwnd, kTimerFrame);
                    app->currentTimerMs = 0;
                }
                app->keySound.shutdown();
                app->removeTrayIcon();
                app->destroyBuffer();
                if (app->trayIcon && app->ownsTrayIcon) {
                    DestroyIcon(app->trayIcon);
                }
                app->trayIcon = nullptr;
                app->ownsTrayIcon = false;
            }
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

std::wstring parseRequestedSlug() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring slug;
    if (argv) {
        for (int i = 1; i + 1 < argc; ++i) {
            if (wcscmp(argv[i], L"--char") == 0) {
                slug = argv[i + 1];
                break;
            }
        }
        LocalFree(argv);
    }
    return slug;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, LPWSTR /*lpCmdLine*/, int /*nCmdShow*/) {
    enableBestDpiAwareness();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gdiplusInput{};
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"无法初始化 GDI+ 图形引擎。", L"ChibiPet", MB_OK | MB_ICONERROR);
        return 1;
    }

    std::wstring charDir;
    std::wstring rigPath;
    if (!discoverCharacterPack(parseRequestedSlug(), charDir, rigPath)) {
        MessageBoxW(
            nullptr,
            L"未找到角色资源文件（characters/*/rig.json）。\n\n请先将压缩包内的全部文件解压到同一个文件夹后，再双击 ChibiPet.exe 运行。",
            L"ChibiPet",
            MB_OK | MB_ICONWARNING
        );
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    std::string rigJson;
    if (!readFileUtf8(rigPath, rigJson)) {
        MessageBoxW(nullptr, L"读取 rig.json 失败，请检查文件完整性。", L"ChibiPet", MB_OK | MB_ICONERROR);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    chibi::RigSpec rig;
    std::string parseErr;
    if (!chibi::parseChibiRigJson(rigJson, rig, parseErr)) {
        std::wstring msg = L"解析 rig.json 失败：" + chibi::utf8ToWide(parseErr);
        MessageBoxW(nullptr, msg.c_str(), L"ChibiPet", MB_OK | MB_ICONERROR);
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    AppState app;
    app.hInstance = hInstance;
    const double startMs = nowMilliseconds();
    app.physics.init(rig, startMs, static_cast<uint32_t>(GetTickCount64() & 0xFFFFFFFFu));
    app.loadConfigFromDisk();
    app.applyConfigToRuntime();
    app.physics.step(1.0 / 60.0, startMs);

    if (!app.renderer.loadAssets(charDir, rig)) {
        MessageBoxW(
            nullptr,
            L"无法加载角色图层 PNG，请确认 characters/ 目录完整解压。",
            L"ChibiPet",
            MB_OK | MB_ICONERROR
        );
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"KuroChibiPetWindowClass";
    if (!RegisterClassExW(&wc)) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    app.dpiScale = static_cast<double>(getWindowDpiSafe(nullptr)) / 96.0;
    if (app.config.hasSavedPos) {
        app.winX = app.config.posX;
        app.winY = app.config.posY;
        app.clampPositionToVirtualScreen();
    } else {
        app.placeDefaultPosition();
    }

    int initW = 360;
    int initH = 320;
    app.computeTargetWindowSize(initW, initH);

    DWORD initExStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    if (app.config.alwaysOnTop) initExStyle |= WS_EX_TOPMOST;
    if (app.config.clickThrough) initExStyle |= WS_EX_TRANSPARENT;

    app.hwnd = CreateWindowExW(
        initExStyle,
        wc.lpszClassName,
        L"ChibiPet",
        WS_POPUP,
        app.winX,
        app.winY,
        initW,
        initH,
        nullptr,
        nullptr,
        hInstance,
        &app
    );
    if (!app.hwnd) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
        return 1;
    }

    // Refine DPI scale using actual monitor DPI
    app.dpiScale = static_cast<double>(getWindowDpiSafe(app.hwnd)) / 96.0;
    if (!app.config.hasSavedPos) {
        app.placeDefaultPosition();
    } else {
        app.clampPositionToVirtualScreen();
    }
    app.applyWindowZOrderAndClickThrough();

    app.trayIcon = createChibiTrayIcon(app.ownsTrayIcon);
    app.addOrRestoreTrayIcon();
    app.registerRawInput();

    SetTimer(app.hwnd, kTimerWatchdog, kWatchdogMs, nullptr);
    app.lastTickMs = nowMilliseconds();
    app.lastStatsSaveMs = app.lastTickMs;
    app.presentFrame(app.lastTickMs);
    ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    app.updateTimerRate(true);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (app.settingsHwnd && IsDialogMessageW(app.settingsHwnd, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return static_cast<int>(msg.wParam);
}
