#include "android_bridge.h"

#include <jni.h>

// Fournies par SDL3, liée à l'application (SDL_system.h) ; faibles : les outils sans SDL (sondes)
// se lient sans elle et obtiennent les valeurs de repli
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

int mediaVolume() {
    return Call().callInt("mediaVolume", -1);
}

void setMediaVolume(int percent) {
    Call call;
    if (!call.ok()) {
        return;
    }
    const jmethodID id = call.method("setMediaVolume", "(I)V");
    if (!id) {
        return;
    }
    call.env->CallVoidMethod(call.activity, id, static_cast<jint>(percent));
    if (call.env->ExceptionCheck()) {
        call.env->ExceptionClear();
    }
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

namespace {

// Appel sans argument rendant une chaîne ; vide en cas d'échec
std::string callString(const char* name) {
    Call call;
    if (!call.ok()) {
        return {};
    }
    const jmethodID id = call.method(name, "()Ljava/lang/String;");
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

} // namespace

std::string takeFolderPickerResult() {
    return callString("takeFolderPickerResult");
}

bool startContactPrompt(const std::string& title, const std::string& message, const std::string& hint,
                        const std::string& ok, const std::string& cancel, const std::string& invalid) {
    Call call;
    if (!call.ok()) {
        return false;
    }
    const jmethodID id = call.method("startContactPrompt",
                                     "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;"
                                     "Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    if (!id) {
        return false;
    }
    const std::string* texts[] = {&title, &message, &hint, &ok, &cancel, &invalid};
    jstring args[6] = {};
    for (int i = 0; i < 6; ++i) {
        args[i] = call.env->NewStringUTF(texts[i]->c_str());
    }
    call.env->CallVoidMethod(call.activity, id, args[0], args[1], args[2], args[3], args[4], args[5]);
    for (jstring text : args) {
        if (text) {
            call.env->DeleteLocalRef(text);
        }
    }
    if (call.env->ExceptionCheck()) {
        call.env->ExceptionClear();
        return false;
    }
    return true;
}

PickerState contactPromptState() {
    switch (Call().callInt("contactPromptState", 0)) {
    case 1:
        return PickerState::Running;
    case 2:
        return PickerState::Done;
    default:
        return PickerState::Idle;
    }
}

std::string takeContactPromptResult() {
    return callString("takeContactPromptResult");
}

} // namespace cdp::android
