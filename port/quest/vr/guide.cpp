#include "guide.h"
enum { SOCOM, FAMAS, GRENADE, NIKITA, STINGER, CLAYMORE, C4, STUN, CHAFF, RIFLE };
static const char *lower(int h) { return h ? "A" : "X"; }
static const char *upper(int h) { return h ? "B" : "Y"; }
static const char *side(int h) { return h ? "right" : "left"; }
void Guide::labels(const RigFrame &f, const RigSettings &s, bool options) {
    hand[0].clear(); hand[1].clear(); int m = s.leftHanded ? 0 : 1, o = 1 - m; auto &M = hand[m], &O = hand[o]; uint32_t a = f.ask, fl = f.flags;
    if (options) return;                                       /* the panel explains itself */
    if (f.bare) { if (!f.firstPerson) { M = {{"Pinch", fl & VR_CODEC ? "Next, choose" : "Go on"}}; O = {{"Pinch", fl & VR_CODEC ? "Skip, hang up" : "Skip"}}; } return; }
    if (f.firstPerson) {
        if (f.weaponsOpen) { M = {{"Stick", "Either stick: pick a weapon", true}, {upper(m), "Take it"}, {"Trigger", "Take it"}}; O = {{"Stick", "Either stick: pick a weapon", true}}; return; }
        if (f.itemsOpen) { O = {{"Stick", "Either stick: pick an item", true}, {upper(o), "Take it"}, {"Trigger", "Take it"}}; M = {{"Stick", "Either stick: pick an item", true}, {lower(m), "Use it now (ration, medicine)"}}; return; }
        if (f.ride == RIDE_ROPE) { O = {{"Stick", "Left, right along the wall"}, {"Stick", "Up: stay at this height"}}; M = {{lower(m), "Hold: kick off and drop", true}, {upper(m), "Duck to the wall"}, {"Stick", "Turn"}}; return; }
        if (f.ride == RIDE_JEEP) { M = {{"Hand", "Point: the gun follows"}, {"Trigger", "Fire", true}}; O = {{"Trigger", "Fire"}}; return; }
        if (f.ride == RIDE_FIGHT) { M = {{"Fists", "Punch him for real", true}, {lower(m), "Punch, kick"}, {upper(m), "Crouch, roll"}, {"Grip", "Grab, throw"}}; O = {{"Stick", "Move"}, {"Grip", "Grab, throw"}}; return; }
        if (f.ride == RIDE_TABLE) { M = {{"Hands", "Shake them: hold on", true}, {lower(m), "Or tap it fast"}, {upper(m), "Skip the talking"}}; O = {{"Hands", "Shake them: hold on", true}, {lower(o), "Hold 2 seconds: give up"}}; return; }
        if (fl & VR_PANEL) { M = {{"Finger", "Press a floor button", true}, {"Stick", "Or pick a floor"}, {lower(m), "Go there"}, {upper(m), "Leave it"}}; O = {{"Finger", "Press a floor button", true}}; return; }
        if (f.sight == SCOPE_RIFLE) { M = {{"Eye", "Bring the scope to your eye"}, {"Trigger", "Pull: fire"}, {upper(m), "Weapons. Hold: put away"}}; O = {{"Hand", "On the barrel: steadier", true}, {upper(o), "Items: Diazepam calms your hands"}, {lower(o), "Codec radio"}}; hand[0].push_back({"Menu", "Pause. Hold: options"}); return; }
        if (f.sight == SCOPE_LAUNCHER) { M = {{"Hand", "Keep the mark on it until it locks"}, {"Trigger", "Pull: fire"}, {upper(m), "Weapons. Hold: put away"}}; O = {{"Hand", "On the tube: steadier"}, {upper(o), "Items"}, {lower(o), "Codec radio"}}; hand[0].push_back({"Menu", "Pause. Hold: options"}); return; }
        if (fl & VR_HOLDING) { M = {{"Grip", "Keep hold. Squeeze again: choke", true}}; O = {{"Stick", "Drag him"}, {"Grip", "Keep hold. Squeeze again: choke", true}}; return; }
        const char *fire = "Punch"; switch (f.weapon) { case SOCOM: fire = "Rest finger: aim. Pull: shoot"; break; case FAMAS: fire = "Hold to fire"; break; case GRENADE: case STUN: case CHAFF: fire = "Hold, swing, let go: throw"; break; case NIKITA: fire = "Launch a missile"; break;
            case STINGER: case RIFLE: fire = "Rest finger: look through it"; break; case CLAYMORE: fire = "Put down a mine"; break; case C4: fire = "Stick on a charge"; break; default: break; }
        M.push_back({"Trigger", fire});
        const char *act = a & ASK_ACTION ? "Use this" : f.weapon == C4 && a & ASK_DETONATE ? "Set off the charges" : a & ASK_KNOCK ? "Knock on the wall" : f.weapon < 0 ? "Punch" : "Action"; M.push_back({lower(m), act, (a & (ASK_ACTION | ASK_DETONATE)) != 0});
        M.push_back({upper(m), f.weapon < 0 ? "Weapons. Hold: draw" : "Weapons. Hold: put away", (a & ASK_EMPTY) != 0});
        M.push_back({"Stick", f.stance == 0 ? "Turn. Down or click: crouch" : f.stance == 1 ? "Down: lie down. Up: stand" : "Turn. Up: get up"});
        O.push_back({"Stick", "Walk. All the way: run"}); O.push_back({lower(o), a & ASK_CALL ? "Answer the call" : "Codec radio", (a & ASK_CALL) != 0}); O.push_back({upper(o), f.item < 0 ? "Items. Hold: put on" : "Items. Hold: take off", (a & (ASK_HEAL | ASK_GAS)) != 0});
        if (s.gestures && s.bodyGear && f.carries) M.push_back({"Grip", "At hip, shoulder, chest: weapons"});
        if (s.gestures && f.gun >= 0 && s.reloadByHand) O.push_back({"Grip", "Under the gun: magazine"}); else if (s.gestures && s.bodyGear && f.pouch) O.push_back({"Grip", std::string("At your ") + side(m) + " chest: items"});
        if (a & ASK_GRAB) for (int h : {0, 1}) hand[h].insert(hand[h].begin(), {"Grip", "Grab the guard", true});
        hand[0].push_back({"Menu", "Pause. Hold: options"}); return; }
    /* big screen */
    if (fl & VR_CARD) { O = {{"Stick", "Up, down: pick one"}}; M = {{lower(m), "Choose"}, {upper(m), std::string("Cross, the game's X: go back")}}; }
    else if (fl & VR_CONTACTS) { O = {{"Stick", "Pick who to call"}}; M = {{lower(m), "Call them"}, {upper(m), "Close the list"}}; }
    else if (fl & VR_CODEC) { O = {{"Stick", "Down: everyone you can call"}, {"Stick", "Left, right: tune"}}; M = {{lower(m), "Call, next, choose"}, {upper(m), "Skip, hang up"}}; }
    else if (fl & VR_SCENE) M = {{upper(m), "Skip the scene"}};
    else if (f.scope && (f.weaponsOpen || f.itemsOpen)) { M = {{"Stick", "Either stick: pick one", true}, {f.weaponsOpen ? upper(m) : upper(o), "Take it"}}; O = {{"Stick", "Either stick: pick one", true}}; }
    else if (f.scope) { M = {{"Hand", "Point to aim"}, {"Trigger", "Pull: fire"}, {lower(m), "Zoom in"}, {upper(m), "Weapons. Hold: put away"}}; O = {{"Stick", "Fine aim"}, {lower(o), "Zoom out"}, {upper(o), "Items"}}; }
    else if (fl & VR_PLAYER && (f.item == 1 || f.item == 12)) { O = {{"Head", "Look around"}, {"Stick", "Fine aim"}, {upper(o), "Put it away"}}; M = {{lower(m), "Zoom in"}, {upper(m), "Zoom out"}}; if (f.item == 12) M.push_back({"Trigger", "Take a picture"}); }
    else if (fl & VR_PLAYER && !(fl & (VR_MENU | VR_GAME_OVER))) { O = {{"Stick", "Move"}, {lower(o), "Square"}, {upper(o), "Triangle"}, {"Grip", "L1   Trigger: L2"}, {"Click", "Select"}}; M = {{lower(m), "Circle: action"}, {upper(m), "Cross: crouch"}, {"Trigger", "Square: weapon"}, {"Grip", "R1"}}; }
    else { O = {{"Stick", "Move"}, {lower(o), "Square"}, {upper(o), "Triangle"}}; M = {{lower(m), "Choose"}, {upper(m), "Back"}}; }
    hand[0].push_back({"Menu", "Start. Hold: options"}); }
/* One thing at a time, the most urgent first. Reminders go quiet after a few seconds; offers stay as long as they hold. */
bool Guide::ask(const RigFrame &f, const RigSettings &s, double now, float dt) {
    int m = s.leftHanded ? 0 : 1, o = 1 - m; uint32_t a = f.ask; if (!f.firstPerson || f.flags & VR_MENU || f.weaponsOpen || f.itemsOpen) { holdId = -1; return false; }
    if (f.duel && f.bare) { holdId = -1; if (f.jam > 0.3f) jamShown = 2.5f; if ((jamShown -= dt) > 0) { prompt = {"Look", "Something is in the way. Look past it and you walk round it", true}; title.clear(); return true; } duelShown += dt; if (duelShown > 14) return false; prompt = {"Fists", duelShown < 7 ? "Raise them and you go for him. Punch for real" : "Hold them before your face to block. Step back to get away", true}; title.clear(); return true; }
    if (f.ride) { holdId = -1; if (lastRide != f.ride) { lastRide = f.ride; rideShown = 0; } rideShown += dt; if (rideShown > 9) return false; prompt = f.ride == RIDE_TABLE ? Hint{"Hands", std::string("Shake both hands, or tap ") + lower(m) + " fast, to stay alive", true} : f.ride == RIDE_ROPE ? Hint{lower(m), "Hold it: kick off the wall and drop. Watch for steam and the Hind", true} : f.ride == RIDE_JEEP ? Hint{"Trigger", "Point with your hand and fire", true} : Hint{"Fists", "Punch for real, or press " + std::string(lower(m)), true}; title.clear(); return true; } lastRide = 0;
    if (!f.sight) lastSight = 0; else { if (lastSight != f.sight) { lastSight = f.sight; sightShown = 0; } sightShown += dt; if (sightShown < 7 && !(a & ASK_CALL)) { holdId = -1; prompt = f.sight == SCOPE_RIFLE ? Hint{"Eye", "Bring the scope to your eye, other hand on the barrel", true} : Hint{"Hand", "Point the launcher, hold the mark on the target until it locks", true}; title.clear(); return true; } }
    if (f.flags & VR_PANEL) { holdId = -1; prompt = {"Finger", std::string("Press a floor button. Or stick and ") + lower(m)}; prompt.hot = true; title.clear(); return true; }
    if (f.tip && !(a & (ASK_CALL | ASK_GRAB)) && !(f.flags & VR_HOLDING)) { holdId = -1; prompt = {f.tipKey, f.tip, true}; title.clear(); return true; }      /* what your hand is at right now */
    std::string up = upper(m), item = upper(o); const struct { bool on; bool urgent; float limit; Hint h; } P[] = {
        {(a & ASK_CALL) != 0, true, 1e9f, {lower(o), "Codec call: answer it"}}, {(f.flags & VR_HOLDING) != 0, true, 6, {"Grip", "Keep hold. Squeeze again and again to choke him"}}, {(a & ASK_GRAB) != 0, true, 1e9f, {"Grip", "Squeeze to grab the guard"}},
        {(a & ASK_ACTION) != 0, true, 1e9f, {lower(m), "Use what is in front of you"}}, {(a & ASK_GAS) != 0, true, 8, {item, "Running out of air: press " + item + " and pick the gas mask"}}, {(a & ASK_HEAL) != 0, true, 8, {item, "Badly hurt: press " + item + ", pick a ration, press " + lower(m)}},
        {(a & ASK_PORT) != 0, true, 9, {"Menu", "He reads your controller. Hold Menu: plug it into port 2"}}, {(a & ASK_VENT) != 0 && f.bodyStance != VR_GROUND, false, 8, {"Stick", std::string("Low opening: ") + side(m) + " stick down twice, then crawl in"}}, {(a & ASK_EMPTY) != 0, false, 6, {up, "Out of ammo: press " + up + " and pick another weapon"}},
        {f.weapon == C4 && a & ASK_DETONATE, false, 6, {lower(m), "Set off your charges"}}, {(a & ASK_KNOCK) != 0, false, 5, {lower(m), "Knock to lure guards, or rap the wall by hand"}}};
    int n = sizeof P / sizeof *P, pick = -1; for (int i = 0; i < n; i++) { if (!P[i].on) continue; if (now - seenAt[i] > 20) shownFor[i] = 0; seenAt[i] = now; if (pick < 0 && shownFor[i] < P[i].limit && (P[i].urgent || lesson >= LESSONS)) pick = i; }
    if (pick < 0 && holdId >= 0 && now < holdUntil) return true;                             /* no flicker when standing on the edge */
    if (pick < 0) { holdId = -1; return false; }
    shownFor[pick] += dt; if (pick != holdId) { holdId = pick; } holdUntil = now + 0.4; prompt = P[pick].h; prompt.hot = true; title.clear(); return true; }
/* Things worth knowing the first time they matter: said once, for a few seconds. */
bool Guide::gear(const RigFrame &f, const RigSettings &s, float dt) {
    if (!s.gestures || lesson < LESSONS || praise > 0 || f.duel || !f.firstPerson || !(f.flags & VR_FREE) || f.flags & (VR_MENU | VR_ALERT) || f.weaponsOpen || f.itemsOpen) return false; std::string L = side(s.leftHanded ? 1 : 0), R = side(s.leftHanded ? 0 : 1);
    struct { bool on, done; Hint h; } T[] = {{s.reloadByHand && f.gun >= 0, f.reloads > 0, {"Grip", "Reload by hand: grab the magazine under the gun with your " + L + " hand and pull"}}, {s.bodyGear && f.weapon < 0 && f.carries, f.weapon >= 0, {"Grip", "Your weapons are on you: reach to your " + R + " hip and squeeze"}}, {s.bodyGear && f.pouch && f.item < 0, false, {"Grip", "Your items hang on your " + R + " chest: take one with your " + L + " hand"}}};
    for (int i = 0; i < 3; i++) { if (tips >> i & 1 || !T[i].on) continue; if (tipNow != i) { tipNow = i; tipShown = 0; } tipShown += dt; if (T[i].done || tipShown > 11) { tips |= 1 << i; continue; } prompt = T[i].h; prompt.hot = true; title = "Good to know"; return true; }
    return false; }
void Guide::teach(const RigFrame &f, const Tracked &t, const RigSettings &s, float dt) {
    if (praise > 0) { praise -= dt; prompt = {"OK", praised, true}; title.clear(); return; }
    if (lesson < 0 || lesson >= LESSONS || !f.firstPerson || !(f.flags & VR_FREE) || f.flags & VR_MENU || f.duel) return;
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
    if (f.stretched) {                                           /* somebody has seen you: nothing else matters now. Said the first three times. */
        if (!wasSeen && f.moment > 0) { wasSeen = true; const int told = tips >> 3 & 3; sayIt = told < 3; if (sayIt) tips = (tips & ~24) | (told + 1) << 3; } if (sayIt && f.moment > 0) prompt = {"!", "He has seen you. Stop him before he calls it in", true}; return; } wasSeen = false;
    if (ask(f, s, now, dt)) { if (prompt.key.empty()) prompt = kept; kept = prompt; return; }
    if (f.reloads > 0) tips |= 1;
    if (gear(f, s, dt)) return;
    teach(f, t, s, dt); }
