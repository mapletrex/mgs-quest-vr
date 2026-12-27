#include "view.h"
static V3 flatten(V3 v) { return {v.x, 0, v.z}; }
/* On the back of the forearm, readable when you raise your hand as if checking a watch. */
static Pose wristPose(float side) { Quat face{-std::sin(0.7854f), 0, 0, std::cos(0.7854f)}, turn{0, 0, std::sin(0.7854f * side), std::cos(0.7854f * side)}; return {face * turn, {0, 0.032f, 0.085f}}; }
static Pose levelPose(const Pose &head, float distance, float drop) {      /* upright, in front of you, facing you */
    float a = headingOf(rotate(head.q, {0, 0, -1})); V3 d{std::sin(a), 0, std::cos(a)}; return {yawQuat(a + 3.14159265f), head.p + d * distance + V3{0, -drop, 0}}; }
void Viewer::begin(double now, const Tracked &tracked) {
    float dt = last > 0 ? clampf(float(now - last), 0, 0.1f) : 0; last = now; t = tracked; f = rig->frame(now); haveScreen = gpu->latestScreen(screen); haveHud = gpu->latestHud(hud); world->smooth = rig->settings.smoothTextures;
    V3 head = f.worldFromStage * t.head.p, fwd = rotate(f.worldFromStage.q * t.head.q, {0, 0, -1}); haveWorld = world->begin(now, f.heldValid ? f.held : nullptr, head, fwd);
    bool first = firstPerson(); if (first != wasFirst) { change = 1; placed = false; wasFirst = first; }
    change = std::max(0.f, change - dt / 0.35f);                            /* short dip to black when switching views */
    if (!placed && t.headValid) { theatre = levelPose(t.head, 3.2f, 0.05f); panel = levelPose(t.head, 1.6f, 0.12f); placed = true; }
    if (front && !menuShown && t.headValid) menuAt = levelPose(t.head, 1.15f, 0.1f);
    menuShown = front != nullptr;
    /* The status panel drifts back in front of you only when you have clearly looked away from it. */
    Pose want = levelPose(t.head, 1.6f, 0.12f); float off = std::acos(clampf(dot(normalize(flatten(panel.p - t.head.p)), normalize(flatten(want.p - t.head.p))), -1, 1));
    if (off > 0.45f) following = true;
    if (off < 0.05f) following = false;
    if (following) { V3 dir = normalize(lerp(flatten(panel.p - t.head.p), flatten(want.p - t.head.p), clampf(dt * 5, 0, 1))); float a = std::atan2(dir.x, dir.z); panel = {yawQuat(a + 3.14159265f), t.head.p + dir * 1.6f + V3{0, -0.12f, 0}}; }
    else { V3 dir = normalize(flatten(panel.p - t.head.p)); V3 p = t.head.p + dir * 1.6f + V3{0, -0.12f, 0}; panel.p = lerp(panel.p, p, clampf(dt * 8, 0, 1)); }
    /* Leaning through a wall must not show the other side. */
    float target = 0; if (first) { if (f.outside > 0.55f || world->headBlocked(f.body, head)) target = 1; } dark += (target - dark) * clampf(dt / 0.08f, 0, 1); }
void Viewer::eye(const Pose &e, const Fov &fov) {
    glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    EyeView stage{toMat(inverse(e)), projection(fov, 0.03f, 150)}; bool first = firstPerson(); int m = rig->main();
    if (first) { EyeView w{toMat(inverse(f.worldFromStage * e)), stage.proj}; world->draw(w, 1); }
    else if (gameRunning && f.flags & VR_LOADING && !front) {}               /* between areas: stay dark rather than flash the big screen */
    else { world->drawRoom(stage);
        if (gameRunning && haveScreen && screen.on) { Panel p; p.tex = screen.tex; p.u1 = screen.w / 640.f; p.v1 = screen.h / 480.f; p.w = 3.6f; p.h = p.w * screen.shape; p.curve = 4.5f; p.opaque = true; p.sharpW = 640; p.sharpH = 480; world->drawPanel(stage, toMat(theatre), p); }
        if (gameRunning && hints && !front) { Panel p; p.tex = hints->tex; p.w = 1.9f; p.h = p.w * hints->h / hints->w; p.u1 = 1; p.v1 = 1; world->drawPanel(stage, toMat(theatre * Pose{{-0.13f, 0, 0, 0.9915f}, {0, -1.58f, 0.25f}}), p); } }
    for (int i = 0; i < 2; i++) if (t.handValid[i]) world->drawHand(stage, toMat(t.grip[i]), i == m && first ? std::max(t.squeeze[i], 0.75f) : t.squeeze[i], t.trigger[i], t.touch[i] || t.primary[i] ? 0.8f : 0.2f, i == 0);
    if (first && haveHud && hud.on) {
        bool menus = t.squeeze[0] > 0.5f || t.squeeze[1] > 0.5f; int o = 1 - m; Panel p; p.tex = hud.tex; p.onTop = true; p.alpha = menus ? 1 : 0.92f; p.curve = 2.0f;
        const float W = 1.36f, H = W * 0.75f; auto part = [&](float x0, float y0, float x1, float y1) { Panel q = p; q.u0 = x0 / 320; q.u1 = x1 / 320; q.v0 = y0 / 240; q.v1 = y1 / 240; q.w = W * (q.u1 - q.u0); q.h = H * (q.v1 - q.v0); q.curve = 0; Pose at = panel * Pose{{}, {((q.u0 + q.u1) / 2 - 0.5f) * W, (0.5f - (q.v0 + q.v1) / 2) * H, 0}}; world->drawPanel(stage, toMat(at), q); };
        bool wrist = rig->settings.wristRadar && t.handValid[o] && !menus;
        if (wrist) {                                       /* the radar moves to your wrist, like a watch */
            part(0, 0, RX - RW, RY + RH); part(RX + RW, 0, 320, RY + RH); part(RX - RW, 0, RX + RW, RY - RH); part(0, RY + RH, 320, 240);
            if (f.flags & VR_RADAR_ON) { float s = o == 0 ? 1.f : -1.f; Panel r = p; r.curve = 0; r.onTop = false; bool map = f.flags & VR_RADAR_MAP; float hw = map ? 34 : RW, hh = map ? 34 : RH;
                r.u0 = (RX - hw) / 320; r.u1 = (RX + hw) / 320; r.v0 = (RY - hh) / 240; r.v1 = (RY + hh) / 240; r.w = 0.0011f * 2 * hw; r.h = 0.0011f * 2 * hh;
                Pose at = t.grip[o] * wristPose(s);
                if (map) { Quat q = f.worldFromStage.q * at.q; V3 d = flatten(rotate(q, {0, 1, 0})) + flatten(rotate(q, {0, 0, -1})); r.dialX = RX; r.dialY = RY; r.dialR = 34; r.turn = headingOf(d); }   /* the map lines up with the real directions around you */
                world->drawPanel(stage, toMat(at), r); } }
        else part(0, 0, 320, 240); }
    uint32_t fade = gpu->fade.load(); if (first && fade) world->drawTint((int)(fade >> 24) - 1, (fade >> 16 & 255) / 255.f, (fade >> 8 & 255) / 255.f, (fade & 255) / 255.f, 1);
    if (first && vignette && f.motion > 0.02f) world->drawVignette(stage, f.motion * 0.9f);
    float d = std::max(dark, change); if (d > 0.01f) world->drawTint(4, 0, 0, 0, d); 
    if (front) { Panel p; p.tex = front->tex; p.w = 1.15f; p.h = p.w * front->h / front->w; p.u1 = p.v1 = 1; p.onTop = true; world->drawPanel(stage, toMat(menuAt), p);
        for (int i = 0; i < 2; i++) if (t.handValid[i]) world->drawHand(stage, toMat(t.grip[i]), t.squeeze[i], t.trigger[i], 0.4f, i == 0); } }
