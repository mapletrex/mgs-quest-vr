#include "guide.h"
enum { SOCOM, FAMAS, GRENADE, NIKITA, STINGER, CLAYMORE, C4, STUN, CHAFF, RIFLE };
static const char *lower(int h) { return h ? "A" : "X"; }
static const char *upper(int h) { return h ? "B" : "Y"; }
static const char *side(int h) { return h ? "right" : "left"; }
void Guide::labels(const RigFrame &f, const RigSettings &s, bool options) {
    hand[0].clear(); hand[1].clear(); int m = s.leftHanded ? 0 : 1, o = 1 - m; auto &M = hand[m], &O = hand[o]; uint32_t a = f.ask, fl = f.flags;
    if (options) return;                                       /* the panel explains itself */
    if (f.firstPerson) {
        if (f.weaponsOpen) { M = {{"Stick", "Either stick: pick a weapon", true}, {upper(m), "Take it"}, {"Trigger", "Take it"}}; O = {{"Stick", "Either stick: pick a weapon", true}}; return; }
        if (f.itemsOpen) { O = {{"Stick", "Either stick: pick an item", true}, {upper(o), "Take it"}, {"Trigger", "Take it"}}; M = {{"Stick", "Either stick: pick an item", true}, {lower(m), "Use it now (ration, medicine)"}}; return; }
        if (fl & VR_HOLDING) { M = {{"Grip", "Keep hold. Squeeze again: choke", true}}; O = {{"Stick", "Drag him"}, {"Grip", "Keep hold. Squeeze again: choke", true}}; return; }
        const char *fire = "Punch"; switch (f.weapon) { case SOCOM: fire = "Rest finger: aim. Pull: shoot"; break; case FAMAS: fire = "Hold to fire"; break; case GRENADE: case STUN: case CHAFF: fire = "Hold, swing, let go: throw"; break; case NIKITA: fire = "Launch a missile"; break;
            case STINGER: case RIFLE: fire = "Rest finger: look through it"; break; case CLAYMORE: fire = "Put down a mine"; break; case C4: fire = "Stick on a charge"; break; default: break; }
        M.push_back({"Trigger", fire});
        const char *act = a & ASK_ACTION ? "Use this" : f.weapon == C4 && a & ASK_DETONATE ? "Set off the charges" : a & ASK_KNOCK ? "Knock on the wall" : f.weapon < 0 ? "Punch" : "Action"; M.push_back({lower(m), act, (a & (ASK_ACTION | ASK_DETONATE)) != 0});
        M.push_back({upper(m), f.weapon < 0 ? "Weapons. Hold: draw" : "Weapons. Hold: put away", (a & ASK_EMPTY) != 0});
        M.push_back({"Stick", f.stance == 0 ? "Turn. Down or click: crouch" : f.stance == 1 ? "Down: lie down. Up: stand" : "Turn. Up: get up"});
        O.push_back({"Stick", "Walk. All the way: run"}); O.push_back({lower(o), a & ASK_CALL ? "Answer the call" : "Codec radio", (a & ASK_CALL) != 0}); O.push_back({upper(o), f.item < 0 ? "Items. Hold: put on" : "Items. Hold: take off", (a & (ASK_HEAL | ASK_GAS)) != 0});
        if (a & ASK_GRAB) for (int h : {0, 1}) hand[h].insert(hand[h].begin(), {"Grip", "Grab the guard", true});
        hand[0].push_back({"Menu", "Pause. Hold: options"}); return; }
    /* big screen */
    if (fl & VR_CODEC) { O = {{"Stick", "Left, right: tune"}, {"Stick", "Down: saved contacts"}}; M = {{lower(m), "Call, next line"}, {upper(m), "Skip, hang up"}}; }
    else if (fl & VR_SCENE) M = {{upper(m), "Skip the scene"}};
    else if (f.scope && (f.weaponsOpen || f.itemsOpen)) { M = {{"Stick", "Either stick: pick one", true}, {f.weaponsOpen ? upper(m) : upper(o), "Take it"}}; O = {{"Stick", "Either stick: pick one", true}}; }
    else if (f.scope) { M = {{"Hand", "Point to aim"}, {"Trigger", "Pull: fire"}, {lower(m), "Zoom in"}, {upper(m), "Weapons. Hold: put away"}}; O = {{"Stick", "Fine aim"}, {lower(o), "Zoom out"}, {upper(o), "Items"}}; }
    else if (fl & VR_PLAYER && (f.item == 1 || f.item == 12)) { O = {{"Stick", "Look around"}, {upper(o), "Put it away"}}; M = {{lower(m), "Zoom in"}, {upper(m), "Zoom out"}}; if (f.item == 12) M.push_back({"Trigger", "Take a picture"}); }
    else if (fl & VR_PLAYER && !(fl & (VR_MENU | VR_GAME_OVER))) { O = {{"Stick", "Move"}, {lower(o), "Square"}, {upper(o), "Triangle"}, {"Grip", "L1   Trigger: L2"}, {"Click", "Select"}}; M = {{lower(m), "Circle: action"}, {upper(m), "Cross: crouch"}, {"Trigger", "Square: weapon"}, {"Grip", "R1"}}; }
    else { O = {{"Stick", "Move"}, {lower(o), "Square"}, {upper(o), "Triangle"}}; M = {{lower(m), "Choose"}, {upper(m), "Back"}}; }
    hand[0].push_back({"Menu", "Start. Hold: options"}); }
/* One thing at a time, the most urgent first. Reminders go quiet after a few seconds; offers stay as long as they hold. */
bool Guide::ask(const RigFrame &f, const RigSettings &s, double now, float dt) {
    int m = s.leftHanded ? 0 : 1, o = 1 - m; uint32_t a = f.ask; if (!f.firstPerson || f.flags & VR_MENU || f.weaponsOpen || f.itemsOpen) { holdId = -1; return false; }
    std::string up = upper(m), item = upper(o); const struct { bool on; bool urgent; float limit; Hint h; } P[] = {
        {(a & ASK_CALL) != 0, true, 1e9f, {lower(o), "Codec call: answer it"}}, {(f.flags & VR_HOLDING) != 0, true, 6, {"Grip", "Keep hold. Squeeze again and again to choke him"}}, {(a & ASK_GRAB) != 0, true, 1e9f, {"Grip", "Squeeze to grab the guard"}},
        {(a & ASK_ACTION) != 0, true, 1e9f, {lower(m), "Use what is in front of you"}}, {(a & ASK_GAS) != 0, true, 8, {item, "Running out of air: press " + item + " and pick the gas mask"}}, {(a & ASK_HEAL) != 0, true, 8, {item, "Badly hurt: press " + item + ", pick a ration, press " + lower(m)}},
        {(a & ASK_VENT) != 0 && f.bodyStance != VR_GROUND, false, 8, {"Stick", std::string("Low opening: ") + side(m) + " stick down twice, then crawl in"}}, {(a & ASK_EMPTY) != 0, false, 6, {up, "Out of ammo: press " + up + " and pick another weapon"}},
        {f.weapon == C4 && a & ASK_DETONATE, false, 6, {lower(m), "Set off your charges"}}, {(a & ASK_KNOCK) != 0, false, 5, {lower(m), "Knock to lure guards, or rap the wall by hand"}}};
    int n = sizeof P / sizeof *P, pick = -1; for (int i = 0; i < n; i++) { if (!P[i].on) continue; if (now - seenAt[i] > 20) shownFor[i] = 0; seenAt[i] = now; if (pick < 0 && shownFor[i] < P[i].limit && (P[i].urgent || lesson >= LESSONS)) pick = i; }
    if (pick < 0 && holdId >= 0 && now < holdUntil) return true;                             /* no flicker when standing on the edge */
    if (pick < 0) { holdId = -1; return false; }
    shownFor[pick] += dt; if (pick != holdId) { holdId = pick; } holdUntil = now + 0.4; prompt = P[pick].h; prompt.hot = true; title.clear(); return true; }
void Guide::teach(const RigFrame &f, const Tracked &t, const RigSettings &s, float dt) {
    if (praise > 0) { praise -= dt; prompt = {"OK", praised, true}; title.clear(); return; }
    if (lesson < 0 || lesson >= LESSONS || !f.firstPerson || !(f.flags & VR_FREE) || f.flags & VR_MENU) return;
    int m = s.leftHanded ? 0 : 1, o = 1 - m; std::string L = side(o), R = side(m), up = upper(m), item = upper(o); float speed = length(f.travel); bool done = false; float turn = std::fabs(wrapPi(f.headYaw - headYaw)); headYaw = f.headYaw; if (turn > 1) turn = 0.6f;
    static const char *const good[LESSONS] = {"That is it", "Guards hear running", "You can also turn for real", "Harder to see down here", "This is how you get into vents", "Good", "Nice", "Items: done", "Weapons: done", "Codec: done", "You are ready"};
    if (!was) { moved = ran = turned = 0; opened = false; was = true; }
    switch (lesson) {
    case 0: prompt = {"Stick", "Push the " + L + " stick to walk where you look"}; moved += speed * dt; done = moved > 1.5f; break;
    case 1: prompt = {"Stick", "Push it all the way to run"}; ran += speed > 2.2f ? dt : 0; done = ran > 0.7f; break;
    case 2: prompt = {"Stick", "Turn with the " + R + " stick, left and right"}; turned += turn; done = turned > 1.0f; break;
    case 3: prompt = {"Stick", "Push the " + R + " stick down to crouch, or press it in"}; done = f.bodyStance == VR_SQUAT; break;
    case 4: prompt = {"Stick", "Lie down: " + R + " stick down once more"}; done = f.bodyStance == VR_GROUND; break;
    case 5: prompt = {"Stick", "Get up: push the " + R + " stick up, and stand"}; done = f.bodyStance == VR_STAND; break;
    case 6: prompt = {"Trigger", f.weapon < 0 ? "Throw a punch, or pull the " + R + " trigger" : "Pull the " + R + " trigger to use your weapon"}; done = t.trigger[m] > 0.6f || (f.weapon < 0 && length(t.velocity[m]) > 2); break;
    case 7: prompt = {item, "Press " + item + ", pick an item with a stick, press " + item + " again"}; if (f.itemsOpen) opened = true; done = opened && !f.itemsOpen; break;
    case 8: prompt = {up, "Press " + up + ", pick a weapon with a stick, press " + up + " again"}; if (f.weaponsOpen) opened = true; done = opened && !f.weaponsOpen; break;
    case 9: prompt = {lower(o), std::string("Press ") + lower(o) + " for the Codec, or hand to ear and trigger"}; done = t.primary[o]; break;
    default: prompt = {"Menu", "Tap Menu to pause. Hold it for options and help"}; done = t.menu; }
    title = "Getting started  " + std::to_string(lesson + 1) + " of " + std::to_string(LESSONS); shown += dt;
    if (done) { praised = good[lesson]; praise = 1.4f; }
    if (done || shown > (lesson == LESSONS - 1 ? 10.f : 45.f)) { lesson++; shown = 0; was = false; } }
void Guide::update(const RigFrame &f, const Tracked &t, const RigSettings &s, bool options, bool prompts, double now) {
    float dt = last > 0 ? clampf(float(now - last), 0, 0.1f) : 0; last = now; labels(f, s, options); prompt = {}; title.clear();
    if (now < noticeUntil) { prompt = {"!", noticeText, true}; return; }
    if (options || !prompts) return;
    if (ask(f, s, now, dt)) { if (prompt.key.empty()) prompt = kept; kept = prompt; return; }
    teach(f, t, s, dt); }
