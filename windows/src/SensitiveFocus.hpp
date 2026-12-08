#pragma once

#include <windows.h>
#include <uiautomationclient.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "../../shared/SensitiveFields.hpp"

// UI Automation providers can block. Ask on a COM worker and publish only the combined
// "password or one-time-code field holds focus in the foreground window" flag.
class SensitiveFocus {
public:
    void start() {
        worker_ = std::thread([this] { poll(); });
    }

    ~SensitiveFocus() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        wake_.notify_one();
        if (worker_.joinable()) worker_.join();
    }

    bool isSensitive() const {
        GUITHREADINFO info{};
        info.cbSize = sizeof(info);
        if (GetGUIThreadInfo(0, &info) && info.hwndFocus) {
            wchar_t className[32]{};
            if (GetClassNameW(info.hwndFocus, className, 32) && lstrcmpiW(className, L"Edit") == 0) {
                return (GetWindowLongPtrW(info.hwndFocus, GWL_STYLE) & ES_PASSWORD) != 0;
            }
        }
        const HWND sensitiveWindow = sensitiveWindow_.load();
        return sensitiveWindow && sensitiveWindow == GetForegroundWindow();
    }

private:
    std::atomic<HWND> sensitiveWindow_{nullptr};
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::thread worker_;

    static void toUtf8(BSTR src, char* dst, size_t cap) {
        dst[0] = '\0';
        if (!src) return;
        int len = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)cap - 1, nullptr, nullptr);
        if (len <= 0) dst[0] = '\0';
    }

    // One-time-code fields (SMS / e-mail login codes) carry no native API flag, so match
    // the focused text input's accessible label against shared/sensitive-fields keywords.
    static bool focusedElementIsCodeField(IUIAutomation* automation, IUIAutomationElement* focused) {
        CONTROLTYPEID type = 0;
        if (FAILED(focused->get_CurrentControlType(&type))) return false;
        // Web <input> reports Edit, <textarea> Document; buttons such as "获取验证码" must
        // never match, so anything else is rejected before looking at the label text.
        if (type != UIA_EditControlTypeId && type != UIA_DocumentControlTypeId) return false;
        char name[512], automationId[512], className[512], helpText[512];
        BSTR value = nullptr;
        if (SUCCEEDED(focused->get_CurrentName(&value))) { toUtf8(value, name, sizeof(name)); SysFreeString(value); value = nullptr; }
        if (SUCCEEDED(focused->get_CurrentAutomationId(&value))) { toUtf8(value, automationId, sizeof(automationId)); SysFreeString(value); value = nullptr; }
        if (SUCCEEDED(focused->get_CurrentClassName(&value))) { toUtf8(value, className, sizeof(className)); SysFreeString(value); value = nullptr; }
        if (SUCCEEDED(focused->get_CurrentHelpText(&value))) { toUtf8(value, helpText, sizeof(helpText)); SysFreeString(value); }
        return sensitive::isVerificationCodeLabel(name, automationId, className, helpText);
    }

    void poll() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
        // CLSIDs from UIAutomationClient.idl. CoCreateInstance needs only the existing ole32 link.
        constexpr CLSID modern = {0xe22ad333, 0xb25f, 0x460c, {0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9}};
        constexpr CLSID legacy = {0xff48dba4, 0x60ef, 0x4201, {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}};
        IUIAutomation* automation = nullptr;
        if (FAILED(CoCreateInstance(modern, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)))) {
            CoCreateInstance(legacy, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
        }
        if (automation) {
            IUIAutomation2* timed = nullptr;
            if (SUCCEEDED(automation->QueryInterface(IID_PPV_ARGS(&timed)))) {
                timed->put_ConnectionTimeout(200);
                timed->put_TransactionTimeout(200);
                timed->Release();
            }
            while (true) {
                const HWND foreground = GetForegroundWindow();
                IUIAutomationElement* focused = nullptr;
                BOOL isPassword = FALSE;
                bool sensitive = false;
                if (foreground && SUCCEEDED(automation->GetFocusedElement(&focused)) && focused) {
                    if (SUCCEEDED(focused->get_CurrentIsPassword(&isPassword)) && isPassword) {
                        sensitive = true;
                    } else {
                        sensitive = focusedElementIsCodeField(automation, focused);
                    }
                    focused->Release();
                }
                sensitiveWindow_.store(sensitive && foreground == GetForegroundWindow() ? foreground : nullptr);
                std::unique_lock<std::mutex> lock(mutex_);
                if (wake_.wait_for(lock, std::chrono::milliseconds(140), [this] { return stop_; })) break;
            }
            automation->Release();
        }
        CoUninitialize();
    }
};
