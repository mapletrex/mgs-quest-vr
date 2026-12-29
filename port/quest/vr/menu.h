/* The options panel (hold the left Menu button) and where options are kept. */
#pragma once
#include "rig.h"
#include "text.h"
#include <functional>
#include <string>
struct Settings : RigSettings { bool vignette = false, prompts = true, showBody = true; int labels = 2, lesson = 0, tips = 0, revision = 7; };
bool loadSettings(Settings &s, const std::string &file); void saveSettings(const Settings &s, const std::string &file);
class Menu {
public:
    bool open = false; std::function<void()> onRecenter, onQuit, onPractice, onUnstick; std::function<std::string()> report;
    /* Returns true when an option changed. Call once per headset frame, also while closed (it watches the Menu button). */
    bool update(const Tracked &t, Settings &s, double now);
    bool menuTap();                                            /* a short press of Menu: pass it to the game as Start */
    void draw(TextPanel &p, const Settings &s);
    void showControls() { help = dirty = true; }
    bool dirty = true;                                         /* needs drawing again */
private:
    int row = 0, top = 0, tapFrames = 0; double pressed = -1, repeat = 0; bool held = false, ate = false, select = true, back = true, help = false, telling = false; std::string told; };
