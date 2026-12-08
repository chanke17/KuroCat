#pragma once

// Shared keyword matching for one-time credential input fields (SMS / e-mail verification
// codes typed as login secrets). Password fields are detected natively by each platform
// (Windows UIA IsPassword, macOS kAXSecureTextFieldSubrole, Linux AT-SPI password state);
// no accessibility API exposes "one-time code", so callers match the focused field's
// accessible label text (name / placeholder / aria-label / description) against the lists
// below. Graphical human-verification challenges (CAPTCHA) are deliberately excluded —
// they are not typed secrets.
//
// Contract: only invoke this for focused *text input* elements (UIA Edit/Document control
// type, AXTextField/AXTextArea role, AT-SPI text role) so buttons such as "获取验证码" /
// "Get code" never match. All strings are UTF-8; matching is case-insensitive for ASCII
// and Cyrillic. ASCII keywords must sit on word boundaries ("otp" does not match
// "hotpot"). macOS keeps an identical Swift twin in Sources/SensitiveFields.swift — keep
// the lists in sync across the copies.
//
// This file is shared by Windows and Linux; tests live in tests/sensitive-fields/.

#include <cstring>

namespace sensitive {

// Human-verification challenges that merely look like code inputs — never treated as
// sensitive. Checked first and wins over kCodeLabels.
inline constexpr const char* const kExcludedLabels[] = {
    "图形验证码", "图片验证码", "人机验证",
    "captcha", "recaptcha", "hcaptcha", "turnstile",
};

// One-time credential codes the user types (SMS / e-mail login codes and equivalents).
inline constexpr const char* const kCodeLabels[] = {
    "验证码", "校验码", "动态码", "动态密码", "安全码",
    "verification code", "one-time code", "one-time passcode", "security code", "otp",
    "код подтверждения", "одноразовый код",
};

inline bool isAsciiAlnum(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Lowercases UTF-8 in place: ASCII A-Z and Cyrillic U+0400..U+042F. The buffer is always
// NUL-terminated; input past the capacity is dropped (labels are short, prefix matching
// still applies).
inline void lowercaseUtf8(char* s, size_t capacity) {
    if (!s || capacity == 0) return;
    size_t n = 0;
    while (s[n] != '\0' && n + 1 < capacity) {
        unsigned char c = (unsigned char)s[n];
        if (c >= 'A' && c <= 'Z') {
            s[n] = (char)(c + 32);
        } else if (c == 0xD0 && n + 2 < capacity) {
            unsigned char c2 = (unsigned char)s[n + 1];
            if (c2 >= 0x90 && c2 <= 0x9F) {
                s[n + 1] = (char)(c2 + 0x20);              // А..П -> а..п
            } else if (c2 >= 0xA0 && c2 <= 0xAF) {
                s[n] = (char)0xD1;                          // Р..Я -> р..я (D0 A0.. -> D1 80..)
                s[n + 1] = (char)(c2 - 0x20);
            } else if (c2 >= 0x80 && c2 <= 0x8F) {
                s[n] = (char)0xD1;                          // Ѐ..Џ -> ѐ..џ
                s[n + 1] = (char)(c2 + 0x10);
            }
        }
        ++n;
    }
    s[n < capacity ? n : capacity - 1] = '\0';
}

// Substring search over already-lowercased text. Both sides treat '-' and '_' as spaces
// (labels say "one-time code", automation ids say "one-time-code"/"one_time_code").
// ASCII-only keywords additionally require non-alphanumeric neighbours (or string edges)
// so "otp" does not match "hotpot".
inline bool containsLabel(const char* text, const char* keyword) {
    if (!text || !keyword || !*text || !*keyword) return false;
    bool asciiOnly = true;
    char norm[64];
    size_t klen = 0;
    for (const char* k = keyword; *k; ++k) {
        if ((unsigned char)*k >= 0x80) asciiOnly = false;
        if (klen + 1 >= sizeof(norm)) return false;
        norm[klen++] = (*k == '-' || *k == '_') ? ' ' : *k;
    }
    norm[klen] = '\0';
    const char* p = text;
    while ((p = std::strstr(p, norm)) != nullptr) {
        if (!asciiOnly) return true;
        const bool leftOk = (p == text) || !isAsciiAlnum(p[-1]);
        const char* after = p + klen;
        const bool rightOk = (*after == '\0') || !isAsciiAlnum(*after);
        if (leftOk && rightOk) return true;
        ++p;
    }
    return false;
}

inline void copyLowercased(char* dst, size_t cap, const char* src) {
    size_t i = 0;
    while (src && src[i] != '\0' && i + 1 < cap) {
        dst[i] = src[i];
        // Automation ids spell phrases with '-' or '_' where labels use spaces.
        if (dst[i] == '-' || dst[i] == '_') dst[i] = ' ';
        ++i;
    }
    dst[i] = '\0';
    lowercaseUtf8(dst, cap);
}

// True when any of the given label texts (name / automation id / class name / help text /
// placeholder — any may be null or empty) marks the focused text field as a one-time
// credential code input. Excluded labels win over code labels.
inline bool isVerificationCodeLabel(const char* a = nullptr, const char* b = nullptr,
                                    const char* c = nullptr, const char* d = nullptr) {
    const char* fields[4] = {a, b, c, d};
    char buf[4][512];
    bool any = false;
    for (int i = 0; i < 4; ++i) {
        if (!fields[i] || !fields[i][0]) {
            buf[i][0] = '\0';
            continue;
        }
        copyLowercased(buf[i], sizeof(buf[i]), fields[i]);
        for (const char* excluded : kExcludedLabels) {
            if (containsLabel(buf[i], excluded)) return false;
        }
        any = true;
    }
    if (!any) return false;
    for (int i = 0; i < 4; ++i) {
        for (const char* label : kCodeLabels) {
            if (containsLabel(buf[i], label)) return true;
        }
    }
    return false;
}

} // namespace sensitive
