#pragma once
#include <jni.h>
struct AAssetManager; struct ANativeActivity { JavaVM *vm; jobject clazz; AAssetManager *assetManager; }; struct android_app { ANativeActivity *activity; int destroyRequested; }; struct android_poll_source { void (*process)(android_app *, android_poll_source *); };
extern "C" { void ANativeActivity_finish(ANativeActivity *); int ALooper_pollOnce(int, int *, int *, void **); void android_main(android_app *); }
