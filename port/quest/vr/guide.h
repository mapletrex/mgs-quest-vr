/* Decides which button hints to show right now: labels beside each controller, one prompt in front of you, and a short
 * first-time walkthrough. Words only; view.cpp draws them. */
#pragma once
#include "rig.h"
#include <string>
#include <vector>
struct Hint { std::string key, text; bool hot = false; bool operator==(const Hint &o) const { return key == o.key && text == o.text && hot == o.hot; } };
class Guide {
public:
    static constexpr int LESSONS = 11;
    std::vector<Hint> hand[2];                                 /* 0 left, 1 right: what each control does at this moment */
    Hint prompt; std::string title;                            /* empty: nothing to say. title: small line above it */
    int tips = 0;                                              /* which one-time hints about your gear were given (bits) */
    int lesson = 0;                                            /* next step of the walkthrough; LESSONS: finished */
    void update(const RigFrame &f, const Tracked &t, const RigSettings &s, bool options, bool prompts, double now);
    void notice(const std::string &text, double until) { noticeText = text; noticeUntil = until; }
private:
    std::string noticeText; double noticeUntil = 0;
    void labels(const RigFrame &f, const RigSettings &s, bool options); bool ask(const RigFrame &f, const RigSettings &s, double now, float dt); bool gear(const RigFrame &f, const RigSettings &s, float dt); float tipShown = 0, duelShown = 0, jamShown = 0, sightShown = 0, rideShown = 0; int tipNow = 0, lastSight = 0, lastRide = 0; void teach(const RigFrame &f, const Tracked &t, const RigSettings &s, float dt);
    double last = 0; float moved = 0, ran = 0, turned = 0, shown = 0, praise = 0, headYaw = 0; bool opened = false, was = false; std::string praised; Hint kept;
    float shownFor[12] = {}; double seenAt[12] = {-99, -99, -99, -99, -99, -99, -99, -99, -99, -99, -99, -99}; int holdId = -1; double holdUntil = 0; bool wasSeen = false, sayIt = false; };
