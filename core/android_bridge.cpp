#include "android_bridge.h"

#include <jni.h>

// Fournies par SDL3, liée à l'application (SDL_system.h) ; faibles : les outils sans SDL (sondes)`n// se lient sans elle et obtiennent les valeurs de repli
extern "C" __attribute__((weak)) void* SDL_GetAndroidJNIEnv(void);
extern "C" __attribute__((weak)) void* SDL_GetAndroidActivity(void);

namespace cdp::android {

namespace {

// Activité et environnement JNI du fil appelant ; la référence locale est libérée à la fin
struct Call {
    JNIEnv* env{SDL_GetAndroidJNIEnv ? static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()) : nullptr};
    jobject activity{SDL_GetAndroidActivity ? static_cast<jobject>(SDL_GetAndroidActivity()) : nullptr};
    jclass cls{nullptr};

    Call() {
        if (env && activity) {
            cls = env->GetObjectClass(activity);
        }
    }
    ~Call() {
        if (env) {
            if (cls) {
                env->DeleteLocalRef(cls);
            }
            if (activity) {
                env->DeleteLocalRef(activity);
            }
        }
    }
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;

    bool ok() const { return env && activity && cls; }
    jmethodID method(const char* name, const char* signature) const {
        const jmethodID id = env->GetMethodID(cls, name, signature);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return nullptr;
        }
        return id;
    }
    int callInt(const char* name, int fallback) const {
        if (!ok()) {
            return fallback;
        }
        const jmethodID id = method(name, "()I");
        if (!id) {
            return fallback;
        }
        const jint value = env->CallIntMethod(activity, id);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return fallback;
        }
        return value;
    }
};

} // namespace

int networkType() {
    return Call().callInt("networkType", 0);
}

int wifiPercent() {
    return Call().callInt("wifiPercent", -1);
}

bool startFolderPicker() {
    Call call;
    if (!call.ok()) {
        return false;
    }
    const jmethodID id = call.method("startFolderPicker", "()V");
    if (!id) {
        return false;
    }
    call.env->CallVoidMethod(call.activity, id);
    if (call.env->ExceptionCheck()) {
        call.env->ExceptionClear();
        return false;
    }
    return true;
}

PickerState folderPickerState() {
    switch (Call().callInt("folderPickerState", 0)) {
    case 1:
        return PickerState::Running;
    case 2:
        return PickerState::Done;
    default:
        return PickerState::Idle;
    }
}

std::string takeFolderPickerResult() {
    Call call;
    if (!call.ok()) {
        return {};
    }
    const jmethodID id = call.method("takeFolderPickerResult", "()Ljava/lang/String;");
    if (!id) {
        return {};
    }
    jstring text = static_cast<jstring>(call.env->CallObjectMethod(call.activity, id));
    if (call.env->ExceptionCheck()) {
        call.env->ExceptionClear();
        return {};
    }
    std::string result;
    if (text) {
        const char* chars = call.env->GetStringUTFChars(text, nullptr);
        if (chars) {
            result = chars;
            call.env->ReleaseStringUTFChars(text, chars);
        }
        call.env->DeleteLocalRef(text);
    }
    return result;
}

} // namespace cdp::android
