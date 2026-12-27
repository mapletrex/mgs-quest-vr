/* Finds the player's own disc images on the headset. */
#pragma once
#include <functional>
#include <string>
#include <vector>
struct DiscSet { std::string cue[2]; std::vector<std::string> notes; };      /* disc 1 and 2, as .cue files the game can open */
/* Looks through folders (and .zip files, which are unpacked into work/discs). progress(text) is called while it works. */
DiscSet findDiscs(const std::vector<std::string> &folders, const std::string &work, const std::function<void(const std::string &)> &progress);
int discNumber(const std::string &bin);                                       /* 1, 2, 3 (VR disc) or 0 */
