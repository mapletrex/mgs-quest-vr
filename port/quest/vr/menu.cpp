#include "menu.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
enum Row { VIEW, TURN, MODE, WALK, SPEED, HAND, RELOAD, GEAR, LASER, SCOPES, RIDES, CONTACTS, HEIGHT, ANGLE, GRIP, ARMS, BODY, LABELS, PROMPTS, VIGNETTE, RADAR, GESTURES, SMOOTH, PORT, CONTROLS, PRACTICE, UNSTICK, REPORT, RECENTER, QUIT, CLOSE, ROWS };
static const struct { const char *name, *help; } ROW[ROWS] = {
    {"View", "First person puts you in Snake's place. Big screen plays the original way."}, {"Turning", "How the right stick turns you."}, {"Walking", "Direct moves you at once. Original lets the old game run him, slower to react."}, {"Walk toward", "Where pushing the stick forward takes you."}, {"Walking speed", "100% is as fast as Snake runs."}, {"Weapon hand", "The hand that holds the weapon."}, {"Reloading", "By hand: magazine out, a new one from your hip, in. Or he does it for you."}, {"Gear on body", "Pistol at your hip, rifle on your back, grenades and items on your chest."}, {"Pistol laser", "On whenever the pistol is in your hand, or only with a finger on the trigger."}, {"Rifle scope, Stinger", "On the weapon: hold the scope to your eye. Or aim on the big screen."}, {"Special scenes", "Rope, jeep, torture, last fight: from Snake's eyes, or on the big screen."}, {"Codec contacts", "Every frequency there is, or only those Snake has talked to so far."},
    {"Height", "Raise or lower your eyes, for example when playing seated."}, {"Weapon angle", "Tilt the weapon until it points where your hand points."}, {"Empty hand angle", "Tilt your empty hands until they match your own."}, {"Hand height", "Raise or lower your hands and arms."}, {"Show body", "Your chest and legs when you look down. Your arms are always there."}, {"Button labels", "What each button does, beside the controllers."}, {"Prompts", "Tells you what you can do where you stand."}, {"Comfort vignette", "Darkens the edges while the stick moves you."},
    {"Radar on wrist", "Off keeps the radar on the floating display."}, {"Gestures", "Crouch for real, punch, hand to ear for the Codec."}, {"Smooth textures", "Off shows the raw PlayStation pixels."}, {"Controller port", "Where the game thinks your controller is plugged in. One fight cares."}, {"Show controls", "What every button and gesture does."}, {"Practice again", "Starts the short walkthrough from the beginning."}, {"Unstick me", "Stuck or lost? Goes back to where you stood a few seconds ago."},
    {"Problem report", "What the game noticed going wrong lately."}, {"Recenter", "Face the way Snake faces, from where you stand now."}, {"Quit game", "Anything since the last save is lost."}, {"Back to the game", ""}};
static std::string value(int r, const Settings &s) {
    char b[40]; auto onoff = [](bool v) { return std::string(v ? "On" : "Off"); };
    switch (r) { case VIEW: return s.bigScreen ? "Big screen" : "First person"; case TURN: if (!s.snapTurn) return "Smooth"; snprintf(b, sizeof b, "Snap %.0f deg", s.snapDegrees); return b;
    case MODE: return s.originalWalk ? "Original" : "Direct"; case WALK: return s.moveByHand ? "Your hand" : "Your eyes"; case SPEED: snprintf(b, sizeof b, "%.0f%%", s.speed * 100); return b; case GRIP: snprintf(b, sizeof b, "%+.0f deg", s.handPitch); return b; case ARMS: snprintf(b, sizeof b, "%+.0f cm", s.handLift * 100); return b; case BODY: return onoff(s.showBody); case LABELS: return s.labels == 2 ? "Always" : s.labels ? "When I look" : "Off"; case PROMPTS: return onoff(s.prompts);
    case HAND: return s.leftHanded ? "Left" : "Right"; case HEIGHT: snprintf(b, sizeof b, "%+.0f cm", s.heightOffset * 100); return b; case ANGLE: snprintf(b, sizeof b, "%+.0f deg", s.weaponPitch); return b;
    case VIGNETTE: return onoff(s.vignette); case RADAR: return onoff(s.wristRadar); case RELOAD: return s.reloadByHand ? "By hand" : "Automatic"; case GEAR: return onoff(s.bodyGear); case LASER: return s.laserAlways ? "Always on" : "When aiming"; case CONTACTS: return s.allContacts ? "All of them" : "As you meet them"; case SCOPES: return s.scopeByHand ? "On the weapon" : "Big screen"; case RIDES: return s.rideInside ? "First person" : "Big screen"; case GESTURES: return onoff(s.gestures); case SMOOTH: return onoff(s.smoothTextures); case PORT: return s.secondPort ? "2" : "1"; } return ""; }
static void change(int r, int d, Settings &s) {
    switch (r) { case VIEW: s.bigScreen = !s.bigScreen; break;
    case TURN: { static const float deg[4] = {0, 30, 45, 90}; int i = 0; if (s.snapTurn) for (int k = 1; k < 4; k++) if (s.snapDegrees == deg[k]) i = k; i = (i + d + 4) % 4; s.snapTurn = i > 0; if (i) s.snapDegrees = deg[i]; break; }
    case HAND: s.leftHanded = !s.leftHanded; break; case HEIGHT: s.heightOffset = clampf(s.heightOffset + d * 0.05f, -0.5f, 0.8f); break; case ANGLE: s.weaponPitch = clampf(s.weaponPitch + d * 2.f, -40, 40); break;
    case VIGNETTE: s.vignette = !s.vignette; break; case RADAR: s.wristRadar = !s.wristRadar; break; case RELOAD: s.reloadByHand = !s.reloadByHand; break; case GEAR: s.bodyGear = !s.bodyGear; break; case LASER: s.laserAlways = !s.laserAlways; break; case CONTACTS: s.allContacts = !s.allContacts; break; case SCOPES: s.scopeByHand = !s.scopeByHand; break; case RIDES: s.rideInside = !s.rideInside; break; case GESTURES: s.gestures = !s.gestures; break; case SMOOTH: s.smoothTextures = !s.smoothTextures; break; case PORT: s.secondPort = !s.secondPort; break; case MODE: s.originalWalk = !s.originalWalk; break; case WALK: s.moveByHand = !s.moveByHand; break; case SPEED: s.speed = clampf(s.speed + d * 0.1f, 0.6f, 1.3f); break; case GRIP: s.handPitch = clampf(s.handPitch + d * 2.f, -60, 60); break; case ARMS: s.handLift = clampf(s.handLift + d * 0.02f, -0.3f, 0.3f); break; case BODY: s.showBody = !s.showBody; break; case LABELS: s.labels = (s.labels + d + 3) % 3; break; case PROMPTS: s.prompts = !s.prompts; break; } }
bool Menu::update(const Tracked &t, Settings &s, double now) {
    if (t.menu && !held) { pressed = now; ate = false; }
    if (t.menu && !ate && !open && now - pressed > 0.6) { open = ate = dirty = true; row = 0; select = back = true; }
    if (!open) help = telling = false;
    if (!t.menu && held && !ate) { if (open) open = false; else tapFrames = 1; }
    held = t.menu; if (!open) return false;
    if (help) { bool any = t.primary[0] || t.primary[1] || t.secondary[0] || t.secondary[1] || t.trigger[0] > 0.6f || t.trigger[1] > 0.6f; if (any && !select) { help = telling = false; dirty = true; } select = back = any; return false; }
    bool changed = false; float y = 0, x = 0; for (int i = 0; i < 2; i++) { if (std::fabs(t.stickY[i]) > std::fabs(y)) y = t.stickY[i]; if (std::fabs(t.stickX[i]) > std::fabs(x)) x = t.stickX[i]; }
    bool sel = t.primary[0] || t.primary[1] || t.trigger[0] > 0.6f || t.trigger[1] > 0.6f, bk = t.secondary[0] || t.secondary[1];
    if (std::fabs(y) < 0.4f && std::fabs(x) < 0.4f) repeat = 0;
    else if (now >= repeat) { repeat = now + (repeat == 0 ? 0.35 : 0.13);
        if (std::fabs(y) > std::fabs(x)) { row = (row + (y < 0 ? 1 : ROWS - 1)) % ROWS; repeat = now + 0.2; dirty = true; }
        else if (row < CONTROLS) { change(row, x > 0 ? 1 : -1, s); changed = dirty = true; if (row != HEIGHT && row != ANGLE && row != GRIP && row != ARMS && row != SPEED) repeat = now + 0.4; } }
    if (sel && !select) { dirty = true; if (row == CONTROLS) help = true; else if (row == REPORT) { help = telling = true; told = report ? report() : ""; } else if (row == PRACTICE) { s.lesson = 0; s.tips = 0; s.prompts = true; changed = true; if (onPractice) onPractice(); open = false; } else if (row == UNSTICK) { if (onUnstick) onUnstick(); open = false; } else if (row == RECENTER) { if (onRecenter) onRecenter(); open = false; } else if (row == QUIT) { if (onQuit) onQuit(); } else if (row == CLOSE) open = false; else { change(row, 1, s); changed = true; } }
    if (bk && !back) open = false;
    select = sel; back = bk; return changed; }
bool Menu::menuTap() { if (!tapFrames) return false; if (++tapFrames > 12) tapFrames = 0; return true; }      /* long enough for the game to see it */
void Menu::draw(TextPanel &p, const Settings &s) {
    dirty = false; p.begin(0.015f, 0.05f, 0.045f, 0.94f); const uint32_t dim = 0x5F9E90, lit = 0xE6FFF6, mark = 0x3FE0B0; p.box(0, 0, (float)p.w, 5, mark, 1);
    if (help && telling) { p.text(40, 24, 46, lit, "Problem report"); float y = 86; std::string m = told.empty() ? "Nothing unusual so far." : told; for (size_t k = 0; k < m.size() && y < p.h - 70;) { size_t e = m.find('\n', k); if (e == std::string::npos) e = m.size(); size_t c = std::min(e, k + 88); p.text(36, y, 25, 0xC8EFE4, m.substr(k, c - k)); y += c < e ? 27 : 33; k = c < e ? c : e + 1; } p.text(48, p.h - 44.f, 28, dim, "A or B: back"); p.end(); return; }
    if (help) { const char *A = s.leftHanded ? "X" : "A", *B = s.leftHanded ? "Y" : "B", *X = s.leftHanded ? "A" : "X", *Y = s.leftHanded ? "B" : "Y"; const std::string gun = s.leftHanded ? "Left" : "Right", off = s.leftHanded ? "Right" : "Left";
        const std::string L[][2] = {{off + " stick", "Walk; all the way is a run"}, {gun + " stick", "Turn; down or click: crouch; up: stand"}, {gun + " trigger", "Shoot, throw, place, punch"}, {"Finger on trigger", "Raise the pistol"}, {A, "Use, climb, knock, set off charges"}, {std::string(B) + " tap / hold", "Weapons: pick / put away"}, {std::string(Y) + " tap / hold", "Items: pick / take off"}, {X, "Codec; or hand to ear and trigger"}, {"Either grip", "Grab a guard; again: choke"}, {"Your body", "Crouch, lie down, lean, step"}, {"Your fists", "Punch, rap on walls, tap panels"}, {"Grip at your hip", "Draw, put away; shoulder: rifle"}, {"Grip at your chest", "Grenades; other hand: items"}, {"Reload", "Grip the magazine, pull, new one, in"}, {"Your arm", "Throw: hold trigger, swing, let go"}, {"Rifle scope", "To your eye, other hand on the barrel"}, {"Menu tap / hold", "Pause / this panel"}};
        p.text(40, 24, 46, lit, "Controls in first person"); int n = sizeof L / sizeof *L; for (int i = 0; i < n; i++) { p.text(48, 86 + i * 45.f, 35, mark, L[i][0]); p.text(480, 86 + i * 45.f, 35, 0xC8EFE4, L[i][1]); } p.text(48, p.h - 44.f, 28, dim, "A or B: back"); p.end(); return; }
    p.text(40, 28, 50, lit, "Options"); p.text(p.w - 360.f, 38, 30, dim, "game is paused");
    for (int r = 0; r < ROWS; r++) { float y = 80 + r * 25.f + (r >= CONTROLS ? 8 : 0); if (r == row) p.box(28, y - 1, p.w - 56.f, 27, mark, 0.22f); p.text(48, y, 25, r == row ? lit : 0xA8D8CB, ROW[r].name); std::string v = value(r, s); if (!v.empty()) { if (r == row) v = "< " + v + " >"; p.text(p.w - 50 - p.width(25, v), y, 25, r == row ? lit : dim, v); } }
    p.text(48, p.h - 74.f, 30, mark, ROW[row].help); p.text(48, p.h - 38.f, 26, dim, "Stick: move and change    A or trigger: choose    B: close"); p.end(); }
#define FIELDS(X) X(bigScreen) X(snapTurn) X(snapDegrees) X(turnSpeed) X(leftHanded) X(heightOffset) X(weaponPitch) X(vignette) X(wristRadar) X(gestures) X(smoothTextures) X(labels) X(reloadByHand) X(bodyGear) X(rideInside) X(scopeByHand) X(laserAlways) X(allContacts) X(tips) X(prompts) X(showBody) X(lesson) X(handPitch) X(handLift) X(speed) X(moveByHand) X(originalWalk) X(revision)
bool loadSettings(Settings &s, const std::string &file) {
    FILE *f = fopen(file.c_str(), "r"); if (!f) return false;
    s.revision = 0; char line[200]; while (fgets(line, sizeof line, f)) { char *e = strchr(line, '='); if (!e) continue; *e = 0; float v = strtof(e + 1, nullptr); if (!(v > -1000 && v < 1000)) continue;
#define X(n) if (!strcmp(line, #n)) s.n = (decltype(s.n))v;
        FIELDS(X)
#undef X
    }
    /* Up to version 0.6 the game itself was broken; whatever was turned to cope with that starts fresh. */
    if (s.revision < 7) { Settings n; s.vignette = n.vignette; s.originalWalk = n.originalWalk; s.bigScreen = n.bigScreen; s.heightOffset = n.heightOffset; s.handLift = n.handLift; s.speed = n.speed; s.lesson = 0; s.revision = n.revision; }
    fclose(f); s.snapDegrees = clampf(s.snapDegrees, 5, 180); s.turnSpeed = clampf(s.turnSpeed, 20, 400); s.heightOffset = clampf(s.heightOffset, -0.5f, 0.8f); s.weaponPitch = clampf(s.weaponPitch, -40, 40); s.handPitch = clampf(s.handPitch, -60, 60); s.handLift = clampf(s.handLift, -0.3f, 0.3f); s.speed = s.speed > 0 ? clampf(s.speed, 0.6f, 1.3f) : 1; s.labels = std::max(0, std::min(2, s.labels)); s.lesson = std::max(0, s.lesson); return true; }
void saveSettings(const Settings &s, const std::string &file) {
    std::string tmp = file + ".new"; FILE *f = fopen(tmp.c_str(), "w"); if (!f) return;
#define X(n) fprintf(f, #n "=%g\n", (double)s.n);
    FIELDS(X)
#undef X
    if (!fclose(f)) rename(tmp.c_str(), file.c_str()); }
