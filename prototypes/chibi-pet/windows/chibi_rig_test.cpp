#include "ChibiConfig.hpp"
#include "ChibiPhysics.hpp"
#include "ChibiRig.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void expectNear(double actual, double expected, double eps, const std::string& msg) {
    if (std::abs(actual - expected) > eps) {
        std::cerr << "[FAIL] " << msg << " (actual=" << actual << ", expected=" << expected << ")\n";
        ++g_failures;
    }
}

std::string readWholeFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return "";
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

} // namespace

int main(int argc, char** argv) {
    const std::string rigPath = argc > 1 ? argv[1] : "prototypes/chibi-pet/characters/xhs-gold-oc/rig.json";
    const std::string jsonText = readWholeFile(rigPath);
    expect(!jsonText.empty(), "rig.json must exist and be non-empty at " + rigPath);
    if (jsonText.empty()) return 1;

    // 1. Parse real rig.json
    chibi::RigSpec rig;
    std::string err;
    const bool parsed = chibi::parseChibiRigJson(jsonText, rig, err);
    expect(parsed, "parseChibiRigJson should succeed: " + err);
    expect(rig.format == "kuro-chibi", "format == kuro-chibi");
    expect(rig.formatVersion == 1, "formatVersion == 1");
    expect(rig.id == "xhs-gold-oc", "id == xhs-gold-oc");
    expect(!rig.name.empty(), "name is non-empty UTF-8");
    expectNear(rig.canvasWidth, 360.0, 1e-6, "canvasWidth == 360");
    expectNear(rig.canvasHeight, 320.0, 1e-6, "canvasHeight == 320");

    // Anchors & parallax
    expectNear(rig.anchors.neck.x, 179.1, 1e-6, "neck.x");
    expectNear(rig.anchors.neck.y, 204.4, 1e-6, "neck.y");
    expectNear(rig.anchors.leftShoulder.x, 154.0, 1e-6, "leftShoulder.x");
    expectNear(rig.anchors.leftShoulder.y, 225.0, 1e-6, "leftShoulder.y");
    expectNear(rig.anchors.rightShoulder.x, 203.5, 1e-6, "rightShoulder.x");
    expectNear(rig.anchors.rightShoulder.y, 225.0, 1e-6, "rightShoulder.y");
    expectNear(rig.anchors.leftHandTip.x, 122.9, 1e-6, "leftHandTip.x");
    expectNear(rig.anchors.rightHandTip.x, 235.1, 1e-6, "rightHandTip.x");
    expectNear(rig.parallax.backHair, -0.45, 1e-6, "parallax.backHair");
    expectNear(rig.parallax.frontHair, 1.25, 1e-6, "parallax.frontHair");
    expectNear(rig.parallax.pupils.x, 3.4, 1e-6, "parallax.pupils.x");
    expectNear(rig.parallax.pupils.y, 2.2, 1e-6, "parallax.pupils.y");

    // Eye sockets & pet zone
    expect(rig.eyeSockets.size() == 2, "2 eye sockets defined");
    if (rig.eyeSockets.size() == 2) {
        expectNear(rig.eyeSockets[0].rotDeg, 3.0, 1e-6, "left eye socket rotDeg");
        expectNear(rig.eyeSockets[1].rotDeg, -3.0, 1e-6, "right eye socket rotDeg");
    }
    expect(chibi::isInPetZone(rig.petZone, 180.0, 136.0), "petZone center is inside");
    expect(!chibi::isInPetZone(rig.petZone, 10.0, 10.0), "far corner is outside petZone");

    // Desk geometry & colors
    expect(rig.isMouseLeft(), "mousePlacement == left");
    expectNear(rig.desk.keyboard.x, 138.0, 1e-6, "keyboard.x");
    expectNear(rig.desk.keyboard.w, 156.0, 1e-6, "keyboard.w");
    expectNear(rig.desk.mouse.cx, 107.0, 1e-6, "mouse.cx");
    expect(rig.desk.outline.r == 0x3B && rig.desk.outline.g == 0x53 && rig.desk.outline.b == 0x7B, "desk.outline parsed");
    expect(rig.desk.pressGlow.r == 255 && rig.desk.pressGlow.g == 212 && rig.desk.pressGlow.b == 74 && rig.desk.pressGlow.a == 140,
           "desk.pressGlow rgba parsed");

    // Layers, expressions, accessories
    expect(rig.layers.size() == 7, "7 base layers");
    expect(rig.expressions.size() == 5, "5 expressions");
    expect(rig.accessories.size() == 2, "2 accessories");
    if (rig.accessories.size() == 2) {
        expect(rig.accessories[0].id == "wings" && rig.accessories[0].zSlot == "behindBackHair", "wings accessory slot");
        expect(rig.accessories[1].id == "crown" && rig.accessories[1].zSlot == "aboveFrontHair", "crown accessory slot");
    }

    // 2. Keycap layout & hand routing
    const chibi::KeycapLayout layout = chibi::buildKeycapLayout(rig.desk.keyboard);
    expect(layout.keys.size() == 44, "44 keycaps built");
    expect(layout.codeToIdx.count("Space") == 1, "Space mapped");
    expect(layout.codeToIdx.count("Enter") == 1, "Enter mapped");
    expect(layout.codeToIdx.count("KeyA") == 1, "KeyA mapped");
    expect(layout.codeToIdx.count("KeyK") == 1, "KeyK mapped");
    expect(layout.codeToIdx.count("Escape") == 1, "Escape mapped");
    expect(layout.codeToIdx.count("Backspace") == 1, "Backspace mapped");
    if (layout.codeToIdx.count("Space")) {
        expect(!layout.keys[static_cast<size_t>(layout.codeToIdx.at("Space"))].isLeftHand, "Space routes to viewer-right arm");
    }
    if (layout.codeToIdx.count("Enter")) {
        expect(layout.keys[static_cast<size_t>(layout.codeToIdx.at("Enter"))].isLeftHand, "Enter routes to viewer-left arm");
    }

    // 3. Exact 2D riveted-shoulder arm-to-keycap solver verification across ALL 44 keycaps + mouse rest
    for (const auto& k : layout.keys) {
        const chibi::Vec2& shoulder = k.isLeftHand ? rig.anchors.leftShoulder : rig.anchors.rightShoulder;
        const chibi::Vec2& handTip = k.isLeftHand ? rig.anchors.leftHandTip : rig.anchors.rightHandTip;
        const double bobY = 0.8;
        const auto tx = chibi::solveArmTransform(shoulder, handTip, k.cx, k.cy, 1.0, bobY);
        // Zero dislocation: shoulder pivot stays strictly riveted inside torso socket!
        expectNear(tx.finalShoulderX, shoulder.x, 1e-6, "zero shoulder X dislocation on keycap " + std::to_string(k.idx));
        expectNear(tx.finalShoulderY, shoulder.y + bobY, 1e-6, "zero shoulder Y dislocation on keycap " + std::to_string(k.idx));
        expectNear(tx.actualHandX, k.cx, 1e-4, "arm lands exact X on keycap " + std::to_string(k.idx));
        expectNear(tx.actualHandY, k.cy + 2.0, 1e-4, "arm lands exact pressed Y on keycap " + std::to_string(k.idx));
        expect(tx.sLen >= 0.62 - 1e-9 && tx.sLen <= 2.15 + 1e-9, "sLen within clamp range");
        expect(tx.sPerp >= 0.84 - 1e-9 && tx.sPerp <= 1.16 + 1e-9, "sPerp within clamp range");
    }
    {
        const double palmX = rig.desk.mouse.cx;
        const double palmY = rig.desk.mouse.cy - 4.0;
        const auto tx = chibi::solveArmTransform(rig.anchors.leftShoulder, rig.anchors.leftHandTip, palmX, palmY, 0.0, 0.0);
        expectNear(tx.finalShoulderX, rig.anchors.leftShoulder.x, 1e-6, "zero shoulder X dislocation on mouse palm");
        expectNear(tx.finalShoulderY, rig.anchors.leftShoulder.y, 1e-6, "zero shoulder Y dislocation on mouse palm");
        expectNear(tx.actualHandX, palmX, 1e-4, "viewer-left arm lands exact on mouse palm X");
        expectNear(tx.actualHandY, palmY, 1e-4, "viewer-left arm lands exact on mouse palm Y");
    }

    // 4. Physics runtime tests
    chibi::ChibiPhysics phys;
    double now = 1000.0;
    phys.init(rig, now, 12345u);
    phys.step(0.016, now);

    // Key press on viewer-left (Enter) reaches keyboard and returns smoothly to mouse
    phys.triggerKeyPress("Enter", "ENTER", now);
    expect(!phys.activeKeyIndices.empty(), "Enter lights up active keycap");
    for (int i = 0; i < 6; ++i) {
        now += 16.0;
        phys.step(0.016, now);
    }
    expect(phys.leftToKb > 0.85, "viewer-left arm reaches keyboard quickly on Enter");
    expect(phys.leftPress01 > 0.85, "viewer-left arm presses down on Enter");
    const auto enterKey = layout.keys[static_cast<size_t>(layout.codeToIdx.at("Enter"))];
    expect(std::abs(phys.lastSolvedLeft.actualHandX - enterKey.cx) < 2.5, "left hand near Enter keycap X");

    // Advance 700ms with no input -> arm glides back to mouse rest
    for (int i = 0; i < 45; ++i) {
        now += 16.0;
        phys.step(0.016, now);
    }
    expect(phys.leftToKb < 0.05, "viewer-left arm glides back to mouse");
    expect(phys.activeKeyIndices.empty(), "active keycaps expire cleanly");

    // Rapid horizontal shake triggers dizzy
    double sx = 500.0;
    for (int flip = 0; flip < 6; ++flip) {
        now += 70.0;
        sx += (flip % 2 == 0) ? 90.0 : -90.0;
        phys.onCursorSample(sx, 0.0, 0.0, false, 0.0, 0.0, true, now);
        phys.step(0.016, now);
    }
    expect(phys.currentExpression == "dizzy", "rapid shake triggers dizzy expression");

    // Let dizzy expire & verify petting triggers happy
    now += 2500.0;
    phys.step(0.016, now);
    expect(phys.currentExpression != "dizzy", "dizzy expires naturally");
    phys.triggerPet(1600.0, now);
    phys.step(0.016, now);
    expect(phys.currentExpression == "happy", "petting triggers happy expression");

    // Verify idle throttling after >= 2s of inactivity (stepping past any 140ms natural blink)
    now += 2500.0;
    phys.step(0.016, now);
    if (phys.currentExpression == "blink") {
        expect(!phys.isIdle(now), "natural blink stays active for 140ms");
        now += 160.0;
        phys.step(0.016, now);
    }
    expect(phys.isIdle(now), "engine enters idle power-saving after >= 2s inactivity");

    // Verify natural blink fires on schedule
    now = phys.nextBlinkAt + 1.0;
    phys.step(0.016, now);
    expect(phys.currentExpression == "blink", "natural blink triggers at nextBlinkAt");

    // 4b. Shocked expression 4 auto-trigger scenarios + priority order
    {
        chibi::ChibiPhysics sp;
        double t = 5000.0;
        sp.init(rig, t, 777u);
        sp.step(0.016, t);

        // Scenario 1A: Fast typing burst (>= 10 keys within 1.5s, released each time)
        for (int i = 0; i < 10; ++i) {
            t += 90.0;
            sp.triggerKeyPress("KeyA", "A", t);
            sp.onKeyRelease("KeyA");
            sp.step(0.016, t);
        }
        expect(sp.currentExpression == "shocked", "fast typing burst (>=10 keys in 1.5s) triggers shocked");
        expect(sp.shockJump.v > 0.0 || sp.shockJump.vel > 0.0, "shockJump elastic bounce activates on shocked");
        t += 1500.0;
        sp.step(0.016, t);
        expect(sp.currentExpression != "shocked", "fast typing shocked expires after ~1.4s");

        // Scenario 1B: Multi-key combo (>= 3 simultaneous keys held)
        t += 200.0;
        sp.triggerKeyPress("ControlLeft", "CTRL", t);
        sp.triggerKeyPress("ShiftLeft", "SHIFT", t + 10.0);
        sp.triggerKeyPress("KeyK", "K", t + 20.0);
        t += 25.0;
        sp.step(0.016, t);
        expect(sp.currentExpression == "shocked", "multi-key combo (>=3 held) triggers shocked");
        sp.onKeyRelease("ControlLeft");
        sp.onKeyRelease("ShiftLeft");
        sp.onKeyRelease("KeyK");
        t += 1600.0;
        sp.step(0.016, t);
        expect(sp.currentExpression != "shocked", "multi-key shocked expires cleanly");

        // Scenario 2: Lift & drag surprise + smooth release recovery
        t += 100.0;
        sp.onDragMotion(32.0, -14.0, 16.0, t);
        sp.step(0.016, t);
        expect(sp.currentExpression == "shocked", "fast drag triggers shocked");
        sp.onDragEnd(t + 32.0);
        t += 500.0;
        sp.step(0.016, t);
        expect(sp.currentExpression != "shocked", "drag shocked recovers smoothly after release");

        // Scenario 3: Rapid mouse click burst (>= 7 clicks within 1.2s)
        for (int i = 0; i < 7; ++i) {
            t += 100.0;
            sp.onMouseButton(true, t);
            sp.onMouseButton(false, t + 20.0);
            sp.step(0.016, t + 20.0);
        }
        expect(sp.currentExpression == "shocked", "rapid click burst (>=7 in 1.2s) triggers shocked");
        t += 1400.0;
        sp.step(0.016, t);
        expect(sp.currentExpression != "shocked", "rapid click shocked expires cleanly");

        // Scenario 4: Idle startle (>= 45s no input, then first key press)
        t += 46000.0;
        sp.step(0.016, t);
        sp.triggerKeyPress("KeyH", "H", t);
        sp.onKeyRelease("KeyH");
        sp.step(0.016, t);
        expect(sp.currentExpression == "shocked", "idle startle (>=45s idle then first key) triggers shocked");

        // Priority: dizzy > shocked > happy
        sp.triggerPet(1600.0, t);
        sp.step(0.016, t);
        expect(sp.currentExpression == "shocked", "shocked takes priority over happy");
        sp.triggerDizzy(1500.0, t);
        sp.step(0.016, t);
        expect(sp.currentExpression == "dizzy", "dizzy takes priority over shocked");

        // Toggle off enableShocked suppresses shocked
        t += 2000.0;
        sp.enableShocked = false;
        sp.triggerShocked(1400.0, t);
        sp.step(0.016, t);
        expect(sp.currentExpression != "shocked", "disabling enableShocked prevents shocked expression");
    }

    // 4c. Config INI round-trip & daily stats rollover
    {
        chibi::ChibiConfig c1;
        c1.hasSavedPos = true;
        c1.posX = 420;
        c1.posY = 310;
        c1.userScale = 1.35;
        c1.mirrorX = true;
        c1.obsBgMode = 1;
        c1.keySoundProfile = 2;
        c1.keySoundVolume = 75;
        c1.showKeyBubble = true;
        c1.showKeyChar = false;
        c1.showMouseHighlight = false;
        c1.alwaysOnTop = true;
        c1.autoHideFullscreen = true;
        c1.clickThrough = true;
        c1.enableShocked = true;
        c1.enableDizzy = false;
        c1.enablePet = true;
        c1.accessories["crown"] = true;
        c1.accessories["wings"] = true;
        c1.statsDate = "2026-12-18";
        c1.todayKeys = 1234;
        c1.todayClicks = 567;

        const std::string ini = chibi::serializeConfigIni(c1);
        chibi::ChibiConfig c2;
        chibi::parseConfigIni(ini, c2);
        expect(c2.hasSavedPos && c2.posX == 420 && c2.posY == 310, "config pos round-trip");
        expectNear(c2.userScale, 1.35, 1e-3, "config userScale round-trip");
        expect(c2.mirrorX && c2.obsBgMode == 1, "config mirror/obs round-trip");
        expect(c2.keySoundProfile == 2 && c2.keySoundVolume == 75, "config keySound round-trip");
        expect(c2.showKeyBubble && !c2.showKeyChar && !c2.showMouseHighlight, "config display flags round-trip");
        expect(c2.alwaysOnTop && c2.autoHideFullscreen && c2.clickThrough, "config window flags round-trip");
        expect(c2.enableShocked && !c2.enableDizzy && c2.enablePet, "config expression flags round-trip");
        expect(c2.accessories["crown"] && c2.accessories["wings"], "config accessories round-trip");
        expect(c2.statsDate == "2026-12-18" && c2.todayKeys == 1234 && c2.todayClicks == 567, "config stats round-trip");

        c2.ensureStatsDate("2026-12-19");
        expect(c2.statsDate == "2026-12-19" && c2.todayKeys == 0 && c2.todayClicks == 0, "daily stats reset on date change");
    }

    // 5. Win32 VK -> DOM code mapping
    expect(chibi::vkToDomCode(0x41, 0x1E, 0).code == "KeyA", "VK_A -> KeyA");
    expect(chibi::vkToDomCode(0x20, 0x39, 0).code == "Space", "VK_SPACE -> Space");
    expect(chibi::vkToDomCode(0x10, 0x2A, 0).code == "ShiftLeft", "Left Shift");
    expect(chibi::vkToDomCode(0x10, 0x36, 0).code == "ShiftRight", "Right Shift");
    expect(chibi::vkToDomCode(0x11, 0x1D, 0x02).code == "ControlRight", "Right Control (E0)");

    // 6. Reject invalid rig format
    chibi::RigSpec badRig;
    std::string badErr;
    expect(!chibi::parseChibiRigJson("{\"format\":\"other\",\"formatVersion\":1}", badRig, badErr),
           "rejects unsupported format");

    if (g_failures > 0) {
        std::cerr << "Total failures: " << g_failures << "\n";
        return 1;
    }
    std::cout << "[PASS] All chibi rig, arm-solver, physics, and VK mapping tests passed ("
              << layout.keys.size() << " keycaps verified).\n";
    return 0;
}
