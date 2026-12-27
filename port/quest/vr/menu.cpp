#include "menu.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
enum Row { VIEW, TURN, HAND, HEIGHT, ANGLE, VIGNETTE, RADAR, GESTURES, SMOOTH, HINTS, CONTROLS, RECENTER, QUIT, CLOSE, ROWS };
static const struct { const char *name, *help; } ROW[ROWS] = {
    {"View", "First person puts you in Snake's place. Big screen plays the original way."}, {"Turning", "How the right stick turns you."}, {"Weapon hand", "The hand that holds the weapon."},
    {"Height", "Raise or lower your eyes, for example when playing seated."}, {"Weapon angle", "Tilt the weapon until it points where your hand points."}, {"Comfort vignette", "Darkens the edges while the stick moves you."},
    {"Radar on wrist", "Off keeps the radar on the floating display."}, {"Gestures", "Crouch for real, punch, hand to ear for the Codec."}, {"Smooth textures", "Off shows the raw PlayStation pixels."}, {"Button hints", "The reminder under the big screen."}, {"Show controls", "What every button and gesture does."},
    {"Recenter", "Face the way Snake faces, from where you stand now."}, {"Quit game", "Anything since the last save is lost."}, {"Back to the game", ""}};
static std::string value(int r, const Settings &s) {
    char b[40]; auto onoff = [](bool v) { return std::string(v ? "On" : "Off"); };
    switch (r) { case VIEW: return s.bigScreen ? "Big screen" : "First person"; case TURN: if (!s.snapTurn) return "Smooth"; snprintf(b, sizeof b, "Snap %.0f deg", s.snapDegrees); return b;
    case HAND: return s.leftHanded ? "Left" : "Right"; case HEIGHT: snprintf(b, sizeof b, "%+.0f cm", s.heightOffset * 100); return b; case ANGLE: snprintf(b, sizeof b, "%+.0f deg", s.weaponPitch); return b;
    case VIGNETTE: return onoff(s.vignette); case RADAR: return onoff(s.wristRadar); case GESTURES: return onoff(s.gestures); case SMOOTH: return onoff(s.smoothTextures); case HINTS: return onoff(s.buttonHints); } return ""; }
static void change(int r, int d, Settings &s) {
    switch (r) { case VIEW: s.bigScreen = !s.bigScreen; break;
    case TURN: { static const float deg[4] = {0, 30, 45, 90}; int i = 0; if (s.snapTurn) for (int k = 1; k < 4; k++) if (s.snapDegrees == deg[k]) i = k; i = (i + d + 4) % 4; s.snapTurn = i > 0; if (i) s.snapDegrees = deg[i]; break; }
    case HAND: s.leftHanded = !s.leftHanded; break; case HEIGHT: s.heightOffset = clampf(s.heightOffset + d * 0.05f, -0.5f, 0.8f); break; case ANGLE: s.weaponPitch = clampf(s.weaponPitch + d * 2.f, -40, 40); break;
    case VIGNETTE: s.vignette = !s.vignette; break; case RADAR: s.wristRadar = !s.wristRadar; break; case GESTURES: s.gestures = !s.gestures; break; case SMOOTH: s.smoothTextures = !s.smoothTextures; break; case HINTS: s.buttonHints = !s.buttonHints; break; } }
bool Menu::update(const Tracked &t, Settings &s, double now) {
    if (t.menu && !held) { pressed = now; ate = false; }
    if (t.menu && !ate && !open && now - pressed > 0.6) { open = ate = dirty = true; row = 0; select = back = true; }
    if (!open) help = false;
    if (!t.menu && held && !ate) { if (open) open = false; else tapFrames = 1; }
    held = t.menu; if (!open) return false;
    if (help) { bool any = t.primary[0] || t.primary[1] || t.secondary[0] || t.secondary[1] || t.trigger[0] > 0.6f || t.trigger[1] > 0.6f; if (any && !select) { help = false; dirty = true; } select = back = any; return false; }
    bool changed = false; float y = 0, x = 0; for (int i = 0; i < 2; i++) { if (std::fabs(t.stickY[i]) > std::fabs(y)) y = t.stickY[i]; if (std::fabs(t.stickX[i]) > std::fabs(x)) x = t.stickX[i]; }
    bool sel = t.primary[0] || t.primary[1] || t.trigger[0] > 0.6f || t.trigger[1] > 0.6f, bk = t.secondary[0] || t.secondary[1];
    if (std::fabs(y) < 0.4f && std::fabs(x) < 0.4f) repeat = 0;
    else if (now >= repeat) { repeat = now + (repeat == 0 ? 0.35 : 0.13);
        if (std::fabs(y) > std::fabs(x)) { row = (row + (y < 0 ? 1 : ROWS - 1)) % ROWS; repeat = now + 0.2; dirty = true; }
        else if (row < CONTROLS) { change(row, x > 0 ? 1 : -1, s); changed = dirty = true; if (row != HEIGHT && row != ANGLE) repeat = now + 0.4; } }
    if (sel && !select) { dirty = true; if (row == CONTROLS) help = true; else if (row == RECENTER) { if (onRecenter) onRecenter(); open = false; } else if (row == QUIT) { if (onQuit) onQuit(); } else if (row == CLOSE) open = false; else { change(row, 1, s); changed = true; } }
    if (bk && !back) open = false;
    select = sel; back = bk; return changed; }
bool Menu::menuTap() { if (!tapFrames) return false; if (++tapFrames > 12) tapFrames = 0; return true; }      /* long enough for the game to see it */
void Menu::draw(TextPanel &p, const Settings &s) {
    dirty = false; p.begin(0.015f, 0.05f, 0.045f, 0.94f); const uint32_t dim = 0x5F9E90, lit = 0xE6FFF6, mark = 0x3FE0B0; p.box(0, 0, (float)p.w, 5, mark, 1);
    if (help) { static const char *L[][2] = {{"Left stick", "Walk where you look"}, {"Right stick", "Turn"}, {"Finger on trigger", "Raise the pistol, laser on"}, {"Pull trigger", "Shoot, throw, place, grab"}, {"A", "Action: punch, knock, climb"}, {"B", "Crouch / crawl (or really crouch)"}, {"X", "Draw or put away the weapon"}, {"Y or hand to ear", "Codec"}, {"Hold right grip", "Weapons: pick with right stick"}, {"Hold left grip", "Items: pick with left stick"}, {"Stick clicks", "Quick-change item / weapon"}, {"Punch for real", "Punch, when unarmed"}, {"Throw for real", "Grenades: hold trigger, let go"}, {"Scopes, launchers", "Big screen: aim with your hand"}, {"Menu: tap / hold", "Pause / this panel"}};
        p.text(40, 24, 46, lit, "Controls in first person"); int n = sizeof L / sizeof *L; for (int i = 0; i < n; i++) { p.text(48, 88 + i * 46.f, 36, mark, L[i][0]); p.text(480, 88 + i * 46.f, 36, 0xC8EFE4, L[i][1]); } p.text(48, p.h - 44.f, 28, dim, s.leftHanded ? "Left-handed: swap left and right above.   A or B: back" : "A or B: back"); p.end(); return; }
    p.text(40, 28, 50, lit, "Options"); p.text(p.w - 360.f, 38, 30, dim, "game is paused");
    for (int r = 0; r < ROWS; r++) { float y = 94 + r * 43.f + (r >= CONTROLS ? 14 : 0); if (r == row) p.box(28, y - 2, p.w - 56.f, 42, mark, 0.22f); p.text(48, y, 38, r == row ? lit : 0xA8D8CB, ROW[r].name); std::string v = value(r, s); if (!v.empty()) { if (r == row) v = "< " + v + " >"; p.text(p.w - 50 - p.width(38, v), y, 38, r == row ? lit : dim, v); } }
    p.text(48, p.h - 74.f, 30, mark, ROW[row].help); p.text(48, p.h - 38.f, 26, dim, "Stick: move and change    A or trigger: choose    B: close"); p.end(); }
#define FIELDS(X) X(bigScreen) X(snapTurn) X(snapDegrees) X(turnSpeed) X(leftHanded) X(heightOffset) X(weaponPitch) X(vignette) X(wristRadar) X(gestures) X(smoothTextures) X(buttonHints)
bool loadSettings(Settings &s, const std::string &file) {
    FILE *f = fopen(file.c_str(), "r"); if (!f) return false;
    char line[200]; while (fgets(line, sizeof line, f)) { char *e = strchr(line, '='); if (!e) continue; *e = 0; float v = strtof(e + 1, nullptr); if (!(v > -1000 && v < 1000)) continue;
#define X(n) if (!strcmp(line, #n)) s.n = (decltype(s.n))v;
        FIELDS(X)
#undef X
    }
    fclose(f); s.snapDegrees = clampf(s.snapDegrees, 5, 180); s.turnSpeed = clampf(s.turnSpeed, 20, 400); s.heightOffset = clampf(s.heightOffset, -0.5f, 0.8f); s.weaponPitch = clampf(s.weaponPitch, -40, 40); return true; }
void saveSettings(const Settings &s, const std::string &file) {
    std::string tmp = file + ".new"; FILE *f = fopen(tmp.c_str(), "w"); if (!f) return;
#define X(n) fprintf(f, #n "=%g\n", (double)s.n);
    FIELDS(X)
#undef X
    if (!fclose(f)) rename(tmp.c_str(), file.c_str()); }
