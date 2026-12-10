/*
 * engine.h - fluxos de áudio (Oboe) em volta do motor.h
 *
 * Full-duplex no estilo do exemplo LiveEffect da Oboe: a saída roda em modo
 * callback e, a cada bloco, lê da entrada sem bloquear (timeout 0) e chama
 * motor_bloco(). O callback não aloca, não trava mutex, não loga e não chama JNI.
 */
#pragma once

#include <oboe/Oboe.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/* motor.h é C compatível com C++ e só tem funções static: entra direto.
   (não usar extern "C" aqui: o <math.h> da libc++ tem templates) */
#include "motor.h"

class Engine : public oboe::AudioStreamDataCallback,
               public oboe::AudioStreamErrorCallback {
public:
    Engine();
    ~Engine() override;

    /* 0 = OK; negativo = oboe::Result do erro (texto em lastError()). */
    int start(int inputId, int outputId, bool lowLatency);
    void stop();

    void setPreset(const float *values, int n);
    void setMute(bool on);
    void setMetronome(bool on, float bpm, int beats, float volume);
    /* batida atual (0 = primeira do compasso); -1 = metrônomo desligado */
    int getBeat();
    /* [picoEntrada, picoSaida, clip] e zera os picos */
    void getMeters(float out[3]);
    float getFrequency();
    float getLatencyMs();
    /* ver jni_bridge.cpp / AudioEngine.kt para a ordem dos campos */
    void getInfo(int out[15]);
    std::string lastError();

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream *stream, void *audioData,
                                          int32_t numFrames) override;
    void onErrorAfterClose(oboe::AudioStream *stream, oboe::Result error) override;

private:
    oboe::Result openStreams(int inputId, int outputId, bool lowLatency);
    void closeStreams();
    void restartAfterDisconnect();

    static constexpr int kMaxFrames = 4096;   /* frames lidos da entrada por vez */
    static constexpr int kPresetFloats = 16;  /* campos numéricos do struct Preset */
    static constexpr int kWarmupCallbacks = 200;   /* ~1 s para aprender a folga natural */

    Motor *mMotor = nullptr;

    std::mutex mLock;                      /* só fora do callback */
    std::shared_ptr<oboe::AudioStream> mIn, mOut;
    oboe::AudioStream *mInRaw = nullptr;   /* lido pelo callback */
    std::vector<float> mInBuf;
    int mInChannels = 1;
    std::atomic<int> mDrain{0};
    /* folga inicial na entrada, em frames (blocos da entrada x 1 ou 2); só o callback mexe depois de abrir */
    int mCushionFrames = 0;
    int mCushionWait = 0;
    bool mCushionDone = false;
    static constexpr int kMaxCushionWait = 200;   /* não espera para sempre se a entrada não andar */
    /* reabriu no padrão porque os dispositivos escolhidos falharam */
    std::atomic<int> mFellBack{0};

    /* compensação de relógio entre entrada e saída (só o callback mexe) */
    int mInBurst = 0;
    int mSteady = 0;
    float mAvgAvail = 0.0f, mTargetAvail = 0.0f;
    std::atomic<int> mCorrections{0};

    /* pedido atual do usuário (para reabrir depois de desconectar) */
    bool mWanted = false;
    int mReqIn = 0, mReqOut = 0;
    bool mReqLowLatency = true;
    std::atomic<bool> mRestartPending{false};

    /* preset: o Kotlin escreve em mPending com seqlock; o callback copia no início do bloco */
    std::mutex mPresetWriteLock;
    std::atomic<uint32_t> mPresetSeq{0};
    std::atomic<uint32_t> mPresetApplied{0};
    Preset mPending{};

    /* informações para a tela */
    std::atomic<int> mUsedUnprocessed{0};
    std::atomic<int> mRestarts{0};
    std::atomic<int> mInputShortfalls{0};
    std::string mLastError;
};
