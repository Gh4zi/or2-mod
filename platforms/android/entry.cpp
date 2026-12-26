#include <SDL.h>
#include <cstdio>
#include <jni.h>
#include <atomic>
#include <cstdint>
#include "pack_http.hpp"
#include "enhancements/pack_download.hpp"
#include <filesystem>
#include <string>

namespace
{
    std::atomic<std::uint64_t> touch{};
    // HttpURLConnection calls back synchronously on the download worker.
    thread_local const outrun::enhancements::PackHttpSink* current_sink = nullptr;
    jclass activity_class = nullptr;
    jmethodID http_get = nullptr;

    bool download(const std::string& url, const outrun::enhancements::PackHttpSink& sink, std::string& error)
    {
        auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if (!env || current_sink || env->PushLocalFrame(8) < 0)
        {
            if (env && env->ExceptionCheck()) env->ExceptionClear();
            error = "Android HTTPS worker unavailable";
            return false;
        }

        auto address = env->NewStringUTF(url.c_str());
        current_sink = &sink;
        auto message = address ? static_cast<jstring>(
            env->CallStaticObjectMethod(activity_class, http_get, address)) : nullptr;
        current_sink = nullptr;

        const bool failed = !address || env->ExceptionCheck() || message;
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            message = nullptr;
        }
        if (failed)
        {
            auto* reason = message ? env->GetStringUTFChars(message, nullptr) : nullptr;
            error = reason ? reason : "Android HTTPS transfer failed";
            if (reason) env->ReleaseStringUTFChars(message, reason);
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        env->PopLocalFrame(nullptr);
        return !failed;
    }
}

std::uint64_t android_touch_state()
{
    return touch.load(std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_org_or2mod_client_OutRunActivity_nativeSetTouch(JNIEnv*, jclass, jlong mask)
{
    touch.store(static_cast<std::uint64_t>(mask), std::memory_order_relaxed);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_or2mod_client_OutRunActivity_nativeHttpChunk(JNIEnv* env, jclass, jbyteArray data, jint length, jlong total)
{
    if (!current_sink || !data || length <= 0 || length > 65536 || length > env->GetArrayLength(data))
        return JNI_FALSE;

    auto* bytes = env->GetByteArrayElements(data, nullptr);
    if (!bytes) return JNI_FALSE;
    bool accepted = false;
    try
    {
        accepted = (*current_sink)(reinterpret_cast<const std::uint8_t*>(bytes), length, total > 0 ? total : 0);
    }
    catch (...)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "HD pack transfer failed");
    }
    env->ReleaseByteArrayElements(data, bytes, JNI_ABORT);
    return accepted ? JNI_TRUE : JNI_FALSE;
}

// Android shares the SDL client but supplies its own HTTPS backend instead of libcurl.
void outrun::linux_runtime::pack_http_install()
{
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env) return;
    if (!activity_class)
    {
        auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
        if (!activity) return;
        auto local = env->GetObjectClass(activity);
        env->DeleteLocalRef(activity);
        if (!local) return;
        http_get = env->GetStaticMethodID(local, "httpGet", "(Ljava/lang/String;)Ljava/lang/String;");
        if (http_get) activity_class = static_cast<jclass>(env->NewGlobalRef(local));
        env->DeleteLocalRef(local);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (activity_class) enhancements::pack_download_set_http(&download);
    else SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "HD pack downloader unavailable");
}

int or2_linux_main(int argc, char** argv);

extern "C" DECLSPEC int SDL_main(int argc, char** argv) {
    const char* root = SDL_AndroidGetExternalStoragePath();
    if (!root || !*root) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Storage unavailable: %s", SDL_GetError());
        return 1;
    }
    const auto pc = std::filesystem::path(root) / "pc";
    std::error_code error;
    std::filesystem::create_directories(pc, error);
    if (error || !std::filesystem::is_regular_file(pc / "OR2006C2C.EXE", error)) {
        const auto message = "Copy your Steam game files, including OR2006C2C.EXE, into " + pc.string();
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "OR2-Mod", message.c_str(), nullptr);
        return 1;
    }
    // Keep SDL's resizable window from reopening portrait orientations.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    const int result = or2_linux_main(argc, argv);
    if (auto* out = std::fopen((std::filesystem::path(root) / "game-exit.txt").c_str(), "a")) {
        std::fprintf(out, "Game exit code %d\n", result);
        std::fclose(out);
    }
    return result;
}
