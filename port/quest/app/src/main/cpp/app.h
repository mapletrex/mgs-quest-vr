#pragma once
#include "../../../../vr/menu.h"
#include "../../../../vr/view.h"
#include <EGL/egl.h>
#include <atomic>
#include <string>
#include <vector>
/* What the game thread tells the headset loop to show. */
enum class Stage { Starting, NeedPermission, Searching, NoDiscs, NoGame, Running, Stopped };
struct Shared {
    std::mutex reportLock; std::vector<std::string> report; std::string reportText(); char caught[128] = {}; std::atomic<int> caughtCount{0};
    Gpu2D gpu; World world; Rig rig; Settings settings; Menu menu;
    std::atomic<Stage> stage{Stage::Starting}; std::atomic<bool> paused{true}; std::atomic<float> rumble{0}; std::atomic<bool> startTap{false};
    std::string home, message; std::mutex text; std::vector<unsigned char> image;
    void say(Stage s, const std::string &m) { std::lock_guard<std::mutex> g(text); message = m; stage = s; }
    std::string said() { std::lock_guard<std::mutex> g(text); return message; } };
extern Shared shared;
double appNow();                                                         /* seconds, never stops */
void startGame(EGLDisplay d, EGLContext c, EGLSurface s, std::vector<std::string> folders);   /* own GL context, shared with the headset's */
void setPaused(bool p);
