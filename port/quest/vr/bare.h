/* Hands without controllers: what the headset's cameras see of them, turned into the same thing a controller reports, plus how far the fingers are closed.
 * Fast punches leave the picture for a moment and the cameras guess; here a hand goes on the way it was going, and one that is lost for longer waits near the
 * chest instead of vanishing. Pure math, no OpenXR. */
#pragma once
#include "rig.h"
struct HandSample { bool active = false, sure = true; Pose palm; V3 velocity; bool velocityKnown = false; V3 knuckle[5], tip[5]; };      /* thumb, index, middle, ring, little; palm: Y out of the back of the hand, -Z toward the fingers; sure: seen, not guessed */
class BareHands {
public:
    /* controller: that hand holds one that is awake. Fills in Tracked for the other hands. */
    void update(const HandSample s[2], const bool controller[2], double now, Tracked &t);
    bool seen(int h) const { return hand[h].on && last - hand[h].at < 0.35; }      /* in the picture right now, or a moment ago */
    void forget() { hand[0] = hand[1] = {}; }
private:
    struct One { V3 raw; bool on = false; double at = -9, since = 0, back = -9; Pose palm; V3 v; float curl = 0.3f, thumb = 0.3f, reach[5] = {0.06f, 0.075f, 0.08f, 0.075f, 0.062f}; bool pinch = false; int fresh = 0; } hand[2]; double last = 0; };
