/*
 * jni_bridge.cpp - funções "external" do objeto Kotlin app.guitarraamp.audio.AudioEngine
 */
#include <jni.h>
#include "engine.h"

static Engine *g_engine = nullptr;

#define JNI(nome) Java_app_guitarraamp_audio_AudioEngine_##nome

extern "C" {

JNIEXPORT jboolean JNICALL JNI(create)(JNIEnv *, jobject)
{
    if (!g_engine) g_engine = new Engine();
    return JNI_TRUE;
}

JNIEXPORT void JNICALL JNI(destroy)(JNIEnv *, jobject)
{
    delete g_engine;
    g_engine = nullptr;
}

JNIEXPORT jint JNICALL JNI(start)(JNIEnv *, jobject, jint inputId, jint outputId, jboolean lowLatency)
{
    if (!g_engine) return -1;
    return g_engine->start(inputId, outputId, lowLatency == JNI_TRUE);
}

JNIEXPORT void JNICALL JNI(stop)(JNIEnv *, jobject)
{
    if (g_engine) g_engine->stop();
}

JNIEXPORT void JNICALL JNI(setPreset)(JNIEnv *env, jobject, jfloatArray values)
{
    if (!g_engine || !values) return;
    jsize n = env->GetArrayLength(values);
    float buf[32];
    if (n > 32) n = 32;
    env->GetFloatArrayRegion(values, 0, n, buf);
    g_engine->setPreset(buf, n);
}

JNIEXPORT void JNICALL JNI(setMute)(JNIEnv *, jobject, jboolean on)
{
    if (g_engine) g_engine->setMute(on == JNI_TRUE);
}

JNIEXPORT void JNICALL JNI(setMetronome)(JNIEnv *, jobject, jboolean on, jfloat bpm, jint beats, jfloat volume)
{
    if (g_engine) g_engine->setMetronome(on == JNI_TRUE, bpm, beats, volume);
}

JNIEXPORT jint JNICALL JNI(getBeat)(JNIEnv *, jobject)
{
    return g_engine ? g_engine->getBeat() : -1;
}

JNIEXPORT jfloatArray JNICALL JNI(getMeters)(JNIEnv *env, jobject)
{
    float m[3] = {0, 0, 0};
    if (g_engine) g_engine->getMeters(m);
    jfloatArray a = env->NewFloatArray(3);
    env->SetFloatArrayRegion(a, 0, 3, m);
    return a;
}

JNIEXPORT jfloat JNICALL JNI(getFrequency)(JNIEnv *, jobject)
{
    return g_engine ? g_engine->getFrequency() : 0.0f;
}

JNIEXPORT jfloat JNICALL JNI(getLatencyMs)(JNIEnv *, jobject)
{
    return g_engine ? g_engine->getLatencyMs() : 0.0f;
}

JNIEXPORT jintArray JNICALL JNI(getInfo)(JNIEnv *env, jobject)
{
    int v[14] = {0};
    if (g_engine) g_engine->getInfo(v);
    jintArray a = env->NewIntArray(14);
    env->SetIntArrayRegion(a, 0, 14, v);
    return a;
}

JNIEXPORT jstring JNICALL JNI(getLastError)(JNIEnv *env, jobject)
{
    std::string s = g_engine ? g_engine->lastError() : std::string("motor não criado");
    return env->NewStringUTF(s.c_str());
}

} // extern "C"
