// Hand-tracking test: a floor grid for 6DoF and a cube on every tracked hand joint.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cmath>
#include <cstring>
#include <unistd.h>
#include <vector>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "handtest", __VA_ARGS__)
#define CHECK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { LOG("failed %d: %s", r_, #x); return false; } } while (0)

struct Mat { float m[16]; };  // column-major

static Mat mul(const Mat& a, const Mat& b) {
    Mat r{};
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            for (int k = 0; k < 4; k++) r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
    return r;
}
static Mat fromPose(const XrPosef& p) {
    float x = p.orientation.x, y = p.orientation.y, z = p.orientation.z, w = p.orientation.w;
    return {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
             2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
             2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
             p.position.x, p.position.y, p.position.z, 1}};
}
static Mat viewFromPose(const XrPosef& p) {  // inverse of a rigid transform
    Mat t = fromPose(p), r{};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.m[j * 4 + i] = t.m[i * 4 + j];
    for (int i = 0; i < 3; i++)
        r.m[12 + i] = -(r.m[i] * p.position.x + r.m[4 + i] * p.position.y + r.m[8 + i] * p.position.z);
    r.m[15] = 1;
    return r;
}
static Mat projection(const XrFovf& f, float n, float fa) {
    float l = tanf(f.angleLeft), r = tanf(f.angleRight), u = tanf(f.angleUp), d = tanf(f.angleDown);
    return {{2 / (r - l), 0, 0, 0, 0, 2 / (u - d), 0, 0,
             (r + l) / (r - l), (u + d) / (u - d), -(fa + n) / (fa - n), -1,
             0, 0, -2 * fa * n / (fa - n), 0}};
}

struct Eye {
    XrSwapchain chain{};
    int32_t w = 0, h = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint fbo = 0, depth = 0;
};

struct App {
    android_app* android = nullptr;
    EGLDisplay display{};
    EGLConfig config{};
    EGLContext context{};
    EGLSurface surface{};
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSpace space{};
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false, quit = false;
    std::vector<Eye> eyes;
    XrHandTrackerEXT hands[2]{};
    PFN_xrLocateHandJointsEXT locateHands = nullptr;
    GLuint program = 0, vao = 0;
    GLint uMvp = -1, uColor = -1;
};

static bool initEgl(App& a) {
    a.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(a.display, nullptr, nullptr)) return false;
    const EGLint cfg[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(a.display, cfg, &a.config, 1, &n) || n == 0) return false;
    const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    a.context = eglCreateContext(a.display, a.config, EGL_NO_CONTEXT, ctx);
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    a.surface = eglCreatePbufferSurface(a.display, a.config, pb);
    return eglMakeCurrent(a.display, a.surface, a.surface, a.context);
}

static GLuint shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

static void initScene(App& a) {
    a.program = glCreateProgram();
    glAttachShader(a.program, shader(GL_VERTEX_SHADER,
        "#version 300 es\nlayout(location=0) in vec3 p; uniform mat4 mvp; out float s;\n"
        "void main(){ s = 0.7 + 0.3 * (p.y + 0.5) - 0.15 * (p.x + 0.5); gl_Position = mvp * vec4(p,1.0); }"));
    glAttachShader(a.program, shader(GL_FRAGMENT_SHADER,
        "#version 300 es\nprecision mediump float; in float s; uniform vec3 color; out vec4 o;\n"
        "void main(){ o = vec4(color * s, 1.0); }"));
    glLinkProgram(a.program);
    a.uMvp = glGetUniformLocation(a.program, "mvp");
    a.uColor = glGetUniformLocation(a.program, "color");
    static const float v[] = {-.5f, -.5f, -.5f, .5f, -.5f, -.5f, .5f, .5f, -.5f, -.5f, .5f, -.5f,
                              -.5f, -.5f, .5f,  .5f, -.5f, .5f,  .5f, .5f, .5f,  -.5f, .5f, .5f};
    static const uint16_t i[] = {0, 1, 2, 0, 2, 3, 5, 4, 7, 5, 7, 6, 4, 0, 3, 4, 3, 7,
                                 1, 5, 6, 1, 6, 2, 3, 2, 6, 3, 6, 7, 4, 5, 1, 4, 1, 0};
    GLuint vbo, ibo;
    glGenVertexArrays(1, &a.vao);
    glBindVertexArray(a.vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glGenBuffers(1, &ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(i), i, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindVertexArray(0);
}

static bool initXr(App& a) {
    PFN_xrInitializeLoaderKHR initLoader = nullptr;
    CHECK(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&initLoader));
    XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
    loader.applicationVM = a.android->activity->vm;
    loader.applicationContext = a.android->activity->clazz;
    CHECK(initLoader((XrLoaderInitInfoBaseHeaderKHR*)&loader));

    const char* exts[] = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
                          XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, XR_EXT_HAND_TRACKING_EXTENSION_NAME};
    XrInstanceCreateInfoAndroidKHR droid{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    droid.applicationVM = a.android->activity->vm;
    droid.applicationActivity = a.android->activity->clazz;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    ci.next = &droid;
    strcpy(ci.applicationInfo.applicationName, "MGS VR Hand Test");
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
    ci.enabledExtensionCount = 3;
    ci.enabledExtensionNames = exts;
    CHECK(xrCreateInstance(&ci, &a.instance));

    XrSystemGetInfo sys{XR_TYPE_SYSTEM_GET_INFO};
    sys.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    CHECK(xrGetSystem(a.instance, &sys, &a.system));

    PFN_xrGetOpenGLESGraphicsRequirementsKHR reqs = nullptr;
    CHECK(xrGetInstanceProcAddr(a.instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction*)&reqs));
    XrGraphicsRequirementsOpenGLESKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    CHECK(reqs(a.instance, a.system, &req));

    XrGraphicsBindingOpenGLESAndroidKHR bind{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    bind.display = a.display;
    bind.config = a.config;
    bind.context = a.context;
    XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO};
    si.next = &bind;
    si.systemId = a.system;
    CHECK(xrCreateSession(a.instance, &si, &a.session));

    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;  // origin on the floor
    rs.poseInReferenceSpace.orientation.w = 1;
    if (XR_FAILED(xrCreateReferenceSpace(a.session, &rs, &a.space))) {
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        rs.poseInReferenceSpace.position.y = -1.6f;
        CHECK(xrCreateReferenceSpace(a.session, &rs, &a.space));
    }

    uint32_t count = 0;
    XrViewConfigurationView views[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    CHECK(xrEnumerateViewConfigurationViews(a.instance, a.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &count, views));

    a.eyes.resize(2);
    for (int e = 0; e < 2; e++) {
        Eye& eye = a.eyes[e];
        eye.w = views[e].recommendedImageRectWidth;
        eye.h = views[e].recommendedImageRectHeight;
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        sc.format = GL_SRGB8_ALPHA8;
        sc.sampleCount = 1;
        sc.width = eye.w;
        sc.height = eye.h;
        sc.faceCount = sc.arraySize = sc.mipCount = 1;
        CHECK(xrCreateSwapchain(a.session, &sc, &eye.chain));
        uint32_t n = 0;
        CHECK(xrEnumerateSwapchainImages(eye.chain, 0, &n, nullptr));
        eye.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        CHECK(xrEnumerateSwapchainImages(eye.chain, n, &n, (XrSwapchainImageBaseHeader*)eye.images.data()));
        glGenFramebuffers(1, &eye.fbo);
        glGenRenderbuffers(1, &eye.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, eye.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, eye.w, eye.h);
    }

    // Hand tracking is optional: the grid still shows if it is unavailable.
    PFN_xrCreateHandTrackerEXT create = nullptr;
    xrGetInstanceProcAddr(a.instance, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction*)&create);
    xrGetInstanceProcAddr(a.instance, "xrLocateHandJointsEXT", (PFN_xrVoidFunction*)&a.locateHands);
    for (int h = 0; h < 2 && create; h++) {
        XrHandTrackerCreateInfoEXT hi{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
        hi.hand = h == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT;
        hi.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
        XrResult r = create(a.session, &hi, &a.hands[h]);
        if (XR_FAILED(r)) LOG("hand tracker %d failed: %d", h, r);
    }
    return true;
}

static void cube(const App& a, const Mat& vp, const XrPosef& pose, float sx, float sy, float sz,
                 float r, float g, float b) {
    Mat scale{{sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0, 0, 0, 1}};
    Mat mvp = mul(vp, mul(fromPose(pose), scale));
    glUniformMatrix4fv(a.uMvp, 1, GL_FALSE, mvp.m);
    glUniform3f(a.uColor, r, g, b);
    glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_SHORT, nullptr);
}

static bool renderEye(App& a, Eye& eye, const XrView& view,
                      const XrHandJointLocationEXT joints[2][XR_HAND_JOINT_COUNT_EXT], const bool active[2]) {
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    CHECK(xrAcquireSwapchainImage(eye.chain, &ai, &index));
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    CHECK(xrWaitSwapchainImage(eye.chain, &wi));

    glBindFramebuffer(GL_FRAMEBUFFER, eye.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, eye.images[index].image, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, eye.depth);
    glViewport(0, 0, eye.w, eye.h);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.005f, 0.01f, 0.02f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(a.program);
    glBindVertexArray(a.vao);
    Mat vp = mul(projection(view.fov, 0.02f, 50), viewFromPose(view.pose));

    XrPosef p{{0, 0, 0, 1}, {0, 0, 0}};
    for (int i = -5; i <= 5; i++) {
        p.position = {(float)i, 0, 0};
        cube(a, vp, p, 0.01f, 0.005f, 10, 0.05f, 0.35f, 0.15f);
        p.position = {0, 0, (float)i};
        cube(a, vp, p, 10, 0.005f, 0.01f, 0.05f, 0.35f, 0.15f);
    }
    for (int h = 0; h < 2; h++) {
        if (!active[h]) continue;
        for (const auto& j : joints[h]) {
            if (!(j.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) continue;
            XrPosef jp = j.pose;
            if (!(j.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) jp.orientation = {0, 0, 0, 1};
            float s = j.radius > 0 ? j.radius * 1.6f : 0.012f;
            cube(a, vp, jp, s, s, s, h == 0 ? 0.2f : 0.9f, 0.5f, h == 0 ? 0.9f : 0.2f);
        }
    }
    glBindVertexArray(0);
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    CHECK(xrReleaseSwapchainImage(eye.chain, &ri));
    return true;
}

static bool frame(App& a) {
    XrFrameState fs{XR_TYPE_FRAME_STATE};
    CHECK(xrWaitFrame(a.session, nullptr, &fs));
    CHECK(xrBeginFrame(a.session, nullptr));

    XrCompositionLayerProjectionView pv[2]{};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    bool draw = false;
    if (fs.shouldRender) {
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
        li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime = fs.predictedDisplayTime;
        li.space = a.space;
        XrViewState vs{XR_TYPE_VIEW_STATE};
        XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        uint32_t n = 0;
        CHECK(xrLocateViews(a.session, &li, &vs, 2, &n, views));
        const XrViewStateFlags need = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
        if ((vs.viewStateFlags & need) == need) {
            XrHandJointLocationEXT joints[2][XR_HAND_JOINT_COUNT_EXT]{};
            bool active[2] = {false, false};
            for (int h = 0; h < 2; h++) {
                if (!a.hands[h] || !a.locateHands) continue;
                XrHandJointsLocateInfoEXT hl{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
                hl.baseSpace = a.space;
                hl.time = fs.predictedDisplayTime;
                XrHandJointLocationsEXT locs{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
                locs.jointCount = XR_HAND_JOINT_COUNT_EXT;
                locs.jointLocations = joints[h];
                active[h] = XR_SUCCEEDED(a.locateHands(a.hands[h], &hl, &locs)) && locs.isActive;
            }
            draw = true;
            for (int e = 0; e < 2; e++) {
                Eye& eye = a.eyes[e];
                if (!renderEye(a, eye, views[e], joints, active)) return false;
                pv[e] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
                pv[e].pose = views[e].pose;
                pv[e].fov = views[e].fov;
                pv[e].subImage.swapchain = eye.chain;
                pv[e].subImage.imageRect.extent = {eye.w, eye.h};
            }
        }
    }
    layer.space = a.space;
    layer.viewCount = 2;
    layer.views = pv;
    const XrCompositionLayerBaseHeader* layers[] = {(XrCompositionLayerBaseHeader*)&layer};
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = fs.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount = draw ? 1 : 0;
    end.layers = draw ? layers : nullptr;
    CHECK(xrEndFrame(a.session, &end));
    return true;
}

static void pollXr(App& a) {
    XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(a.instance, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            a.state = ((XrEventDataSessionStateChanged*)&ev)->state;
            if (a.state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                a.running = XR_SUCCEEDED(xrBeginSession(a.session, &bi));
            } else if (a.state == XR_SESSION_STATE_STOPPING) {
                a.running = false;
                xrEndSession(a.session);
            } else if (a.state == XR_SESSION_STATE_EXITING || a.state == XR_SESSION_STATE_LOSS_PENDING) {
                a.quit = true;
            }
        }
        ev = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

void android_main(android_app* android) {
    JNIEnv* env = nullptr;
    android->activity->vm->AttachCurrentThread(&env, nullptr);
    App a;
    a.android = android;
    bool ok = initEgl(a);
    if (ok) { initScene(a); ok = initXr(a); }
    if (!ok) { LOG("startup failed"); ANativeActivity_finish(android->activity); }

    while (!android->destroyRequested) {
        int events;
        android_poll_source* source;
        int timeout = (ok && a.running) ? 0 : 100;
        while (ALooper_pollOnce(timeout, nullptr, &events, (void**)&source) >= 0) {
            if (source) source->process(android, source);
            timeout = 0;
        }
        if (!ok || a.quit) continue;
        pollXr(a);
        if (a.quit || (a.running && !frame(a))) {
            a.quit = true;
            ANativeActivity_finish(android->activity);
        }
    }
    if (a.instance) xrDestroyInstance(a.instance);  // also destroys child handles
    if (a.display) {
        eglMakeCurrent(a.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (a.context) eglDestroyContext(a.display, a.context);
        if (a.surface) eglDestroySurface(a.display, a.surface);
        eglTerminate(a.display);
    }
    android->activity->vm->DetachCurrentThread();
}
