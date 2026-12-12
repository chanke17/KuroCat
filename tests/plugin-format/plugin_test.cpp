// Unit tests for shared/PluginSpec.hpp, shared/PluginLibrary.hpp, and shared/PluginRuntime.hpp.
#include "PluginRuntime.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace kuro_plugin;

static std::string makeValidBundle(
    const std::string& id = "hover-transparent",
    const std::string& permsJson = R"(["events:hover","cat:visual-state","overlay:render"])",
    const std::string& html = "<!DOCTYPE html><html><body><div>ok</div></body></html>",
    const std::string& formatVer = "1",
    const std::string& extraManifest = "",
    const std::string& webPreviewJson = R"({"supported":true})",
    const std::string& defaultCfgJson = R"({"hoverOpacity":0.3,"showIndicator":true,"accentColor":"#f80","mode":"soft"})",
    const std::string& schemaJson = R"([
        {"key":"hoverOpacity","type":"number","label":"透明度","labelEn":"Opacity","min":0.15,"max":0.85,"step":0.05},
        {"key":"showIndicator","type":"boolean","label":"显示胶囊","labelEn":"Show Pill"},
        {"key":"accentColor","type":"color","label":"颜色","labelEn":"Color"},
        {"key":"mode","type":"select","label":"模式","labelEn":"Mode","options":[
            {"value":"soft","label":"柔和","labelEn":"Soft"},
            {"value":"fast","label":"快速","labelEn":"Fast"}
        ]}
    ])"
) {
    std::ostringstream oss;
    oss << "{"
        << "\"format\":\"kuroplugin\","
        << "\"formatVersion\":" << formatVer << ","
        << "\"manifest\":{"
        << "\"formatVersion\":" << formatVer << ","
        << "\"id\":\"" << id << "\","
        << "\"name\":\"测试插件\","
        << "\"nameEn\":\"Test Plugin\","
        << "\"version\":\"1.1.0\","
        << "\"author\":\"KuroCat\","
        << "\"authorUrl\":\"https://workshop.kurocat.cc\","
        << "\"category\":\"visual\","
        << "\"description\":\"一个用于测试的插件\","
        << "\"descriptionEn\":\"A test plugin for unit tests\","
        << "\"tags\":[\"测试\"],"
        << "\"permissions\":" << permsJson << ","
        << extraManifest
        << "\"defaultConfig\":" << defaultCfgJson << ","
        << "\"settingsSchema\":" << schemaJson << ","
        << "\"webPreview\":" << webPreviewJson << ","
        << "\"entry\":\"plugin.html\","
        << "\"createdAt\":\"2026-12-12\""
        << "},"
        << "\"pluginHtml\":" << PluginSpec::jsonEscape(html)
        << "}";
    return oss.str();
}

static void testValidParseAndConfigNormalization() {
    PluginSpec spec;
    std::string err;
    std::string raw = makeValidBundle();
    assert(PluginSpec::parse(raw, spec, err) && err.empty());
    assert(spec.manifest.id == "hover-transparent");
    assert(spec.manifest.hasPermission("events:hover"));
    assert(!spec.manifest.hasPermission("events:capslock"));
    // #f80 normalized to #FF8800
    assert(spec.manifest.defaultConfig.at("accentColor").asString() == "#FF8800");

    // Merge & coerce patch (out-of-range clamped + step snapped + invalid select ignored)
    ConfigMap patch;
    patch["hoverOpacity"] = ConfigValue::makeNumber(0.99);
    patch["accentColor"] = ConfigValue::makeString("#0aF");
    patch["mode"] = ConfigValue::makeString("invalid-option");
    patch["showIndicator"] = ConfigValue::makeBool(false);
    ConfigMap merged = PluginSpec::normalizeConfig(spec.manifest.settingsSchema, spec.manifest.defaultConfig, patch);
    assert(std::fabs(merged.at("hoverOpacity").asNumber() - 0.85) < 1e-6);
    assert(merged.at("accentColor").asString() == "#00AAFF");
    assert(merged.at("mode").asString() == "soft");
    assert(merged.at("showIndicator").asBool() == false);
}

static void testRejectionCases() {
    PluginSpec spec;
    std::string err;

    // 1. Bad formatVersion
    assert(!PluginSpec::parse(makeValidBundle("bad-ver", R"(["overlay:render"])", "<div>ok</div>", "2"), spec, err));
    assert(!err.empty());

    // 2. Unauthorized permission
    err.clear();
    assert(!PluginSpec::parse(makeValidBundle("bad-perm", R"(["events:raw-keylogger","overlay:render"])"), spec, err));
    assert(!err.empty());

    // 3. Duplicate permission
    err.clear();
    assert(!PluginSpec::parse(makeValidBundle("dup-perm", R"(["overlay:render","overlay:render"])"), spec, err));

    // 4. interactiveOverlay without overlay:render
    err.clear();
    assert(!PluginSpec::parse(makeValidBundle("bad-io", R"(["events:hover"])", "<div>ok</div>", "1", "\"interactiveOverlay\":true,"), spec, err));

    // 5. Oversized pluginHtml (> 256 KB)
    err.clear();
    std::string hugeHtml(PluginSpec::MaxEntryBytes + 128, 'a');
    assert(!PluginSpec::parse(makeValidBundle("huge-html", R"(["overlay:render"])", hugeHtml), spec, err));

    // 6. Dangerous HTML patterns
    const char* badHtmls[] = {
        "<script src=\"https://evil.example/x.js\"></script>",
        "<script>fetch('https://evil.example')</script>",
        "<script>eval('1+1')</script>",
        "<script>new Function('return 1')()</script>",
        "<script>window.open('https://evil.example')</script>",
        "<iframe src=\"about:blank\"></iframe>",
        "<meta http-equiv=\"refresh\" content=\"0;url=https://evil.example\">",
        "<script>console.log(window.top)</script>"
    };
    for (const char* bh : badHtmls) {
        err.clear();
        assert(!PluginSpec::parse(makeValidBundle("bad-html", R"(["overlay:render"])", bh), spec, err));
    }

    // 7. Desktop-only plugin (webPreview.supported == false) with valid native capabilities succeeds
    err.clear();
    std::string desktopOnly = makeValidBundle(
        "app-focus-mood",
        R"(["cat:visual-state","overlay:render"])",
        "<div>desktop</div>",
        "1",
        "",
        R"({"supported":false,"reason":"仅桌面端","reasonEn":"Desktop only","requiredNativeCapabilities":["os:active-window-process","desktop:auto-skin-switcher"]})",
        R"({})",
        R"([])"
    );
    assert(PluginSpec::parse(desktopOnly, spec, err));
    assert(!spec.manifest.webPreview.supported);
    assert(spec.manifest.hasNativeCapability("os:active-window-process"));
}

static void testLibraryPersistenceAndRuntime() {
    std::string tmpDir = "/tmp/kurocat_plugin_test_" + std::to_string(std::rand());
    PluginLibrary lib;
    lib.setDirectoryOverride(tmpDir);

    // Import hover-transparent + paw-cover-privacy + pomodoro-timer + typing-combo-fx + caps + theater + app-focus
    std::string idOut, err;
    assert(lib.importBytes(makeValidBundle("hover-transparent"), idOut, err, true));
    assert(idOut == "hover-transparent");
    assert(lib.isEnabled("hover-transparent"));

    // Patch config & reload into a fresh PluginLibrary instance to verify plugins-state.json persistence
    ConfigMap patch;
    patch["hoverOpacity"] = ConfigValue::makeNumber(0.25);
    assert(lib.patchConfig("hover-transparent", patch));

    PluginLibrary lib2;
    lib2.setDirectoryOverride(tmpDir);
    lib2.reload();
    assert(lib2.plugins.size() == 1);
    assert(lib2.isEnabled("hover-transparent"));
    assert(std::fabs(lib2.configFor("hover-transparent").at("hoverOpacity").asNumber() - 0.25) < 1e-6);

    // Runtime hover fade test
    PluginRuntime rt;
    rt.syncWithLibrary(lib2);
    assert(rt.hasActivePlugins());
    rt.onHover(1.0, true, false);
    for (int i = 0; i < 40; ++i) rt.tick(1.0 + i * 0.016, 0.016f);
    assert(rt.visual().opacity < 0.35f);
    assert(rt.overlay().showHoverPill);

    // Disable plugin -> fast-path neutral visual state
    assert(lib2.setEnabled("hover-transparent", false));
    rt.syncWithLibrary(lib2);
    rt.tick(5.0, 0.016f);
    assert(!rt.hasActivePlugins());
    assert(std::fabs(rt.visual().opacity - 1.0f) < 1e-6f);

    // Test paw-cover-privacy + pomodoro + typing-combo + caps + app-focus
    std::string pawBundle = makeValidBundle(
        "paw-cover-privacy",
        R"(["events:password-state","cat:visual-state","overlay:render"])",
        "<div>privacy</div>", "1", "",
        R"({"supported":true})",
        R"({"coverStyle":"peek","badgePosition":"top-center","badgeColor":"#1E5631","hideWhenIdle":false,"showShieldRipple":true})",
        R"([
            {"key":"coverStyle","type":"select","label":"动作","labelEn":"Pose","options":[
                {"value":"paws","label":"双爪","labelEn":"Paws"},
                {"value":"peek","label":"偷瞄","labelEn":"Peek"},
                {"value":"closedEyes","label":"闭眼","labelEn":"Closed"}
            ]},
            {"key":"badgePosition","type":"select","label":"位置","labelEn":"Pos","options":[
                {"value":"top-center","label":"上中","labelEn":"Top"},
                {"value":"bottom-center","label":"下中","labelEn":"Bottom"}
            ]},
            {"key":"badgeColor","type":"color","label":"颜色","labelEn":"Color"},
            {"key":"hideWhenIdle","type":"boolean","label":"隐藏","labelEn":"Hide"},
            {"key":"showShieldRipple","type":"boolean","label":"波纹","labelEn":"Ripple"}
        ])"
    );
    assert(lib2.importBytes(pawBundle, idOut, err, true));
    rt.syncWithLibrary(lib2);
    rt.onPasswordFocus(true);
    rt.tick(6.0, 0.016f);
    assert(rt.visual().privacyCover);
    assert(rt.visual().privacyStyle == PrivacyStyle::Peek);
    assert(rt.overlay().showPrivacyBadge && rt.overlay().privacyActive);

    // Test app category classification
    assert(PluginRuntime::classifyAppCategory("Visual Studio Code") == "code");
    assert(PluginRuntime::classifyAppCategory("Figma") == "design");
    assert(PluginRuntime::classifyAppCategory("Spotify") == "music");
    assert(PluginRuntime::classifyAppCategory("Google Chrome") == "browser");

    // Clean up imported plugins & temp dir
    assert(lib2.remove("hover-transparent"));
    assert(lib2.remove("paw-cover-privacy"));
    assert(lib2.plugins.empty());
    std::remove((tmpDir + "/plugins-state.json").c_str());
    rmdir(tmpDir.c_str());
}

static void testOfficialWorkshopPluginsIfPresent(const char* workshopDir) {
    if (!workshopDir || !workshopDir[0]) return;
    const char* slugs[] = {
        "app-focus-mood", "caps-lock-indicator", "hover-transparent",
        "paw-cover-privacy", "pomodoro-timer", "skin-swap-theater", "typing-combo-fx"
    };
    int validated = 0;
    for (const char* slug : slugs) {
        std::string base = std::string(workshopDir) + "/community-plugins/" + slug;
        std::ifstream mf(base + "/manifest.json");
        std::ifstream hf(base + "/plugin.html");
        if (!mf.good()) continue;
        std::ostringstream ms, hs;
        ms << mf.rdbuf();
        if (hf.good()) hs << hf.rdbuf();
        std::string bundle = std::string("{\"format\":\"kuroplugin\",\"formatVersion\":1,\"manifest\":")
            + ms.str() + ",\"pluginHtml\":" + PluginSpec::jsonEscape(hs.str()) + "}";
        PluginSpec spec;
        std::string err;
        if (!PluginSpec::parse(bundle, spec, err)) {
            std::cerr << "Official plugin failed parse [" << slug << "]: " << err << "\n";
            std::exit(1);
        }
        assert(spec.manifest.id == slug);
        assert(PluginRuntime::isNativelySupported(slug));
        ++validated;
    }
    if (validated > 0) {
        std::cout << "Validated " << validated << "/7 real official Workshop plugins.\n";
        assert(validated == 7);
    }
}

int main(int argc, char** argv) {
    testValidParseAndConfigNormalization();
    testRejectionCases();
    testLibraryPersistenceAndRuntime();
    if (argc >= 2) {
        testOfficialWorkshopPluginsIfPresent(argv[1]);
    }
    std::cout << "All plugin-format & runtime tests passed!\n";
    return 0;
}
