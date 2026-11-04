// Android side of MobileMedia.h: thin JNI glue around NebulaMedia.java.
// Compiled only for Android (see CMakeLists.txt).

#include "MobileMedia.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_core/native/juce_JNIHelpers_android.h>

namespace
{
    mobilemedia::Callbacks callbacks;
    jclass mediaClass = nullptr;
    jmethodID mInit = nullptr, mShutdown = nullptr, mNowPlaying = nullptr, mBrightness = nullptr;

    void onMessageThread (std::function<void()> fn) { juce::MessageManager::callAsync (std::move (fn)); }

    void JNICALL nativeOnRemotePlay (JNIEnv*, jclass)       { onMessageThread ([] { if (callbacks.onPlay) callbacks.onPlay(); }); }
    void JNICALL nativeOnRemoteStop (JNIEnv*, jclass)       { onMessageThread ([] { if (callbacks.onStop) callbacks.onStop(); }); }
    void JNICALL nativeOnHeadphonesPulled (JNIEnv*, jclass) { onMessageThread ([] { if (callbacks.onHeadphonesPulled) callbacks.onHeadphonesPulled(); }); }

    bool resolve()
    {
        if (mediaClass != nullptr) return true;
        auto* env = juce::getEnv();
        if (env == nullptr) return false;

        // The message thread is the Java UI thread, so its class loader can
        // see the app's own classes.
        juce::LocalRef<jclass> local (env->FindClass ("com/amanorsac/nebulatide/NebulaMedia"));
        if (local == nullptr) { env->ExceptionClear(); return false; }
        mediaClass = (jclass) env->NewGlobalRef (local);

        static const JNINativeMethod natives[] =
        {
            { "onRemotePlay",       "()V", (void*) nativeOnRemotePlay },
            { "onRemoteStop",       "()V", (void*) nativeOnRemoteStop },
            { "onHeadphonesPulled", "()V", (void*) nativeOnHeadphonesPulled },
        };
        env->RegisterNatives (mediaClass, natives, 3);

        mInit       = env->GetStaticMethodID (mediaClass, "init", "(Landroid/app/Activity;)V");
        mShutdown   = env->GetStaticMethodID (mediaClass, "shutdown", "()V");
        mNowPlaying = env->GetStaticMethodID (mediaClass, "setNowPlaying", "(Ljava/lang/String;Ljava/lang/String;Z)V");
        mBrightness = env->GetStaticMethodID (mediaClass, "setScreenBrightness", "(F)V");
        if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }
        return mInit && mShutdown && mNowPlaying && mBrightness;
    }
}

namespace mobilemedia
{

void init (const Callbacks& cb)
{
    callbacks = cb;
    if (! resolve()) return;
    auto* env = juce::getEnv();
    env->CallStaticVoidMethod (mediaClass, mInit, juce::getMainActivity().get());
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void shutdown()
{
    if (mediaClass == nullptr) return;
    auto* env = juce::getEnv();
    env->CallStaticVoidMethod (mediaClass, mShutdown);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setNowPlaying (const juce::String& title, const juce::String& subtitle, bool playing)
{
    if (mediaClass == nullptr && ! resolve()) return;
    auto* env = juce::getEnv();
    env->CallStaticVoidMethod (mediaClass, mNowPlaying,
                               juce::javaString (title).get(), juce::javaString (subtitle).get(), (jboolean) playing);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setScreenBrightness (float level)
{
    if (mediaClass == nullptr && ! resolve()) return;
    auto* env = juce::getEnv();
    env->CallStaticVoidMethod (mediaClass, mBrightness, (jfloat) level);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

} // namespace mobilemedia
