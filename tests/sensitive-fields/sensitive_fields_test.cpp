// Tests for shared/SensitiveFields.hpp (one-time credential code label matching)
//   c++ -std=c++17 -O2 -I shared tests/sensitive-fields/sensitive_fields_test.cpp -o /tmp/sensitive_fields_test && /tmp/sensitive_fields_test
#include "SensitiveFields.hpp"

#include <cstdio>

using namespace sensitive;

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++g_failures; } } while (0)

// Name-only convenience: the primary signal is the accessible name.
static bool name(const char* n) { return isVerificationCodeLabel(n, nullptr, nullptr, nullptr); }

int main() {
    // Chinese one-time code labels.
    CHECK(name("验证码"));
    CHECK(name("短信验证码"));
    CHECK(name("请输入验证码"));
    CHECK(name("邮箱验证码"));
    CHECK(name("校验码"));
    CHECK(name("动态密码"));
    CHECK(name("安全码"));
    // Graphical CAPTCHA labels are excluded even though they contain "验证码".
    CHECK(!name("图形验证码"));
    CHECK(!name("图片验证码"));
    CHECK(!name("请输入图形验证码"));
    CHECK(!name("人机验证"));
    CHECK(!name("captcha"));
    CHECK(!name("reCAPTCHA"));
    CHECK(!name("hCaptcha"));
    CHECK(!name("Cloudflare Turnstile"));
    // English labels.
    CHECK(name("verification code"));
    CHECK(name("Verification Code"));
    CHECK(name("Enter the verification code sent to your phone"));
    CHECK(name("one-time code"));
    CHECK(name("One-Time Passcode"));
    CHECK(name("security code"));
    CHECK(name("verification-code"));
    // "otp" must sit on word boundaries.
    CHECK(name("OTP"));
    CHECK(name("otp input"));
    CHECK(name("OTP-input"));
    CHECK(!name("hotpot"));
    CHECK(!name("hotpotcode"));
    CHECK(!name("otpinput"));
    // Bare "code" must never match.
    CHECK(!name("code"));
    CHECK(!name("promo code"));
    CHECK(!name("zip code"));
    CHECK(!name("discount code"));
    // Russian labels, case-insensitive.
    CHECK(name("код подтверждения"));
    CHECK(name("Код подтверждения"));
    CHECK(name("Одноразовый код"));
    CHECK(name("ОДНОРАЗОВЫЙ КОД"));
    // Unrelated labels.
    CHECK(!name("username"));
    CHECK(!name("search"));
    CHECK(!name(""));
    // Secondary signals: automation id / class name / help text.
    CHECK(isVerificationCodeLabel(nullptr, "otp-input", nullptr, nullptr));
    CHECK(isVerificationCodeLabel(nullptr, nullptr, nullptr, "6 位验证码"));
    CHECK(isVerificationCodeLabel("phone number", "one-time-code", nullptr, nullptr));
    // "sms-code" alone is a bare "code" — no trigger keyword, stays untouched.
    CHECK(!isVerificationCodeLabel("phone number", "sms-code", nullptr, nullptr));
    CHECK(!isVerificationCodeLabel("phone number", "search-box", nullptr, nullptr));
    // No fields at all.
    CHECK(!isVerificationCodeLabel(nullptr, nullptr, nullptr, nullptr));
    // Exclusion wins regardless of which field carries it.
    CHECK(!isVerificationCodeLabel("验证码", "captcha-image", nullptr, nullptr));
    CHECK(!isVerificationCodeLabel(nullptr, nullptr, "Edit", "图形验证码，不区分大小写"));

    if (g_failures == 0) std::printf("sensitive_fields_test: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
