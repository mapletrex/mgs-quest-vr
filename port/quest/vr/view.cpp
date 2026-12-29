#include "view.h"
static V3 flatten(V3 v) { return {v.x, 0, v.z}; }
static Quat fromAxes(V3 x, V3 y, V3 z) { float w = std::sqrt(std::max(0.f, 1 + x.x + y.y + z.z)) / 2; if (w > 0.05f) return {(y.z - z.y) / (4 * w), (z.x - x.z) / (4 * w), (x.y - y.x) / (4 * w), w};
    if (x.x >= y.y && x.x >= z.z) { float s = std::sqrt(1 + x.x - y.y - z.z) * 2; return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; } if (y.y >= z.z) { float s = std::sqrt(1 + y.y - x.x - z.z) * 2; return {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; } float s = std::sqrt(1 + z.z - x.x - y.y) * 2; return {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
/* The radar sits on the back of the forearm like a watch, just above the wrist. */
static Pose watchPose(const RigFrame &f, const Body &b, int h, float thick) {
    V3 arm = normalize(b.elbow[h] - b.wrist[h]), back = V3{f.bone[h].m[0], f.bone[h].m[4], f.bone[h].m[8]} * (h ? -1.f : 1.f); back = normalize(back - arm * dot(back, arm)); V3 x = arm * (h ? 1.f : -1.f);
    Pose w{fromAxes(x, cross(back, x), back), (b.wrist[h] + arm * 62 + back * (thick * 1.3f + 8)) * 0.001f}; return inverse(f.worldFromStage) * w; }
/* In the corner of your eye, moving with your head as if it were painted on a visor: far enough in for both eyes to see all of it, and at the distance of the
 * rest of the display. */
static Pose visorPose(const Pose &head, bool left) {
    const float side = (left ? -1 : 1) * 0.50f, up = 0.32f; V3 d{std::sin(side) * std::cos(up), std::sin(up), -std::cos(side) * std::cos(up)}, z = d * -1, x = normalize(cross(V3{0, 1, 0}, z)); return head * Pose{fromAxes(x, cross(z, x), z), d * 1.5f}; }
static Pose levelPose(const Pose &head, float distance, float drop) {      /* upright, in front of you, facing you */
    float a = headingOf(rotate(head.q, {0, 0, -1})); V3 d{std::sin(a), 0, std::cos(a)}; return {yawQuat(a + 3.14159265f), head.p + d * distance + V3{0, -drop, 0}}; }
void Viewer::initText() { for (auto &l : label) l.init(640, 352); prompt.init(1200, 176);
    static const char *const word[8] = {"A", "B", "X", "Y", "Stick", "Trigger", "Grip", "Menu"}; tags.init(1024, 640); tags.begin(0, 0, 0, 0);      /* four across: plain on top, pressed below */
    for (int i = 0; i < 17; i++) { bool on = i > 7 && i < 16; std::string s = i == 16 ? "Meta" : word[i & 7]; float size = s.size() == 1 ? 96.f : 60.f, w = tags.width(size, s) + 44, x = (i & 3) * 256 + 128, y = (i >> 2) * 128 + 64; tags.box(x - w / 2, y - 52, w, 104, on ? 0xFFC44D : 0xF4FFFB, 1); tags.box(x - w / 2 + 6, y - 46, w - 12, 92, on ? 0x3A2600 : 0x062A22, 1); tags.text(x - tags.width(size, s) / 2, y - size / 2, size, on ? 0xFFE3A1 : 0xFFFFFF, s); }
    tags.end(); textReady = true; }
/* A button chip and what it does. */
static float chip(TextPanel &p, float x, float y, float size, const Hint &h) {
    bool letter = h.key.size() == 1; float w = p.width(size, h.key) + size * (letter ? 0.55f : 0.5f); p.box(x, y - 2, w, size + 6, h.hot ? 0xFFC44D : 0x3FE0B0, 1); p.text(x + (w - p.width(size, h.key)) / 2, y + 1, size, 0x04110E, h.key); return x + w + size * 0.4f; }
void Viewer::paint() {
    for (int h = 0; h < 2; h++) if (guide.hand[h] != labelText[h]) { labelText[h] = guide.hand[h]; TextPanel &p = label[h]; p.begin(0, 0, 0, 0); float y = 6; for (auto &l : labelText[h]) { size_t n = l.text.size(); float size = 38; float key = p.width(size, l.key) + size * 0.95f; if (key + n * size * 0.5f > p.w - 14) size = std::max(24.f, size * (p.w - 14) / (key + n * size * 0.5f)); p.box(0, y - 4, (float)p.w, 50, 0x04110E, 0.72f); float x = chip(p, 6, y, size, l); p.text(x, y + 1, size, l.hot ? 0xFFE9BD : 0xE6FFF6, l.text); y += 56; } p.end(); }
    if (!(guide.prompt == promptText) || guide.title != titleText) { if (!guide.prompt.text.empty()) { promptText = guide.prompt; titleText = guide.title; TextPanel &p = prompt; p.begin(0, 0, 0, 0); float size = 58, key = p.width(size, promptText.key) + size * 0.95f, full = key + p.width(size, promptText.text); if (full > p.w - 60) { size *= (p.w - 60) / full; full = p.w - 60.f; }
            float x = (p.w - full) / 2, y = titleText.empty() ? 56.f : 84.f; float top = titleText.empty() ? y - 16 : 10; p.box(x - 24, top, full + 48, y + size + 20 - top, 0x04110E, 0.8f); if (!titleText.empty()) p.text((p.w - p.width(34, titleText)) / 2, 16, 34, 0x7FD9C0, titleText); x = chip(p, x, y, size, promptText); p.text(x, y + 1, size, 0xF2FFFA, promptText.text); p.end(); } } }
Pose Viewer::besideHand(int h) const {                          /* above the hand, turned to face you */
    V3 eye = t.head.p, side = rotate(t.head.q, {h ? 1.f : -1.f, 0, 0}); side.y = 0; side = normalize(side); V3 at = t.grip[h].p + side * (f.firstPerson ? 0.075f : 0.16f) + V3{0, 0.115f + (f.firstPerson ? f.handShift[h] : 0.01f), 0}, to = normalize(eye - at); float a = headingOf(to), up = std::asin(clampf(to.y, -1, 1)); return {yawQuat(a) * Quat{std::sin(-up / 2), 0, 0, std::cos(-up / 2)}, at}; }
/* Through the rifle's scope: the same world once more, from the front of the scope, magnified as far as the game zooms. Its own barrel and your hands stay out of it. */
void Viewer::lens() {
    const int N = 1024; if (!lensTex) { glGenTextures(1, &lensTex); glBindTexture(GL_TEXTURE_2D, lensTex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, N, N); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenRenderbuffers(1, &lensDepth); glBindRenderbuffer(GL_RENDERBUFFER, lensDepth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, N, N); glGenFramebuffers(1, &lensFbo); glBindFramebuffer(GL_FRAMEBUFFER, lensFbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lensTex, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, lensDepth); }
    const float *b = f.bone[rig->main()].m; auto on = [&](float y, float z) { return V3{b[1] * y + b[2] * z + b[3], b[5] * y + b[6] * z + b[7], b[9] * y + b[10] * z + b[11]} * 0.001f; }; V3 back = on(74, 137), front = on(-276, 137), at = world->headBlocked(back, front) ? back : front;
    V3 d{std::sin(f.sightYaw) * std::cos(f.sightPitch), std::sin(f.sightPitch), std::cos(f.sightYaw) * std::cos(f.sightPitch)}, z = d * -1, up = normalize(V3{b[2], b[6], b[10]}), x = normalize(cross(up, z)), y = cross(z, x); float half = std::atan(108.f / std::max(f.sightZoom, 200.f));
    glBindFramebuffer(GL_FRAMEBUFFER, lensFbo); glViewport(0, 0, N, N); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    world->draw({toMat(inverse(Pose{fromAxes(x, y, z), at})), projection({-half, half, half, -half}, 0.05f, 150)}, world->bright, true); const GLenum gone = GL_DEPTH_ATTACHMENT; glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &gone); }
/* A guard has just seen you: the colours drain from all but him, the edges close in as his time runs out, and an arc shows where he is while you are not looking. */
void Viewer::moment(float dt) {
    const bool on = f.stretched && f.moment > 0; drained += ((on ? 0.92f : 0.f) - drained) * clampf(dt / (on ? 0.05f : 0.22f), 0, 1); if (drained < 0.004f && !on) drained = 0; world->drain = drained;
    pulse = std::max(0.f, pulse - dt * 2.6f); if (on && pulse <= 0) pulse = 1; const Quat back = inverse(Pose{f.worldFromStage.q * t.head.q, {}}).q; const V3 eye = f.worldFromStage * t.head.p;
    for (int i = 0; i < 4; i++) { float want = 0; if (on && i < f.spotters && !f.spotter[i].down) { const float *a = f.spotter[i].at; V3 d = rotate(back, V3{a[0] * 0.001f, a[1] * 0.001f, a[2] * 0.001f} - eye); float side = std::atan2(d.x, -d.z), up = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)), s = std::fabs(side);
            cue[i].x = side; cue[i].y = up * clampf((2.0f - s) / 0.8f, 0, 1); want = clampf((std::max(s, std::fabs(up)) - 0.42f) / 0.16f, 0, 1); }
        cue[i].a += (want - cue[i].a) * clampf(dt / 0.06f, 0, 1); } }
void Viewer::begin(double now, const Tracked &tracked) {
    float dt = last > 0 ? clampf(float(now - last), 0, 0.1f) : 0; last = now; t = tracked; f = rig->frame(now); haveScreen = gpu->latestScreen(screen); haveHud = gpu->latestHud(hud); world->smooth = rig->settings.smoothTextures;
    V3 head = f.worldFromStage * t.head.p, fwd = rotate(f.worldFromStage.q * t.head.q, {0, 0, -1}); BodyDrive body; body.on = f.firstPerson && f.ride != RIDE_ROPE && f.ride != RIDE_JEEP && f.ride != RIDE_TABLE; body.showBody = world->showBody; body.head = head; body.headYaw = f.headYaw; body.travel = f.travel; body.chestKnown = true; body.chest = f.chest; body.main = rig->main(); body.prop = f.prop; body.model = f.model; for (int i = 0; i < 2; i++) { body.valid[i] = f.boneValid[i]; body.bone[i] = f.bone[i]; body.curl[i] = f.curl[i]; body.thumb[i] = f.thumb[i]; body.asDrawn[i] = f.asDrawn[i]; }
    world->laser = f.laser; haveWorld = world->begin(now, f.heldValid ? f.held : nullptr, head, fwd, body);
    bool first = firstPerson(); if (first != wasFirst) { change = 1; placed = false; wasFirst = first; }
    lensNear = 0; if (first && f.sight == SCOPE_RIFLE) { lens(); const float *b = f.bone[rig->main()].m; V3 at = V3{b[1] * 76 + b[2] * 137 + b[3], b[5] * 76 + b[6] * 137 + b[7], b[9] * 76 + b[10] * 137 + b[11]} * 0.001f, back = normalize(V3{b[1], b[5], b[9]}), up = normalize(V3{b[2], b[6], b[10]}), to = head - at; float d = length(to);
        float close = clampf((0.36f - d) / 0.14f, 0, 1) * clampf((dot(to, back) / std::max(d, 0.01f) - 0.70f) / 0.2f, 0, 1); lensNear = close * close * (3 - 2 * close); lensAt = {fromAxes(cross(up, back), up, back), at}; }
    slowness += ((f.slow ? 1.f : 0.f) - slowness) * clampf(dt / 0.09f, 0, 1); moment(dt);
    change = std::max(0.f, change - dt / 0.35f);                            /* short dip to black when switching views */
    if (!placed && t.headValid) { theatre = levelPose(t.head, 3.2f, 0.05f); panel = levelPose(t.head, 1.6f, 0.12f); placed = true; }
    /* Binoculars and camera sit on your eyes: their picture moves with your head. */
    if (f.glasses && t.headValid) { Pose at = t.head * Pose{{}, {0, 0, -2.4f}}; glassFor = std::min(1.f, glassFor + dt / 0.25f); float k = clampf(dt * 14, 0, 1); Quat q = at.q; float d = q.x * theatre.q.x + q.y * theatre.q.y + q.z * theatre.q.z + q.w * theatre.q.w; if (d < 0) q = {-q.x, -q.y, -q.z, -q.w}; Quat m{theatre.q.x + (q.x - theatre.q.x) * k, theatre.q.y + (q.y - theatre.q.y) * k, theatre.q.z + (q.z - theatre.q.z) * k, theatre.q.w + (q.w - theatre.q.w) * k}; float l = 1 / std::sqrt(m.x * m.x + m.y * m.y + m.z * m.z + m.w * m.w); theatre.q = {m.x * l, m.y * l, m.z * l, m.w * l}; theatre.p = t.head.p + rotate(theatre.q, {0, 0, -2.4f}); }
    else if (glassFor > 0) { glassFor = 0; placed = false; if (t.headValid) { theatre = levelPose(t.head, 3.2f, 0.05f); placed = true; } }
    if (front && !menuShown && t.headValid) menuAt = levelPose(t.head, 1.15f, 0.1f);
    menuShown = front != nullptr;
    /* The status panel drifts back in front of you only when you have clearly looked away from it. */
    Pose want = levelPose(t.head, 1.6f, 0.12f); float off = std::acos(clampf(dot(normalize(flatten(panel.p - t.head.p)), normalize(flatten(want.p - t.head.p))), -1, 1));
    if (off > 0.45f) following = true;
    if (off < 0.05f) following = false;
    if (following) { V3 dir = normalize(lerp(flatten(panel.p - t.head.p), flatten(want.p - t.head.p), clampf(dt * 5, 0, 1))); float a = std::atan2(dir.x, dir.z); panel = {yawQuat(a + 3.14159265f), t.head.p + dir * 1.6f + V3{0, -0.12f, 0}}; }
    else { V3 dir = normalize(flatten(panel.p - t.head.p)); V3 p = t.head.p + dir * 1.6f + V3{0, -0.12f, 0}; panel.p = lerp(panel.p, p, clampf(dt * 8, 0, 1)); }
    if (textReady) { guide.update(f, t, rig->settings, optionsOpen, prompts && gameRunning && first, now); paint(); V3 look = rotate(t.head.q, {0, 0, -1}); int m = rig->main();
        for (int h = 0; h < 2; h++) { float want = 0; if (labels && t.handValid[h] && !guide.hand[h].empty() && gameRunning && !front) { float c = dot(look, normalize(t.grip[h].p - t.head.p)); want = labels == 2 ? 1 : c > 0.90f ? 1 : 0; if (first && h == m && f.flags & VR_AIMING) want = 0; if (guide.hand[h][0].hot && labels) want = 1; } if (lensNear > 0.2f || f.stretched) want = 0; labelAlpha[h] += (want - labelAlpha[h]) * clampf(dt / 0.12f, 0, 1); }
        promptAlpha += ((guide.prompt.text.empty() || optionsOpen || (lensNear > 0.2f && !(f.ask & ASK_CALL)) ? 0.f : 1.f) - promptAlpha) * clampf(dt / 0.12f, 0, 1); }
    /* Leaning through a wall must not show the other side. It never stays black: after a moment you are back where Snake stands. */
    bool inside = first && (f.outside > 0.62f || (f.outside > 0.08f && world->headBlocked(f.body, head))); insideFor = inside ? insideFor + dt : 0; if (insideFor > 1.2f) { rig->comeBack(); insideFor = 0; }
    dark += ((insideFor > 0.1f ? 1.f : 0.f) - dark) * clampf(dt / 0.12f, 0, 1); }
void Viewer::drawPad(const EyeView &v, int h) { if (pad[h].ready()) pad[h].draw({v.proj * v.view, toMat(t.grip[h])}); else world->drawController(v, toMat(t.grip[h]), t.trigger[h], h == 0); }
/* The name of every button, standing on the button itself with a thin pin, always turned to you. */
void Viewer::drawTags(const EyeView &v, int h) {
    const ControllerModel &c = pad[h]; if (!textReady || !c.ready() || !t.handValid[h]) return; const float o = h ? 1.f : -1.f; const V3 out{o, 0, 0}, fwd{0, -0.6f, -0.8f}, up{0, 0.8f, -0.6f};      /* the button face: away from the other hand, toward the top edge, off the surface */
    struct Tag { int spot, word; bool on; float a, b, n, w; } all[] = {{ControllerModel::LOWER, h ? 0 : 2, t.primary[h], 0, -0.002f, 0.013f, 0.027f}, {ControllerModel::UPPER, h ? 1 : 3, t.secondary[h], -0.001f, 0.003f, 0.013f, 0.027f}, {ControllerModel::STICK, 4, t.stickClick[h] || std::fabs(t.stickX[h]) + std::fabs(t.stickY[h]) > 0.4f, 0.014f, 0.028f, 0.012f, 0.036f},
        {ControllerModel::TRIGGER, 5, t.trigger[h] > 0.3f, -0.044f, 0.020f, 0.018f, 0.040f}, {ControllerModel::GRIP, 6, t.squeeze[h] > 0.5f, -0.042f, -0.012f, 0.004f, 0.034f}, {ControllerModel::MENU, 7, !h && t.menu, 0.034f, -0.016f, 0.010f, 0.034f}};
    struct Put { V3 from, at; Tag g; }; Put put[6]; int n = 0; for (auto &g : all) { if (!c.known[g.spot]) continue; V3 b = c.button[g.spot]; put[n++] = {t.grip[h] * b, t.grip[h] * (b + out * g.a + fwd * g.b + up * g.n), g}; }
    for (int i = 0; i < n; i++) { V3 line = put[i].at - put[i].from, to = normalize(t.head.p - put[i].at); float len = length(line); if (len < 0.016f) continue; V3 y = line * (1 / len), z = normalize(to - y * dot(to, y)), x = cross(y, z); Panel p; p.tex = tags.tex; p.u0 = 0.12f; p.u1 = 0.121f; p.v0 = 14.f / 640; p.v1 = 15.f / 640; p.w = 0.0009f; p.h = len; p.onTop = true; world->drawPanel(v, toMat({fromAxes(x, y, z), (put[i].at + put[i].from) * 0.5f}), p); }
    for (int i = 0; i < n; i++) { V3 to = normalize(t.head.p - put[i].at); float a = headingOf(to), e = std::asin(clampf(to.y, -1, 1)); Quat q = yawQuat(a) * Quat{std::sin(-e / 2), 0, 0, std::cos(-e / 2)}; bool meta = h && put[i].g.word == 7; float col = meta ? 0 : (put[i].g.word & 3), row = meta ? 4 : (put[i].g.word >> 2) + (put[i].g.on ? 2 : 0);
        Panel p; p.tex = tags.tex; p.u0 = col / 4; p.u1 = p.u0 + 0.25f; p.v0 = row / 5; p.v1 = p.v0 + 0.2f; p.w = put[i].g.w; p.h = put[i].g.w / 2; p.onTop = true; world->drawPanel(v, toMat({q, put[i].at}), p); } }
void Viewer::eye(const Pose &e, const Fov &fov) {
    glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    EyeView stage{toMat(inverse(e)), projection(fov, 0.03f, 150)}; bool first = firstPerson(); int m = rig->main();
    if (first) { EyeView w{toMat(inverse(f.worldFromStage * e)), stage.proj}; world->draw(w, world->bright);
        if (f.sight == SCOPE_RIFLE) {                                       /* the glass sits in the back of the rifle's own scope. At your eye it opens up. */
            world->drawLens(w, toMat(lensAt), lensTex, haveHud && hud.on ? hud.tex : 0, 0.024f + 0.040f * lensNear, lensNear > 0.02f, f.ask & ASK_CALL); } }
    else if (gameRunning && f.flags & VR_LOADING && !front) {}               /* between areas: stay dark rather than flash the big screen */
    else { world->drawRoom(stage);
        if (gameRunning && haveScreen && screen.on) { Panel p; p.tex = screen.tex; p.u1 = screen.w / 640.f; p.v1 = screen.h / 480.f; p.w = 3.6f; p.h = p.w * screen.shape; p.curve = 4.5f; p.opaque = true; p.sharpW = 640; p.sharpH = 480; world->drawPanel(stage, toMat(theatre), p); }
        }
    if (!first) for (int i = 0; i < 2; i++) if (t.handValid[i] && !t.bare[i]) { drawPad(stage, i); drawTags(stage, i); }      /* in first person your hands are part of the world */
    if (first && drained > 0) { world->drawVignette(stage, drained * (0.30f + 0.65f * (1 - f.moment))); for (auto &c : cue) if (c.a > 0.01f) world->drawCue(stage, c.x, c.y, c.a, pulse); }
    if (first && haveHud && hud.on) {
        if (slowness > 0.01f) { world->drawTint(4, 0, 0, 0, 0.22f * slowness); world->drawVignette(stage, 0.55f * slowness); }      /* time crawls: the world steps back behind the list */
        bool menus = f.weaponsOpen || f.itemsOpen; int o = 1 - m; Panel p; p.tex = hud.tex; p.onTop = true; p.alpha = menus ? 1 : 0.92f; p.curve = 2.0f;
        float W = 1.36f, H = W * 0.75f; Pose panel = this->panel; const bool rifle = f.sight == SCOPE_RIFLE && !menus;
        if (f.sight == SCOPE_LAUNCHER && !menus) {              /* the launcher's sight hangs far out where it points, true to scale: its marks lie on what you really see */
            const float *b = f.bone[m].m, D = 30; V3 back = normalize(V3{b[1], b[5], b[9]}), up = normalize(V3{b[2], b[6], b[10]}); Pose at{fromAxes(cross(up, back), up, back), f.worldFromStage * t.head.p - back * D}; panel = inverse(f.worldFromStage) * at; W = D; H = D * 0.75f * 64 / 58; }
        auto part = [&](float x0, float y0, float x1, float y1) { Panel q = p; q.u0 = x0 / 320; q.u1 = x1 / 320; q.v0 = y0 / 240; q.v1 = y1 / 240; q.w = W * (q.u1 - q.u0); q.h = H * (q.v1 - q.v0); q.curve = 0; Pose at = panel * Pose{{}, {((q.u0 + q.u1) / 2 - 0.5f) * W, (0.5f - (q.v0 + q.v1) / 2) * H, 0}}; world->drawPanel(stage, toMat(at), q); };
        const int place = rig->settings.radarAt; const bool wrist = place == RADAR_WRIST;
        if (f.ride == RIDE_TABLE) { part(0, 0, 170, 60); part(0, 60, 320, 240); }      /* not the PlayStation buttons in the corner: your labels say it with yours */
        else if (rifle) { if (lensNear < 0.2f) part(256, 194, 310, 234); if (f.hurt) part(30, 22, 170, 40); }      /* the rest is in the scope */
        else part(0, 0, 320, 240);
        if (hud.radarKind && place != RADAR_PANEL && f.ride != RIDE_TABLE && lensNear < 0.2f && (!wrist || t.handValid[o])) {      /* the radar has a picture and a place of its own */
            const bool map = hud.radarKind == 2; const float R = Gpu2D::RADAR_R, hw = map ? 34 : 35.5f, hh = map ? 34 : 27.5f, mm = wrist ? 0.0011f : 0.0045f * (rig->settings.radarSize == 0 ? 0.8f : rig->settings.radarSize == 1 ? 1.f : 1.25f);
            Panel r; r.tex = hud.radar; r.alpha = p.alpha; r.onTop = !wrist; r.u0 = 0.5f - hw / R / 2; r.u1 = 0.5f + hw / R / 2; r.v0 = 0.5f - hh / R / 2; r.v1 = 0.5f + hh / R / 2; r.w = mm * 2 * hw; r.h = mm * 2 * hh;
            Pose at = wrist ? watchPose(f, world->body, o, clampf(f.thick, 30, 75)) : visorPose(t.head, place == RADAR_LEFT);
            if (map) { Quat q = f.worldFromStage.q * at.q; V3 d = flatten(rotate(q, {0, 1, 0})) + flatten(rotate(q, {0, 0, -1})); r.dialR = 34; r.dialN = 2 * R; r.ring = !wrist; r.turn = headingOf(d); }   /* the map lines up with the real directions around you */
            world->drawPanel(stage, toMat(at), r); } }
    uint32_t fade = gpu->fade.load(); if (first && fade) world->drawTint((int)(fade >> 24) - 1, (fade >> 16 & 255) / 255.f, (fade >> 8 & 255) / 255.f, (fade & 255) / 255.f, 1);
    if (first && vignette && f.motion > 0.02f) world->drawVignette(stage, f.motion * 0.75f);
    float d = std::max(dark, change); if (d > 0.01f) world->drawTint(4, 0, 0, 0, d); 
    auto words = [&](TextPanel &tp, const Pose &at, float w, float used, float a) { Panel p; p.tex = tp.tex; p.v1 = used; p.w = w; p.h = w * tp.h * used / tp.w; p.alpha = a; p.onTop = true; world->drawPanel(stage, toMat(at), p); };
    if (textReady && promptAlpha > 0.02f && first && !front) { V3 d = normalize(flatten(panel.p - t.head.p)); float a = headingOf(d); words(prompt, {yawQuat(a + 3.14159265f) * Quat{std::sin(-0.07f), 0, 0, std::cos(-0.07f)}, t.head.p + d * 1.2f + V3{0, -0.37f, 0}}, 0.88f, 1, promptAlpha); }
    if (front) { Panel p; p.tex = front->tex; p.w = 1.15f; p.h = p.w * front->h / front->w; p.u1 = p.v1 = 1; p.onTop = true; world->drawPanel(stage, toMat(menuAt), p);
        for (int i = 0; i < 2; i++) if (t.handValid[i] && !t.bare[i]) { if (first) drawPad(stage, i); drawTags(stage, i); } }
    if (textReady) for (int h = 0; h < 2; h++) if (labelAlpha[h] > 0.02f && t.handValid[h]) { float used = std::min(1.f, (labelText[h].size() * 56 + 4.f) / label[h].h); words(label[h], besideHand(h), 0.185f, used, labelAlpha[h] * 0.95f); } }
