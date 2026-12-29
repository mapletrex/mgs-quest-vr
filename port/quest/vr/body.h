/* Puts the game's own player model on you: its hands where your hands are, arms bent to match, body under your head.
 * Pure math on the pieces the game sends; nothing about the model is stored here. */
#pragma once
#include "../vr_shared.h"
#include "rig.h"
struct BodyDrive { bool on = false, showBody = true; V3 head; float headYaw = 0; V3 travel; bool valid[2] = {false, false}; M34 bone[2]; bool chestKnown = false; float chest = 0; int main = 1; const Prop *prop = nullptr; const int *model = nullptr; float curl[2] = {0, 0}, thumb[2] = {0, 0}, asDrawn[2] = {1, 1}; };     /* metres and radians, world; bones in millimetres */
/* The hand of the game's model is one stiff piece. Its corners fall into the palm, two rows of a finger block and the tip of the thumb; told apart by where they
 * sit, those rows can bend, and the hand opens and closes. */
enum { HAND_PALM, HAND_MIDDLE, HAND_TIPS, HAND_THUMB, HAND_ROWS = 3 };
int handRow(float x, float y, float z, bool thumb, bool right);          /* thumb: the face it belongs to reaches out to the thumb */
void bendHand(bool right, float curl, float thumb, float asDrawn, float (*out)[12]);      /* what turns each row, in the hand's own space; curl: 0 open, 1 fist; asDrawn: 1 leaves the grip the game gave him */
struct M33 { V3 x, y, z; };                                    /* columns */
class Body {
public:
    /* parts: the player's pieces (matrices already blended between ticks), changed in place. */
    void solve(const VrScene &s, float (*m)[12], int n, const BodyDrive &d, float dt);
    float yaw = 0;                                             /* where the chest faces */
    V3 shoulder[2], elbow[2], wrist[2];                        /* for tests */
private:
    bool known = false, seen[2] = {false, false}; V3 keep[2]; float step = 0, stride = 0, hips = 0; };
