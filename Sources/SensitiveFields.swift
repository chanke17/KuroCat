// Keyword matching for one-time credential input fields (SMS / e-mail verification
// codes typed as login secrets) — the Swift twin of shared/SensitiveFields.hpp, which
// serves Windows and Linux. Keep the two lists in sync.
//
// Password fields are detected natively (kAXSecureTextFieldSubrole here, UIA IsPassword
// on Windows, AT-SPI password state on Linux); no accessibility API exposes "one-time
// code", so callers match the focused field's accessible label text (aria-label /
// label / placeholder) against the lists below. Graphical human-verification CAPTCHA
// challenges are deliberately excluded — they are not typed secrets.
//
// Contract: only invoke isVerificationCodeLabel for focused *text input* elements
// (AXTextField / AXTextArea role here) so buttons such as "获取验证码" / "Get code"
// never match. All matching is case-insensitive; ASCII keywords must sit on word
// boundaries ("otp" does not match "hotpot") and both sides treat '-' and '_' as
// spaces (labels say "one-time code", automation ids say "one-time-code").
enum SensitiveFields {
    /// Human-verification challenges that merely look like code inputs — never treated
    /// as sensitive. Checked first and wins over codeLabels.
    static let excludedLabels: [String] = [
        "图形验证码", "图片验证码", "人机验证",
        "captcha", "recaptcha", "hcaptcha", "turnstile",
    ]

    /// One-time credential codes the user types (SMS / e-mail login codes).
    static let codeLabels: [String] = [
        "验证码", "校验码", "动态码", "动态密码", "安全码",
        "verification code", "one-time code", "one-time passcode", "security code", "otp",
        "код подтверждения", "одноразовый код",
    ]

    private static func isAsciiAlnum(_ c: Character) -> Bool {
        (("0"..."9").contains(c)) || (("a"..."z").contains(c)) || (("A"..."Z").contains(c))
    }

    /// Substring search over lowercased text; ASCII-only keywords additionally require
    /// non-alphanumeric neighbours (or string edges) so "otp" does not match "hotpot".
    private static func containsLabel(_ text: String, keyword rawKeyword: String) -> Bool {
        guard !text.isEmpty, !rawKeyword.isEmpty else { return false }
        let keyword = Array(rawKeyword.replacingOccurrences(of: "-", with: " ")
                                      .replacingOccurrences(of: "_", with: " ")
                                      .lowercased())
        let normalized = Array(text.replacingOccurrences(of: "-", with: " ")
                                      .replacingOccurrences(of: "_", with: " ")
                                      .lowercased())
        guard !keyword.isEmpty, normalized.count >= keyword.count else { return false }
        let asciiOnly = keyword.allSatisfy { $0.isASCII }
        outer: for start in 0...(normalized.count - keyword.count) {
            for (i, c) in keyword.enumerated() where normalized[start + i] != c { continue outer }
            let leftOK = start == 0 || !isAsciiAlnum(normalized[start - 1])
            let end = start + keyword.count
            let rightOK = end == normalized.count || !isAsciiAlnum(normalized[end])
            if leftOK && rightOK { return true }
        }
        return false
    }

    /// True when any of the given label texts (description / title / placeholder /
    /// help — any may be empty) marks the focused text field as a one-time credential
    /// code input. Excluded labels win over code labels.
    static func isVerificationCodeLabel(_ fields: String...) -> Bool {
        let lowered = fields.filter { !$0.isEmpty }
        guard !lowered.isEmpty else { return false }
        for field in lowered {
            for excluded in excludedLabels where containsLabel(field, keyword: excluded) {
                return false
            }
        }
        for field in lowered {
            for label in codeLabels where containsLabel(field, keyword: label) {
                return true
            }
        }
        return false
    }
}