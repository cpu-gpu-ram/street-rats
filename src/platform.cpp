#include "platform.hpp"

#include <sys/stat.h>

#include <cstdlib>

#include "raylib.h"

#if defined(PLATFORM_ANDROID)
#include <android/native_activity.h>
#include <android/window.h>
#include <android_native_app_glue.h>

extern "C" struct android_app *GetAndroidApp(void);  // provided by raylib's Android backend

static void (*rlOnAppCmd)(struct android_app *, int32_t) = nullptr;
static volatile bool gBackground = false;

// Chain onto raylib's lifecycle handler so the game knows when it is hidden.
static void onAppCmd(struct android_app *app, int32_t cmd) {
    if (rlOnAppCmd) rlOnAppCmd(app, cmd);
    if (cmd == APP_CMD_PAUSE || cmd == APP_CMD_LOST_FOCUS || cmd == APP_CMD_STOP) gBackground = true;
    else if (cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_RESUME) gBackground = false;
}

bool isAndroid() { return true; }
std::string platformDataDir() {
    struct android_app *app = GetAndroidApp();
    if (app && app->activity && app->activity->internalDataPath) return std::string(app->activity->internalDataPath) + "/";
    return "";
}
std::string platformAssetRoot() { return ""; }  // raylib reads straight from the APK's assets/
void platformInit() {
    struct android_app *app = GetAndroidApp();
    if (!app) return;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    if (app->onAppCmd != onAppCmd) {
        rlOnAppCmd = app->onAppCmd;
        app->onAppCmd = onAppCmd;
    }
}
bool platformInBackground() { return gBackground; }

#else

bool isAndroid() { return false; }
std::string platformDataDir() {
    const char *home = getenv("HOME");
    std::string d = std::string(home ? home : ".") + "/.local/share/street-rats/";
    std::string partial;
    for (size_t i = 0; i < d.size(); i++) {
        partial += d[i];
        if (d[i] == '/') mkdir(partial.c_str(), 0755);
    }
    return d;
}
std::string platformAssetRoot() {
    std::string p = std::string(GetApplicationDirectory()) + "assets/";
    if (FileExists((p + "models/track-straight.glb").c_str())) return p;
    return "assets/";  // the working directory
}
void platformInit() {}
bool platformInBackground() { return false; }

#endif
