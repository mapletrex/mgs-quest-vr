/* The headset side: OpenXR session, tracking and controllers, and drawing at the headset's full rate. */
#include "app.h"
#include "../../../../vr/bare.h"
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif
#define CHECK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { vrLog("failed %d: %s", r_, #x); return false; } } while (0)
typedef void (*TexMs)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei); typedef void (*RbMs)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
struct Eye { XrSwapchain chain{}; int w = 0, h = 0; std::vector<XrSwapchainImageOpenGLESKHR> images; std::vector<GLuint> fbo; GLuint depth = 0; };
struct App {
    android_app *android = nullptr; JNIEnv *env = nullptr; EGLDisplay display{}; EGLConfig config{}; EGLContext context{}, gameContext{}; EGLSurface surface{}, gameSurface{};
    XrInstance instance{}; XrSystemId system{}; XrSession session{}; XrSpace space{}; XrSessionState state = XR_SESSION_STATE_UNKNOWN; bool running = false, quit = false, floorSpace = false; std::vector<std::string> have;
    Eye eye[2]; XrActionSet set{}; XrAction gripPose{}, aimPose{}, stick{}, trigger{}, triggerTouch{}, squeeze{}, stickClick{}, primary{}, secondary{}, menu{}, haptic{}; XrPath hand[2]{}; XrSpace gripSpace[2]{}, aimSpace[2]{};
    Viewer viewer; TextPanel panel; std::string shown; double nextNote = 0; bool asked = false, started = false, hush = false; double nextCheck = 0, rumbleAt = 0;
    /* hands without controllers */
    struct { PFN_xrLocateHandJointsEXT locate = nullptr; XrHandTrackerEXT tracker[2]{}; XrResult (XRAPI_PTR *hint)(XrSession, int32_t) = nullptr; bool works = false, aim = false; int fast = -1; } hands; BareHands bare; XrTime when = 0;
    enum Wait { NONE, OFFER, HANDS_UP, PICK_UP } wait = NONE; double waitFrom = 0, clearFrom = 0, noHands = 0; float gone = 0; int offered = 0; bool wasBare = false; std::string card;
    bool has(const char *n) const { for (auto &e : have) if (e == n) return true; return false; } };

/* --- Android bits --- */
static bool storageAllowed(App &a) {
    jclass c = a.env->GetObjectClass(a.android->activity->clazz); jmethodID m = a.env->GetMethodID(c, "checkSelfPermission", "(Ljava/lang/String;)I"); jstring p = a.env->NewStringUTF("android.permission.WRITE_EXTERNAL_STORAGE");
    int r = a.env->CallIntMethod(a.android->activity->clazz, m, p); a.env->DeleteLocalRef(p); a.env->DeleteLocalRef(c); return r == 0; }
static void askStorage(App &a) {
    jclass c = a.env->GetObjectClass(a.android->activity->clazz); jmethodID m = a.env->GetMethodID(c, "requestPermissions", "([Ljava/lang/String;I)V"); jobjectArray v = a.env->NewObjectArray(2, a.env->FindClass("java/lang/String"), nullptr);
    a.env->SetObjectArrayElement(v, 0, a.env->NewStringUTF("android.permission.READ_EXTERNAL_STORAGE")); a.env->SetObjectArrayElement(v, 1, a.env->NewStringUTF("android.permission.WRITE_EXTERNAL_STORAGE"));
    a.env->CallVoidMethod(a.android->activity->clazz, m, v, 1); if (a.env->ExceptionCheck()) { a.env->ExceptionDescribe(); a.env->ExceptionClear(); } }
static void loadImage(App &a) {
    AAsset *f = AAssetManager_open(a.android->activity->assetManager, "game.elf", AASSET_MODE_STREAMING); if (!f) return;
    shared.image.resize(AAsset_getLength(f)); size_t n = 0; int r; while (n < shared.image.size() && (r = AAsset_read(f, &shared.image[n], shared.image.size() - n)) > 0) n += r;
    AAsset_close(f); if (n != shared.image.size()) shared.image.clear(); }

static bool initEgl(App &a) {
    a.display = eglGetDisplay(EGL_DEFAULT_DISPLAY); if (!eglInitialize(a.display, nullptr, nullptr)) return false;
    const EGLint cfg[] = {EGL_RENDERABLE_TYPE, 0x40, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_SAMPLES, 0, EGL_NONE}; EGLint n = 0; if (!eglChooseConfig(a.display, cfg, &a.config, 1, &n) || !n) return false;
    const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, 0x30FB, 2, EGL_NONE}, pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    a.context = eglCreateContext(a.display, a.config, EGL_NO_CONTEXT, ctx); a.gameContext = eglCreateContext(a.display, a.config, a.context, ctx); a.surface = eglCreatePbufferSurface(a.display, a.config, pb); a.gameSurface = eglCreatePbufferSurface(a.display, a.config, pb);
    if (!a.context || !a.gameContext || !eglMakeCurrent(a.display, a.surface, a.surface, a.context)) return false;
    vrLog("graphics: %s, %s", glGetString(GL_RENDERER), glGetString(GL_VERSION)); return true; }

/* --- controllers --- */
static bool initActions(App &a) {
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(si.actionSetName, "play"); strcpy(si.localizedActionSetName, "Play"); CHECK(xrCreateActionSet(a.instance, &si, &a.set));
    xrStringToPath(a.instance, "/user/hand/left", &a.hand[0]); xrStringToPath(a.instance, "/user/hand/right", &a.hand[1]);
    auto make = [&](XrAction &out, const char *name, const char *label, XrActionType type) { XrActionCreateInfo i{XR_TYPE_ACTION_CREATE_INFO}; strcpy(i.actionName, name); strcpy(i.localizedActionName, label); i.actionType = type; i.countSubactionPaths = 2; i.subactionPaths = a.hand; return xrCreateAction(a.set, &i, &out); };
    CHECK(make(a.gripPose, "hand", "Hand", XR_ACTION_TYPE_POSE_INPUT)); CHECK(make(a.aimPose, "aim", "Aim", XR_ACTION_TYPE_POSE_INPUT)); CHECK(make(a.stick, "stick", "Move and turn", XR_ACTION_TYPE_VECTOR2F_INPUT)); CHECK(make(a.trigger, "trigger", "Fire", XR_ACTION_TYPE_FLOAT_INPUT));
    CHECK(make(a.triggerTouch, "raise", "Raise weapon", XR_ACTION_TYPE_BOOLEAN_INPUT)); CHECK(make(a.squeeze, "grip", "Grab", XR_ACTION_TYPE_FLOAT_INPUT)); CHECK(make(a.stickClick, "quick", "Select on the big screen", XR_ACTION_TYPE_BOOLEAN_INPUT));
    CHECK(make(a.primary, "primary", "Action", XR_ACTION_TYPE_BOOLEAN_INPUT)); CHECK(make(a.secondary, "secondary", "Weapons and items", XR_ACTION_TYPE_BOOLEAN_INPUT)); CHECK(make(a.menu, "menu", "Pause and options", XR_ACTION_TYPE_BOOLEAN_INPUT)); CHECK(make(a.haptic, "buzz", "Vibration", XR_ACTION_TYPE_VIBRATION_OUTPUT));
    std::vector<XrActionSuggestedBinding> b; auto bind = [&](XrAction act, const char *path) { XrPath p; if (XR_SUCCEEDED(xrStringToPath(a.instance, path, &p))) b.push_back({act, p}); };
    for (int h = 0; h < 2; h++) { std::string u = h ? "/user/hand/right" : "/user/hand/left"; auto on = [&](XrAction act, const char *p) { bind(act, (u + p).c_str()); };
        on(a.gripPose, "/input/grip/pose"); on(a.aimPose, "/input/aim/pose"); on(a.stick, "/input/thumbstick"); on(a.trigger, "/input/trigger/value"); on(a.triggerTouch, "/input/trigger/touch"); on(a.squeeze, "/input/squeeze/value"); on(a.stickClick, "/input/thumbstick/click"); on(a.haptic, "/output/haptic");
        on(a.primary, h ? "/input/a/click" : "/input/x/click"); on(a.secondary, h ? "/input/b/click" : "/input/y/click"); }
    bind(a.menu, "/user/hand/left/input/menu/click");
    XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING}; xrStringToPath(a.instance, "/interaction_profiles/oculus/touch_controller", &s.interactionProfile); s.countSuggestedBindings = (uint32_t)b.size(); s.suggestedBindings = b.data(); CHECK(xrSuggestInteractionProfileBindings(a.instance, &s));
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; at.countActionSets = 1; at.actionSets = &a.set; CHECK(xrAttachSessionActionSets(a.session, &at));
    for (int h = 0; h < 2; h++) { XrActionSpaceCreateInfo c{XR_TYPE_ACTION_SPACE_CREATE_INFO}; c.subactionPath = a.hand[h]; c.poseInActionSpace.orientation.w = 1; c.action = a.gripPose; CHECK(xrCreateActionSpace(a.session, &c, &a.gripSpace[h])); c.action = a.aimPose; CHECK(xrCreateActionSpace(a.session, &c, &a.aimSpace[h])); }
    return true; }
static Pose toPose(const XrPosef &p) { return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}, {p.position.x, p.position.y, p.position.z}}; }
static void readControllers(App &a, XrTime time, Tracked &t) {
    XrActiveActionSet as{a.set, XR_NULL_PATH}; XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as; if (xrSyncActions(a.session, &si) != XR_SUCCESS) return;
    auto flt = [&](XrAction act, int h) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = act; g.subactionPath = a.hand[h]; XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; return XR_SUCCEEDED(xrGetActionStateFloat(a.session, &g, &s)) && s.isActive ? s.currentState : 0.f; };
    auto btn = [&](XrAction act, int h) { XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = act; g.subactionPath = a.hand[h]; XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; return XR_SUCCEEDED(xrGetActionStateBoolean(a.session, &g, &s)) && s.isActive && s.currentState; };
    for (int h = 0; h < 2; h++) {
        XrSpaceVelocity v{XR_TYPE_SPACE_VELOCITY}; XrSpaceLocation l{XR_TYPE_SPACE_LOCATION, &v}, m{XR_TYPE_SPACE_LOCATION}; const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (XR_SUCCEEDED(xrLocateSpace(a.gripSpace[h], a.space, time, &l)) && (l.locationFlags & need) == need && XR_SUCCEEDED(xrLocateSpace(a.aimSpace[h], a.space, time, &m)) && (m.locationFlags & need) == need) {
            t.handValid[h] = true; t.grip[h] = toPose(l.pose); t.aim[h] = toPose(m.pose); if (v.velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) t.velocity[h] = {v.linearVelocity.x, v.linearVelocity.y, v.linearVelocity.z}; }
        XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO}; g.action = a.stick; g.subactionPath = a.hand[h]; XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F}; if (XR_SUCCEEDED(xrGetActionStateVector2f(a.session, &g, &s)) && s.isActive) { t.stickX[h] = s.currentState.x; t.stickY[h] = s.currentState.y; }
        t.trigger[h] = flt(a.trigger, h); t.squeeze[h] = flt(a.squeeze, h); t.touch[h] = btn(a.triggerTouch, h); t.stickClick[h] = btn(a.stickClick, h); t.primary[h] = btn(a.primary, h); t.secondary[h] = btn(a.secondary, h); }
    t.menu = btn(a.menu, 0); }
/* --- hands without controllers. Lay them down and the headset sees your hands instead, if that is allowed in its settings. Never fatal: without it everything is as before. --- */
static void initHands(App &a) {
    if (!a.has(XR_EXT_HAND_TRACKING_EXTENSION_NAME)) { vrLog("hands: not offered by this headset"); return; }
    XrSystemHandTrackingPropertiesEXT can{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT}; XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES, &can}; if (XR_FAILED(xrGetSystemProperties(a.instance, a.system, &sp)) || !can.supportsHandTracking) { vrLog("hands: switched off"); return; }
    PFN_xrCreateHandTrackerEXT create = nullptr; xrGetInstanceProcAddr(a.instance, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction *)&create); xrGetInstanceProcAddr(a.instance, "xrLocateHandJointsEXT", (PFN_xrVoidFunction *)&a.hands.locate); if (!create || !a.hands.locate) return;
    XrHandTrackingDataSourceEXT seen = XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT; XrHandTrackingDataSourceInfoEXT src{XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT, nullptr, 1, &seen};      /* what the cameras see, not hands guessed from a controller */
    for (int h = 0; h < 2; h++) { XrHandTrackerCreateInfoEXT ci{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT}; ci.hand = h ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT; ci.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT; if (a.has(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME)) ci.next = &src; XrResult r = create(a.session, &ci, &a.hands.tracker[h]); if (XR_FAILED(r)) { vrLog("hands: %d", r); return; } }
    if (a.has("XR_META_hand_tracking_frequency_hint")) xrGetInstanceProcAddr(a.instance, "xrSetHandTrackingFrequencyHintMETA", (PFN_xrVoidFunction *)&a.hands.hint);
    a.hands.aim = a.has(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME); a.hands.works = true; vrLog("hands: ready%s", a.hands.hint ? ", fast on demand" : ""); }
static void readHands(App &a, XrTime time, double now, Tracked &t) {
    HandSample s[2]; bool controller[2] = {t.handValid[0], t.handValid[1]};
    if (a.hands.works && a.state == XR_SESSION_STATE_FOCUSED) for (int h = 0; h < 2; h++) {
        XrHandJointLocationEXT at[XR_HAND_JOINT_COUNT_EXT]; XrHandJointVelocityEXT v[XR_HAND_JOINT_COUNT_EXT]; memset(at, 0, sizeof at); memset(v, 0, sizeof v); XrHandTrackingAimStateFB aim{XR_TYPE_HAND_TRACKING_AIM_STATE_FB}; XrHandJointVelocitiesEXT vel{XR_TYPE_HAND_JOINT_VELOCITIES_EXT, a.hands.aim ? &aim : nullptr, XR_HAND_JOINT_COUNT_EXT, v}; XrHandJointLocationsEXT loc{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, &vel, XR_FALSE, XR_HAND_JOINT_COUNT_EXT, at};
        XrHandJointsLocateInfoEXT li{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT}; li.baseSpace = a.space; li.time = time; if (XR_FAILED(a.hands.locate(a.hands.tracker[h], &li, &loc)) || !loc.isActive) continue;
        const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT; bool whole = true; for (int i : {0, 5, 7, 10, 12, 15, 17, 20, 22, 25}) whole = whole && (at[i].locationFlags & need) == need; if (!whole) continue;
        s[h].active = true; s[h].sure = at[0].locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT; s[h].palm = toPose(at[0].pose); if (v[0].velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) { s[h].velocityKnown = true; s[h].velocity = {v[0].linearVelocity.x, v[0].linearVelocity.y, v[0].linearVelocity.z}; }
        for (int f = 0; f < 5; f++) { const int k = f ? 2 + f * 5 : 3, e = f ? 5 + f * 5 : 5; s[h].knuckle[f] = toPose(at[k].pose).p; s[h].tip[f] = toPose(at[e].pose).p; }
        if (a.hands.aim && aim.status & XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB) s[h].tip[0] = s[h].knuckle[0] + V3{0, 1, 0};      /* pinching with the palm to your face is for the headset itself */
        if (h == 0 && a.hands.aim && aim.status & XR_HAND_TRACKING_AIM_MENU_PRESSED_BIT_FB) t.menu = true; }
    a.bare.update(s, controller, now, t); }
/* A fist fight, and what your hands are at. The game holds still while you lay the controllers down, whenever your hands are out of sight, and until you have the
 * controllers back. Returns whether it has to wait. */
static void drawCard(App &a, const std::string &title, const std::string &text, const std::string &foot) {
    std::string all = title + text + foot; if (all == a.card) return; a.card = all; a.shown.clear(); TextPanel &p = a.panel; p.begin(0.015f, 0.03f, 0.03f, 0.95f); p.box(0, 0, (float)p.w, 6, 0xE8402C, 1); p.text((p.w - p.width(76, title)) / 2, 64, 76, 0xFFFFFF, title); float y = 210; size_t i = 0;
    while (i <= text.size()) { size_t e = text.find('\n', i); if (e == std::string::npos) e = text.size(); std::string l = text.substr(i, e - i); size_t c = l.find('|'); if (c == std::string::npos) p.text((p.w - p.width(42, l)) / 2, y, 42, 0xD8F4EC, l); else { p.text(500 - p.width(40, l.substr(0, c)), y, 40, 0xFFB45A, l.substr(0, c)); p.text(540, y, 40, 0xE6FFF6, l.substr(c + 1)); } y += 60; i = e + 1; }
    if (!foot.empty()) p.text((p.w - p.width(38, foot)) / 2, p.h - 92.f, 38, 0x7FD9C0, foot); p.end(); shared.menu.dirty = true; }
static bool hold(App &a, const Tracked &t, double now, float dt) {
    if (shared.stage != Stage::Running || a.state != XR_SESSION_STATE_FOCUSED) { a.gone = 0; return a.wait != App::NONE; } const RigFrame f = shared.rig.frame(now); const bool controller = (t.handValid[0] && !t.bare[0]) || (t.handValid[1] && !t.bare[1]), both = a.bare.seen(0) && a.bare.seen(1), can = a.hands.works && shared.settings.bareHands; const int duel = f.duel;
    if (a.hands.hint && a.hands.fast != (duel != 0)) { a.hands.fast = duel != 0; a.hands.hint(a.session, duel ? 2 : 1); }      /* follow quick hands, but only while it is worth its price */
    if (controller) a.wasBare = false; else if (both) a.wasBare = true;
    bool ready = false; switch (a.wait) {
    case App::NONE: { bool none = false; if (f.firstPerson && !shared.menu.open) { if (duel && controller && can && !(a.offered >> duel & 1)) { a.offered |= 1 << duel; a.wait = App::OFFER; a.waitFrom = now; a.clearFrom = 0; vrLog("duel %d: offered", duel); return true; }
            none = !controller && !(duel && both); } a.gone = none ? a.gone + dt : 0; if (a.gone > (duel ? 0.9f : a.wasBare ? 0.8f : 4.f)) { a.wait = duel && can ? App::HANDS_UP : App::PICK_UP; a.waitFrom = now; a.clearFrom = 0; a.gone = 0; vrLog("waiting for %s", a.wait == App::HANDS_UP ? "hands" : "a controller"); } return a.wait != App::NONE; }
    case App::OFFER: if (now - a.waitFrom > 0.6 && (t.primary[0] || t.primary[1])) { a.wait = App::NONE; vrLog("duel: with controllers"); return false; } ready = both; break;
    case App::HANDS_UP: ready = both || controller; break;
    case App::PICK_UP: ready = controller || (duel && both); break; }
    if (!ready || shared.menu.open) a.clearFrom = 0; else if (a.clearFrom == 0) a.clearFrom = now; else if (now - a.clearFrom > (controller ? 0.25 : 0.6)) { vrLog("%s", controller ? "controllers back" : "duel: bare hands"); a.wait = App::NONE; a.gone = 0; return false; }
    if (controller) a.noHands = now; else if (both) a.noHands = now;
    if (a.wait == App::OFFER && now - a.noHands > 5) drawCard(a, "MAN TO MAN", "Your hands are not seen yet.\n\nHold them up in front of you, in good light.\nHand tracking has to be allowed\nin the headset's own settings.", "Or pick up a controller and press A"); else if (a.wait == App::OFFER) drawCard(a, "MAN TO MAN", "Lay both controllers down and raise your fists.\nClear an arm's length around you first.\n\nFists up|you go for him\nPunch|as hard as you like\nBefore your face|you block\nStep or lean|you move that way\nHands down|the fight waits for you", controller ? "Or press A or X and keep the controllers" : "Raise your fists"); else if (a.wait == App::HANDS_UP) drawCard(a, "HANDS UP", "The fight waits for you.\n\nRaise both hands where you can see them,\nor pick up a controller.", ""); else drawCard(a, "CONTROLLERS", "Pick up your controllers to go on.", "");
    a.viewer.front = &a.panel; return true; }
static void buzz(App &a, int h, float strength, float seconds) {
    XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION}; v.amplitude = clampf(strength, 0, 1); v.duration = (XrDuration)(seconds * 1e9); v.frequency = XR_FREQUENCY_UNSPECIFIED; XrHapticActionInfo i{XR_TYPE_HAPTIC_ACTION_INFO}; i.action = a.haptic; i.subactionPath = a.hand[h]; xrApplyHapticFeedback(a.session, &i, (XrHapticBaseHeader *)&v); }

/* --- session --- */
static bool initXr(App &a) {
    PFN_xrInitializeLoaderKHR init = nullptr; CHECK(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction *)&init));
    XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR}; li.applicationVM = a.android->activity->vm; li.applicationContext = a.android->activity->clazz; CHECK(init((XrLoaderInitInfoBaseHeaderKHR *)&li));
    uint32_t n = 0; xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr); std::vector<XrExtensionProperties> all(n, {XR_TYPE_EXTENSION_PROPERTIES}); xrEnumerateInstanceExtensionProperties(nullptr, n, &n, all.data());
    std::vector<const char *> on; auto want = [&](const char *e) { for (auto &x : all) if (!strcmp(x.extensionName, e)) { on.push_back(e); a.have.push_back(e); return; } };
    want(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME); want(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME); want(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME); want(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME); want("XR_EXT_local_floor"); want(XR_EXT_HAND_TRACKING_EXTENSION_NAME); want(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME); want(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME); want("XR_META_hand_tracking_frequency_hint"); want(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME);
    XrInstanceCreateInfoAndroidKHR droid{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR}; droid.applicationVM = a.android->activity->vm; droid.applicationActivity = a.android->activity->clazz;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO}; ci.next = &droid; strcpy(ci.applicationInfo.applicationName, "Snake VR"); ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34); ci.enabledExtensionCount = (uint32_t)on.size(); ci.enabledExtensionNames = on.data(); CHECK(xrCreateInstance(&ci, &a.instance));
    XrSystemGetInfo sg{XR_TYPE_SYSTEM_GET_INFO}; sg.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY; CHECK(xrGetSystem(a.instance, &sg, &a.system));
    PFN_xrGetOpenGLESGraphicsRequirementsKHR rq = nullptr; CHECK(xrGetInstanceProcAddr(a.instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&rq)); XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR}; CHECK(rq(a.instance, a.system, &req));
    XrGraphicsBindingOpenGLESAndroidKHR bind{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR}; bind.display = a.display; bind.config = a.config; bind.context = a.context; XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO}; si.next = &bind; si.systemId = a.system; CHECK(xrCreateSession(a.instance, &si, &a.session));
    /* Floor-level space that follows the headset's own recentering, if there is one. */
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; rs.poseInReferenceSpace.orientation.w = 1; bool ok = false;
    if (a.has("XR_EXT_local_floor")) { rs.referenceSpaceType = (XrReferenceSpaceType)1000426000; ok = XR_SUCCEEDED(xrCreateReferenceSpace(a.session, &rs, &a.space)); }
    if (!ok) { rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE; ok = XR_SUCCEEDED(xrCreateReferenceSpace(a.session, &rs, &a.space)); }
    if (!ok) { rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; rs.poseInReferenceSpace.position.y = -1.6f; CHECK(xrCreateReferenceSpace(a.session, &rs, &a.space)); }
    XrViewConfigurationView vc[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}}; CHECK(xrEnumerateViewConfigurationViews(a.instance, a.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, vc));
    n = 0; xrEnumerateSwapchainFormats(a.session, 0, &n, nullptr); std::vector<int64_t> fmt(n); xrEnumerateSwapchainFormats(a.session, n, &n, fmt.data()); const char *gx = (const char *)glGetString(GL_EXTENSIONS); bool raw = strstr(gx, "GL_EXT_sRGB_write_control");
    int64_t use = GL_RGBA8; for (int64_t f : fmt) if (f == GL_SRGB8_ALPHA8 && raw) use = f;                     /* PS1 colours are already display colours: store them unchanged */
    if (use == GL_SRGB8_ALPHA8) glDisable(GL_FRAMEBUFFER_SRGB_EXT);
    TexMs texMs = strstr(gx, "GL_EXT_multisampled_render_to_texture") ? (TexMs)eglGetProcAddress("glFramebufferTexture2DMultisampleEXT") : nullptr; RbMs rbMs = texMs ? (RbMs)eglGetProcAddress("glRenderbufferStorageMultisampleEXT") : nullptr; vrLog("colour format %llx, smoothing %s", (long long)use, texMs && rbMs ? "4x" : "off");
    for (int e = 0; e < 2; e++) { Eye &y = a.eye[e]; float scale = 1.2f; y.w = std::min<int>((int)(vc[e].recommendedImageRectWidth * scale) & ~15, vc[e].maxImageRectWidth); y.h = std::min<int>((int)(vc[e].recommendedImageRectHeight * scale) & ~15, vc[e].maxImageRectHeight);
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO}; sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT; sc.format = use; sc.sampleCount = 1; sc.width = y.w; sc.height = y.h; sc.faceCount = sc.arraySize = sc.mipCount = 1; CHECK(xrCreateSwapchain(a.session, &sc, &y.chain));
        n = 0; CHECK(xrEnumerateSwapchainImages(y.chain, 0, &n, nullptr)); y.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR}); CHECK(xrEnumerateSwapchainImages(y.chain, n, &n, (XrSwapchainImageBaseHeader *)y.images.data()));
        glGenRenderbuffers(1, &y.depth); glBindRenderbuffer(GL_RENDERBUFFER, y.depth); if (texMs && rbMs) rbMs(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, y.w, y.h); else glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, y.w, y.h);
        y.fbo.resize(n); glGenFramebuffers((GLsizei)n, y.fbo.data()); for (uint32_t i = 0; i < n; i++) { glBindFramebuffer(GL_FRAMEBUFFER, y.fbo[i]); if (texMs && rbMs) texMs(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, y.images[i].image, 0, 4); else glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, y.images[i].image, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, y.depth); if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) vrLog("eye buffer %u incomplete", i); } }
    vrLog("eye buffers %dx%d", a.eye[0].w, a.eye[0].h); initHands(a); return initActions(a); }
static void sessionStarted(App &a) {
    /* The game moves 30 times a second, so 90 pictures a second shows every step for the same length of time. */
    PFN_xrRequestDisplayRefreshRateFB rate = nullptr; if (a.has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME) && XR_SUCCEEDED(xrGetInstanceProcAddr(a.instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction *)&rate)) && rate) vrLog("90 Hz: %d", rate(a.session, 90));
    PFN_xrPerfSettingsSetPerformanceLevelEXT perf = nullptr; if (a.has(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME) && XR_SUCCEEDED(xrGetInstanceProcAddr(a.instance, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction *)&perf)) && perf) { perf(a.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT); perf(a.session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT); }
    PFN_xrSetAndroidApplicationThreadKHR th = nullptr; if (a.has(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME) && XR_SUCCEEDED(xrGetInstanceProcAddr(a.instance, "xrSetAndroidApplicationThreadKHR", (PFN_xrVoidFunction *)&th)) && th) th(a.session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, gettid()); }

static void loadPads(App &a) {
    for (int h = 0; h < 2; h++) { AAsset *f = AAssetManager_open(a.android->activity->assetManager, h ? "controllers/right.glb" : "controllers/left.glb", AASSET_MODE_BUFFER); bool ok = f && a.viewer.pad[h].load(AAsset_getBuffer(f), AAsset_getLength(f)); vrLog("controller model %d: %s", h, ok ? "ready" : "missing"); if (f) AAsset_close(f); } }
/* Messages, the options panel, and the start of the game thread. */
static void look(App &a, const Tracked &t, double now) {
    Stage st = shared.stage; bool changed = shared.menu.update(t, shared.settings, now);
    if (changed) saveSettings(shared.settings, shared.home + "/settings.txt");
    shared.rig.set(shared.settings, shared.menu.menuTap()); a.viewer.vignette = shared.settings.vignette; a.viewer.labels = shared.settings.labels; a.viewer.prompts = shared.settings.prompts; a.viewer.optionsOpen = shared.menu.open; shared.world.showBody = shared.settings.showBody; a.viewer.gameRunning = st == Stage::Running || st == Stage::Stopped;
    if (!a.started && now > a.nextCheck) { a.nextCheck = now + 0.5;
        if (storageAllowed(a)) { a.started = true; mkdir(shared.home.c_str(), 0755); loadSettings(shared.settings, shared.home + "/settings.txt"); a.viewer.guide.lesson = shared.settings.lesson; a.viewer.guide.tips = shared.settings.tips; shared.menu.dirty = true; loadImage(a); startGame(a.display, a.gameContext, a.gameSurface, {"/sdcard/Download", shared.home, "/sdcard/Documents", "/sdcard/Android/data/com.mapletrex.mgsvr/files"}); }
        else { if (!a.asked) { a.asked = true; askStorage(a); } shared.say(Stage::NeedPermission, "Please allow access to files.\n\nThe app needs it to read your game discs\nand to keep your saved games."); } }
    if (t.primary[0] || t.primary[1] || t.pinch[0] || t.pinch[1]) shared.startTap = true;
    if (shared.menu.open) { if (shared.menu.dirty) { shared.menu.draw(a.panel, shared.settings); a.shown.clear(); } a.viewer.front = &a.panel; }
    else if (st != Stage::Running) { std::string m = shared.said(); if (m != a.shown) { a.shown = m; a.panel.begin(0.015f, 0.05f, 0.045f, 0.94f); a.panel.box(0, 0, (float)a.panel.w, 5, 0x3FE0B0, 1); float y = 60; size_t i = 0; while (i <= m.size()) { size_t e = m.find('\n', i); if (e == std::string::npos) e = m.size(); a.panel.text(60, y, 44, 0xE6FFF6, m.substr(i, e - i)); y += 54; i = e + 1; } a.panel.end(); shared.menu.dirty = true; } a.viewer.front = &a.panel; }
    else a.viewer.front = nullptr;
    if (a.started && (a.viewer.guide.lesson != shared.settings.lesson || a.viewer.guide.tips != shared.settings.tips)) { shared.settings.lesson = a.viewer.guide.lesson; shared.settings.tips = a.viewer.guide.tips; saveSettings(shared.settings, shared.home + "/settings.txt"); shared.menu.dirty = true; }      /* the walkthrough goes on where it stopped */
    { static int seen = 0; int n = shared.caughtCount; if (n != seen) { if (!seen) a.viewer.guide.notice(std::string("Caught a problem, keep playing: ") + shared.caught, now + 12); seen = n; } }
    { static int far_ = 0; RigFrame f = shared.rig.frame(now); if (f.limited / 200 != far_ / 200 || (f.limited && !far_)) vrLog("[odd] view held back %d times: him %.2f %.2f %.2f eye %.2f head %.2f %.2f %.2f", f.limited, f.body.x, f.foot, f.body.z, f.eyeAbove, t.head.p.x, t.head.p.y, t.head.p.z); far_ = f.limited; }
    if (now > a.nextNote && st == Stage::Running) { a.nextNote = now + 5; RigFrame f = shared.rig.frame(now); vrLog("[play] flags %x ask %x weapon %d item %d stance %d/%d at %.2f %.2f %.2f speed %.2f eye %.2f foot %.2f out %.2f sticks %.2f %.2f / %.2f %.2f grips %.2f %.2f head %.2f", f.flags, f.ask, f.weapon, f.item, f.bodyStance, f.stance, f.body.x, f.body.y, f.body.z, length(f.travel), f.eyeAbove, f.foot, f.outside, t.stickX[0], t.stickY[0], t.stickX[1], t.stickY[1], t.squeeze[0], t.squeeze[1], t.head.p.y); }      /* for finding out what went wrong */
    /* vibration: weapon kick and hits from what happened, everything else from the game's own rumble */
    bool both = false; float p = shared.rig.takePulse(both); int m = shared.rig.main(); if (p > 0) { buzz(a, m, p, 0.06f); if (both) buzz(a, 1 - m, p, 0.12f); a.rumbleAt = now + 0.06; }
    for (int h = 0; h < 2; h++) if (float k = shared.rig.takeTouch(h); k > 0) { buzz(a, h, k, k > 0.6f ? 0.035f : 0.015f); a.rumbleAt = std::max(a.rumbleAt, now + 0.04); }      /* a click, an edge */
    float r = shared.paused ? 0 : shared.rumble.load(); if (r > 0.02f && now >= a.rumbleAt) { a.rumbleAt = now + 0.045; buzz(a, 0, r * 0.6f, 0.06f); buzz(a, 1, r * 0.6f, 0.06f); } }

static bool frame(App &a) {
    XrFrameState fs{XR_TYPE_FRAME_STATE}; CHECK(xrWaitFrame(a.session, nullptr, &fs)); CHECK(xrBeginFrame(a.session, nullptr));
    XrCompositionLayerProjectionView pv[2]{}; XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION}; bool drawn = false;
    if (fs.shouldRender) {
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO}; li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; li.displayTime = fs.predictedDisplayTime; li.space = a.space; XrViewState vs{XR_TYPE_VIEW_STATE}; XrView v[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t n = 0; CHECK(xrLocateViews(a.session, &li, &vs, 2, &n, v));
        if ((vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
            Tracked t; Pose e[2] = {toPose(v[0].pose), toPose(v[1].pose)}; t.headValid = vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT; t.head = {e[0].q, (e[0].p + e[1].p) * 0.5f}; double now = appNow(); if (a.state == XR_SESSION_STATE_FOCUSED) readControllers(a, fs.predictedDisplayTime, t); readHands(a, fs.predictedDisplayTime, now, t);
            static double before = now; const float dt = clampf(float(now - before), 0, 0.1f); before = now; look(a, t, now); const bool waits = hold(a, t, now, dt); if (!waits) a.card.clear(); setPaused(shared.menu.open || waits || a.state != XR_SESSION_STATE_FOCUSED);
            Tracked play = t; bool any = t.primary[0] || t.primary[1] || t.secondary[0] || t.secondary[1] || t.trigger[0] > 0.3f || t.trigger[1] > 0.3f; if (shared.menu.open || waits) a.hush = true; else if (!any) a.hush = false;      /* the press that closes the panel is not for Snake */
            if (a.hush) { play.trigger[0] = play.trigger[1] = play.squeeze[0] = play.squeeze[1] = 0; for (int i = 0; i < 2; i++) { play.stickX[i] = play.stickY[i] = 0; play.touch[i] = play.primary[i] = play.secondary[i] = play.stickClick[i] = false; } }
            play.menu = false; shared.rig.sample(play, now); a.viewer.begin(now, t);
            for (int i = 0; i < 2; i++) { Eye &y = a.eye[i]; uint32_t k = 0; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO}; CHECK(xrAcquireSwapchainImage(y.chain, &ai, &k)); XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = XR_INFINITE_DURATION; CHECK(xrWaitSwapchainImage(y.chain, &wi));
                glBindFramebuffer(GL_FRAMEBUFFER, y.fbo[k]); glViewport(0, 0, y.w, y.h); a.viewer.eye(e[i], {v[i].fov.angleLeft, v[i].fov.angleRight, v[i].fov.angleUp, v[i].fov.angleDown});
                const GLenum drop = GL_DEPTH_ATTACHMENT; glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &drop); XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; CHECK(xrReleaseSwapchainImage(y.chain, &ri));
                pv[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}; pv[i].pose = v[i].pose; pv[i].fov = v[i].fov; pv[i].subImage.swapchain = y.chain; pv[i].subImage.imageRect.extent = {y.w, y.h}; }
            drawn = true; } }
    layer.space = a.space; layer.viewCount = 2; layer.views = pv; const XrCompositionLayerBaseHeader *layers[] = {(XrCompositionLayerBaseHeader *)&layer};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO}; end.displayTime = fs.predictedDisplayTime; end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; end.layerCount = drawn ? 1 : 0; end.layers = drawn ? layers : nullptr; CHECK(xrEndFrame(a.session, &end)); return true; }
static void events(App &a) {
    XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(a.instance, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) { a.state = ((XrEventDataSessionStateChanged *)&ev)->state; vrLog("session state %d", a.state);
            if (a.state == XR_SESSION_STATE_READY) { XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; a.running = XR_SUCCEEDED(xrBeginSession(a.session, &bi)); sessionStarted(a); }
            else if (a.state == XR_SESSION_STATE_STOPPING) { a.running = false; setPaused(true); xrEndSession(a.session); }
            else if (a.state == XR_SESSION_STATE_EXITING || a.state == XR_SESSION_STATE_LOSS_PENDING) a.quit = true; }
        else if (ev.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) { shared.rig.recenter(); a.viewer.recenter(); }
        ev = {XR_TYPE_EVENT_DATA_BUFFER}; } }
void android_main(android_app *android) {
    static App a; a.android = android; android->activity->vm->AttachCurrentThread(&a.env, nullptr); shared.home = "/sdcard/MGSVR"; setpriority(PRIO_PROCESS, 0, -8);
    bool ok = initEgl(a) && initXr(a);
    if (ok) { shared.world.initRender(); a.viewer.init(&shared.gpu, &shared.world, &shared.rig); a.panel.init(1200, 960); a.viewer.initText(); loadPads(a);
        shared.menu.onRecenter = [] { shared.rig.recenter(); a.viewer.recenter(); }; shared.menu.onQuit = [] { a.quit = true; }; shared.menu.onUnstick = [] { shared.rig.unstick(); shared.rig.recenter(); }; shared.menu.report = [] { return shared.reportText(); }; shared.menu.onPractice = [] { a.viewer.guide.lesson = a.viewer.guide.tips = 0; }; }
    else { vrLog("startup failed"); ANativeActivity_finish(android->activity); }
    while (!android->destroyRequested) {
        int ev; android_poll_source *src = nullptr; int timeout = ok && a.running ? 0 : 50; while (ALooper_pollOnce(timeout, nullptr, &ev, (void **)&src) >= 0) { if (src) src->process(android, src); timeout = 0; }
        if (!ok) continue;
        events(a); if (a.running && !a.quit && !frame(a)) a.quit = true;
        if (a.quit) { setPaused(true); ANativeActivity_finish(android->activity); for (int i = 0; i < 40 && !android->destroyRequested; i++) { if (ALooper_pollOnce(50, nullptr, &ev, (void **)&src) >= 0 && src) src->process(android, src); } break; } }
    _exit(0); }                                               /* the game thread cannot be wound down piece by piece */
