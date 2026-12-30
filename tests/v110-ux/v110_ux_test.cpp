// Unit tests for KuroCat v1.10.0 UX & Game-Mode behavior, purr auto-mute gating,
// key badge scaling, and plugin config visual-editor schema/fallback round-trip.
#include "UxBehavior.hpp"
#include "KeySound.hpp"
#include "PluginLibrary.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <vector>

using namespace kuro_ux;
using namespace keysound;
using namespace kuro_plugin;

static void testPurrAutoMuteAndSmoothEnvelope() {
    // User settings (must never be mutated by suppression logic)
    const PurrMode userModeAmbient = PurrMode::Ambient;
    const PurrMode userModePet = PurrMode::PetOrSleep;
    const PurrMode userModeOff = PurrMode::Off;
    const int userVolume = 70;

    // 1. Auto-mute ON + music playing -> suppresses purr
    EffectiveBehavior ebMusic = resolveEffectiveBehavior(
        MouseHoldMode::Auto, false, /*gameMode*/ false, /*autoMute*/ true, /*media*/ true, /*fullscreen*/ false);
    assert(ebMusic.suppressPurr);
    assert(purrTargetLevel(userModeAmbient, 0.8f, 0.9f, 1.0f, 0.0f, 0.0f, 0.0f, ebMusic.suppressPurr) == 0.0f);
    assert(purrTargetLevel(userModePet, 0.9f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ebMusic.suppressPurr) == 0.0f);

    // 2. Auto-mute ON + fullscreen app -> suppresses purr
    EffectiveBehavior ebFs = resolveEffectiveBehavior(
        MouseHoldMode::Auto, false, /*gameMode*/ false, /*autoMute*/ true, /*media*/ false, /*fullscreen*/ true);
    assert(ebFs.suppressPurr);
    assert(purrTargetLevel(userModeAmbient, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ebFs.suppressPurr) == 0.0f);

    // 3. Auto-mute OFF + music/fullscreen -> does NOT suppress purr
    EffectiveBehavior ebNoAuto = resolveEffectiveBehavior(
        MouseHoldMode::Auto, false, /*gameMode*/ false, /*autoMute*/ false, /*media*/ true, /*fullscreen*/ true);
    assert(!ebNoAuto.suppressPurr);
    assert(purrTargetLevel(userModeAmbient, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ebNoAuto.suppressPurr) > 0.5f);

    // 4. Stopping music & leaving fullscreen -> resumes purr when mode != Off, stays 0 when mode == Off
    EffectiveBehavior ebClear = resolveEffectiveBehavior(
        MouseHoldMode::Auto, false, /*gameMode*/ false, /*autoMute*/ true, /*media*/ false, /*fullscreen*/ false);
    assert(!ebClear.suppressPurr);
    assert(purrTargetLevel(userModeAmbient, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ebClear.suppressPurr) >= 0.58f);
    assert(purrTargetLevel(userModeOff, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, ebClear.suppressPurr) == 0.0f);

    // 5. Verify PurrSynth smoothly fades to 0 on suppress (no abrupt step pop) and fades back cleanly
    PurrSynth synth;
    const float volGain = volumeGain(userVolume);
    synth.setState(0.8f, volGain);
    std::vector<float> buf(480, 0.0f);
    for (int i = 0; i < 40; ++i) {
        std::fill(buf.begin(), buf.end(), 0.0f);
        synth.renderAdd(buf.data(), (int)buf.size());
    }
    assert(synth.isActive());

    // Suppress -> target drops to 0; check no huge single-sample jump during fade-out
    synth.setState(0.0f, volGain);
    float prevSample = buf.back();
    float maxJump = 0.0f;
    for (int i = 0; i < 40; ++i) {
        std::fill(buf.begin(), buf.end(), 0.0f);
        synth.renderAdd(buf.data(), (int)buf.size());
        for (float s : buf) {
            maxJump = std::max(maxJump, std::fabs(s - prevSample));
            prevSample = s;
        }
    }
    assert(!synth.isActive());
    assert(maxJump < 0.25f); // smooth release, no harsh digital click/pop

    // Unsuppress -> resumes cleanly
    synth.setState(0.75f, volGain);
    assert(synth.isActive());
    std::fill(buf.begin(), buf.end(), 0.0f);
    assert(synth.renderAdd(buf.data(), (int)buf.size()));

    // Verify background polling keeps running for purr auto-mute even if visual headphones / auto-hide are OFF
    assert(shouldPollMusic(/*autoHeadphones*/ false, /*purrMode*/ 2, /*autoMute*/ true));
    assert(!shouldPollMusic(/*autoHeadphones*/ false, /*purrMode*/ 0, /*autoMute*/ true));
    assert(!shouldPollMusic(/*autoHeadphones*/ false, /*purrMode*/ 2, /*autoMute*/ false));
    assert(shouldPollMusic(/*autoHeadphones*/ true, /*purrMode*/ 0, /*autoMute*/ false));

    assert(shouldPollFullscreen(/*autoHide*/ false, /*obsHide*/ false, /*purrMode*/ 1, /*autoMute*/ true));
    assert(!shouldPollFullscreen(/*autoHide*/ false, /*obsHide*/ false, /*purrMode*/ 0, /*autoMute*/ true));
    assert(!shouldPollFullscreen(/*autoHide*/ true, /*obsHide*/ true, /*purrMode*/ 0, /*autoMute*/ true));
    assert(shouldPollFullscreen(/*autoHide*/ true, /*obsHide*/ true, /*purrMode*/ 2, /*autoMute*/ true));
}

static void testGameModeMouseHoldSleepAndGaze() {
    // Clamping legacy / out-of-range values
    assert(clampMouseHoldMode(-1) == MouseHoldMode::Auto);
    assert(clampMouseHoldMode(0) == MouseHoldMode::Auto);
    assert(clampMouseHoldMode(1) == MouseHoldMode::Always);
    assert(clampMouseHoldMode(2) == MouseHoldMode::Never);
    assert(clampMouseHoldMode(99) == MouseHoldMode::Auto);

    assert(clampSleepDelayMode(-5) == SleepDelayMode::Default);
    assert(clampSleepDelayMode(0) == SleepDelayMode::Default);
    assert(clampSleepDelayMode(1) == SleepDelayMode::Long);
    assert(clampSleepDelayMode(2) == SleepDelayMode::VeryLong);
    assert(clampSleepDelayMode(3) == SleepDelayMode::Never);
    assert(clampSleepDelayMode(42) == SleepDelayMode::Default);

    // Exact existing sleep timings on Default tier
    assert(sleepDelayEnabled(SleepDelayMode::Default));
    assert(sleepStartSeconds(SleepDelayMode::Default) == 45.0);
    assert(yawnStartSeconds(SleepDelayMode::Default) == 42.0);
    assert(sleepStartSeconds(SleepDelayMode::Long) == 180.0);
    assert(yawnStartSeconds(SleepDelayMode::Long) == 177.0);
    assert(sleepStartSeconds(SleepDelayMode::VeryLong) == 300.0);
    assert(yawnStartSeconds(SleepDelayMode::VeryLong) == 297.0);
    assert(!sleepDelayEnabled(SleepDelayMode::Never));
    assert(sleepStartSeconds(SleepDelayMode::Never) == 0.0);

    // Three-state mouse hold activity
    auto aAutoOff = resolveMouseHoldActivity(MouseHoldMode::Auto, false, false);
    assert(!aAutoOff.recent && !aAutoOff.activelyUsed);
    auto aAutoOn = resolveMouseHoldActivity(MouseHoldMode::Auto, true, false);
    assert(aAutoOn.recent && !aAutoOn.activelyUsed);
    auto aAlways = resolveMouseHoldActivity(MouseHoldMode::Always, false, false);
    assert(aAlways.recent && aAlways.activelyUsed);
    auto aNever = resolveMouseHoldActivity(MouseHoldMode::Never, true, true);
    assert(!aNever.recent && !aNever.activelyUsed);

    // Game Mode enters -> forces Always mouse + Lock Gaze Center + Suppress Purr,
    // WITHOUT touching user's persisted Never / false / autoMute=false preferences!
    MouseHoldMode userMouse = MouseHoldMode::Never;
    bool userLockGaze = false;
    bool userAutoMute = false;

    EffectiveBehavior inGame = resolveEffectiveBehavior(
        userMouse, userLockGaze, /*gameMode*/ true, userAutoMute, /*media*/ false, /*fs*/ false);
    assert(inGame.mouseHoldMode == MouseHoldMode::Always);
    assert(inGame.lockGazeCenter == true);
    assert(inGame.suppressPurr == true);

    // Exit Game Mode -> restores exact original persisted preferences
    EffectiveBehavior outGame = resolveEffectiveBehavior(
        userMouse, userLockGaze, /*gameMode*/ false, userAutoMute, /*media*/ false, /*fs*/ false);
    assert(outGame.mouseHoldMode == MouseHoldMode::Never);
    assert(outGame.lockGazeCenter == false);
    assert(outGame.suppressPurr == false);
}

static void testLockGazeTargetMousePawAndCatViewPointer() {
    // Custom Lock Eyes target (#202) clamps to -1..1 and rejects non-finite input
    assert(clampLockGazeAxis(0.0f) == 0.0f);
    assert(std::fabs(clampLockGazeAxis(0.45f) - 0.45f) < 1e-6f);
    assert(clampLockGazeAxis(5.0f) == 1.0f);
    assert(clampLockGazeAxis(-5.0f) == -1.0f);
    assert(clampLockGazeAxis(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    assert(clampLockGazeAxis(std::numeric_limits<float>::infinity()) == 0.0f);

    // Always-hold (#202): the mouse paw is locked only in Always mode (also Game Mode's effective mode)
    assert(!mousePawLocked(MouseHoldMode::Auto));
    assert(mousePawLocked(MouseHoldMode::Always));
    assert(!mousePawLocked(MouseHoldMode::Never));
    EffectiveBehavior game = resolveEffectiveBehavior(
        MouseHoldMode::Never, false, /*gameMode*/ true, false, false, false);
    assert(mousePawLocked(game.mouseHoldMode));

    // Cat-view pointer (#92): default keeps the cursor direction, enabled inverts both axes
    assert(pointerDirectionSign(false) == 1.0f);
    assert(pointerDirectionSign(true) == -1.0f);
}

static void testKeyBadgeScaleAndBounds() {
    assert(clampKeyBadgeScalePct(0) == 75);
    assert(clampKeyBadgeScalePct(74) == 75);
    assert(clampKeyBadgeScalePct(75) == 75);
    assert(clampKeyBadgeScalePct(100) == 100);
    assert(clampKeyBadgeScalePct(150) == 150);
    assert(clampKeyBadgeScalePct(200) == 200);
    assert(clampKeyBadgeScalePct(999) == 200);
    assert(std::fabs(keyBadgeScaleFactor(100) - 1.0f) < 1e-6f);
    assert(std::fabs(keyBadgeScaleFactor(150) - 1.5f) < 1e-6f);
    assert(std::fabs(keyBadgeScaleFactor(200) - 2.0f) < 1e-6f);

    // 200% wide badge near top-left edge is clamped inside 360x320 canvas without clipping
    BadgePoint pTL = clampBadgeCenter(4.0f, 2.0f, 38.0f, 22.0f);
    assert(pTL.x >= 41.0f && pTL.y >= 26.0f);
    BadgePoint pBR = clampBadgeCenter(358.0f, 319.0f, 38.0f, 22.0f);
    assert(pBR.x <= 319.0f && pBR.y <= 294.0f);
    // Normal centered badge stays unchanged
    BadgePoint pMid = clampBadgeCenter(180.0f, 160.0f, 15.0f, 11.0f);
    assert(std::fabs(pMid.x - 180.0f) < 1e-6f && std::fabs(pMid.y - 160.0f) < 1e-6f);
}

static std::string makeMinimalBundle(const std::string& id,
                                     const std::string& defaultCfgJson,
                                     const std::string& schemaJson) {
    std::ostringstream oss;
    oss << "{"
        << "\"format\":\"kuroplugin\",\"formatVersion\":1,"
        << "\"manifest\":{"
        << "\"formatVersion\":1,\"id\":\"" << id << "\","
        << "\"name\":\"设置测试\",\"nameEn\":\"Settings Test\","
        << "\"version\":\"1.0.0\",\"author\":\"KuroCat\","
        << "\"category\":\"visual\","
        << "\"description\":\"测试插件\",\"descriptionEn\":\"Test plugin\","
        << "\"permissions\":[\"overlay:render\"],"
        << "\"defaultConfig\":" << defaultCfgJson << ","
        << "\"settingsSchema\":" << schemaJson << ","
        << "\"webPreview\":{\"supported\":true},"
        << "\"entry\":\"plugin.html\",\"createdAt\":\"2026-12-22\""
        << "},"
        << "\"pluginHtml\":\"<div>ok</div>\""
        << "}";
    return oss.str();
}

static void testPluginSettingsSchemaFallbackAndMalformedJson() {
    std::string tmpDir = "/tmp/kurocat_v110_plugin_cfg_" + std::to_string(std::rand());
    PluginLibrary lib;
    lib.setDirectoryOverride(tmpDir);

    // 1. Plugin with full schema including visibleWhen
    std::string schemaBundle = makeMinimalBundle(
        "schema-plugin",
        R"({"enabledGlow":true,"glowStrength":0.5,"style":"neon","accentColor":"#ff8800"})",
        R"([
            {"key":"enabledGlow","type":"boolean","label":"发光","labelEn":"Glow"},
            {"key":"glowStrength","type":"number","label":"强度","labelEn":"Strength","min":0.1,"max":1.0,"step":0.1,"visibleWhen":{"key":"enabledGlow","equals":true}},
            {"key":"style","type":"select","label":"样式","labelEn":"Style","options":[
                {"value":"neon","label":"霓虹","labelEn":"Neon"},
                {"value":"soft","label":"柔和","labelEn":"Soft"}
            ]},
            {"key":"accentColor","type":"color","label":"颜色","labelEn":"Color","visibleWhen":{"key":"style","in":["neon"]}}
        ])"
    );
    std::string idOut, err;
    assert(lib.importBytes(schemaBundle, idOut, err, true));
    const InstalledPlugin* sp = lib.find("schema-plugin");
    assert(sp != nullptr);
    auto effSchema = PluginSpec::effectiveSettingsSchema(sp->spec.manifest, sp->config);
    assert(effSchema.size() == 4);
    assert(PluginSpec::isSettingVisible(effSchema[1], sp->config)); // enabledGlow == true
    assert(PluginSpec::isSettingVisible(effSchema[3], sp->config)); // style == neon

    // Patch config via UI flow & verify visibleWhen updates + round-trip persistence
    ConfigMap patch;
    patch["enabledGlow"] = ConfigValue::makeBool(false);
    patch["style"] = ConfigValue::makeString("soft");
    patch["glowStrength"] = ConfigValue::makeNumber(0.84); // snaps to 0.8
    assert(lib.patchConfig("schema-plugin", patch));
    sp = lib.find("schema-plugin");
    assert(!PluginSpec::isSettingVisible(effSchema[1], sp->config));
    assert(!PluginSpec::isSettingVisible(effSchema[3], sp->config));
    assert(std::fabs(sp->config.at("glowStrength").asNumber() - 0.8) < 1e-6);

    // Reset defaults restores original manifest defaultConfig
    assert(lib.resetConfig("schema-plugin"));
    sp = lib.find("schema-plugin");
    assert(sp->config.at("enabledGlow").asBool() == true);
    assert(sp->config.at("style").asString() == "neon");
    assert(std::fabs(sp->config.at("glowStrength").asNumber() - 0.5) < 1e-6);

    // 2. Plugin with empty settingsSchema + fallback keys in plugins-state.json
    std::string emptySchemaBundle = makeMinimalBundle("empty-schema-plugin", R"({})", R"([])");
    assert(lib.importBytes(emptySchemaBundle, idOut, err, true));
    ConfigMap fbPatch;
    fbPatch["customFlag"] = ConfigValue::makeBool(true);
    fbPatch["customCount"] = ConfigValue::makeNumber(12);
    fbPatch["customTag"] = ConfigValue::makeString("hello");
    fbPatch["customHex"] = ConfigValue::makeString("#11aa22");
    fbPatch["bad key!"] = ConfigValue::makeString("ignored");
    assert(lib.patchConfig("empty-schema-plugin", fbPatch));

    // Reload from disk -> valid fallback keys preserved, invalid key rejected
    PluginLibrary libReload;
    libReload.setDirectoryOverride(tmpDir);
    libReload.reload();
    const InstalledPlugin* fp = libReload.find("empty-schema-plugin");
    assert(fp != nullptr);
    assert(fp->config.count("customFlag") == 1 && fp->config.at("customFlag").asBool() == true);
    assert(fp->config.count("customCount") == 1 && std::fabs(fp->config.at("customCount").asNumber() - 12.0) < 1e-6);
    assert(fp->config.count("customTag") == 1 && fp->config.at("customTag").asString() == "hello");
    assert(fp->config.count("customHex") == 1 && fp->config.at("customHex").asString() == "#11aa22");
    assert(fp->config.count("bad key!") == 0);

    auto fbItems = PluginSpec::effectiveSettingsSchema(fp->spec.manifest, fp->config);
    assert(fbItems.size() == 4);
    bool sawBool = false, sawNum = false, sawStr = false, sawColor = false;
    for (const auto& it : fbItems) {
        assert(it.isFallback);
        if (it.key == "customFlag") sawBool = (it.type == SettingType::Boolean);
        if (it.key == "customCount") sawNum = (it.type == SettingType::Number);
        if (it.key == "customTag") sawStr = (it.type == SettingType::String);
        if (it.key == "customHex") sawColor = (it.type == SettingType::Color);
    }
    assert(sawBool && sawNum && sawStr && sawColor);

    // 3. Corrupted / malformed plugins-state.json never crashes reload()
    {
        std::ofstream bad(tmpDir + "/plugins-state.json", std::ios::trunc);
        bad << "{ \"formatVersion\": 1, \"plugins\": { \"schema-plugin\": { \"enabled\": \"oops\", \"config\": [1,2,3";
    }
    PluginLibrary libBad;
    libBad.setDirectoryOverride(tmpDir);
    libBad.reload();
    assert(libBad.plugins.size() == 2); // bundles still load safely with default config

    // Cleanup temp directory
    std::string cmd = "rm -rf '" + tmpDir + "'";
    (void)std::system(cmd.c_str());
}

int main() {
    testPurrAutoMuteAndSmoothEnvelope();
    testGameModeMouseHoldSleepAndGaze();
    testLockGazeTargetMousePawAndCatViewPointer();
    testKeyBadgeScaleAndBounds();
    testPluginSettingsSchemaFallbackAndMalformedJson();
    std::cout << "v110_ux_test: ALL PASSED\n";
    return 0;
}
