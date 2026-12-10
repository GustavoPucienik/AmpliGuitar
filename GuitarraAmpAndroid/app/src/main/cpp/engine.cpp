/*
 * engine.cpp - fluxos Oboe + chamada do motor (ver engine.h)
 */
#include "engine.h"

#include <android/log.h>
#include <chrono>
#include <cstdio>
#include <thread>

#define TAG "GuitarraAmp"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, TAG, __VA_ARGS__)

using namespace oboe;

/* O SEM_DENORMAIS() do motor.h só vale em x86. No ARM liga o flush-to-zero
   no registrador de controle; sem isso o rastro do reverb/eco vira número
   "denormal" e a CPU fica dezenas de vezes mais lenta. */
static inline void ligarFlushToZero()
{
#if defined(__aarch64__)
    uint64_t fpcr;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    if (!(fpcr & (1ull << 24))) {
        fpcr |= (1ull << 24);   /* FZ */
        __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
    }
#elif defined(__arm__)
    uint32_t fpscr;
    __asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
    if (!(fpscr & (1u << 24))) {
        fpscr |= (1u << 24);
        __asm__ __volatile__("vmsr fpscr, %0" : : "r"(fpscr));
    }
#endif
}

Engine::Engine()
{
    mMotor = static_cast<Motor *>(calloc(1, sizeof(Motor)));
    if (mMotor && !motor_iniciar(mMotor)) {
        motor_liberar(mMotor);
        free(mMotor);
        mMotor = nullptr;
    }
    mPending = PRESET_PADRAO;
}

Engine::~Engine()
{
    stop();
    if (mMotor) {
        motor_liberar(mMotor);
        free(mMotor);
    }
}

/* ------------------------------------------------------------------ */
/* Abrir / fechar                                                      */
/* ------------------------------------------------------------------ */
int Engine::start(int inputId, int outputId, bool lowLatency)
{
    std::lock_guard<std::mutex> g(mLock);
    if (!mMotor) { mLastError = "Sem memória para o motor"; return (int)Result::ErrorNoMemory; }
    closeStreams();
    mReqIn = inputId; mReqOut = outputId; mReqLowLatency = lowLatency;
    mFellBack = 0;
    Result r = openStreams(inputId, outputId, lowLatency);
    if (r != Result::OK) {
        closeStreams();
        mWanted = false;
        return (int)r;
    }
    mWanted = true;
    mLastError.clear();
    return 0;
}

void Engine::stop()
{
    std::lock_guard<std::mutex> g(mLock);
    mWanted = false;
    closeStreams();
}

Result Engine::openStreams(int inputId, int outputId, bool lowLatency)
{
    char msg[256];

    /* ---- entrada ---- */
    AudioStreamBuilder ib;
    ib.setDirection(Direction::Input)
        ->setPerformanceMode(PerformanceMode::LowLatency)
        ->setSharingMode(SharingMode::Exclusive)   /* se não der, o AAudio cai para o compartilhado */
        ->setFormat(AudioFormat::Float)
        ->setFormatConversionAllowed(true)
        ->setSampleRate(TAXA)
        ->setSampleRateConversionQuality(SampleRateConversionQuality::Medium)
        ->setChannelCount(kUnspecified)              /* canais nativos; o motor escolhe o melhor */
        ->setInputPreset(InputPreset::Unprocessed)   /* sem AGC / supressão de ruído */
        ->setDeviceId(inputId)
        ->setErrorCallback(this);

    Result r = ib.openStream(mIn);
    mUsedUnprocessed = 1;
    if (r != Result::OK) {
        LOGW("entrada Unprocessed falhou (%s), tentando VoiceRecognition", convertToText(r));
        ib.setInputPreset(InputPreset::VoiceRecognition);
        r = ib.openStream(mIn);
        mUsedUnprocessed = 0;
    }
    if (r != Result::OK) {
        snprintf(msg, sizeof msg, "Não consegui abrir a entrada: %s", convertToText(r));
        mLastError = msg;
        return r;
    }
    mInChannels = mIn->getChannelCount();
    if (mInChannels < 1) mInChannels = 1;
    mInBuf.assign((size_t)kMaxFrames * mInChannels, 0.0f);

    /* ---- saída ---- */
    AudioStreamBuilder ob;
    ob.setDirection(Direction::Output)
        ->setPerformanceMode(PerformanceMode::LowLatency)
        ->setSharingMode(SharingMode::Exclusive)
        ->setFormat(AudioFormat::Float)
        ->setFormatConversionAllowed(true)
        ->setSampleRate(TAXA)
        ->setSampleRateConversionQuality(SampleRateConversionQuality::Medium)
        ->setChannelCount(ChannelCount::Stereo)
        ->setChannelConversionAllowed(true)
        ->setUsage(Usage::Media)
        ->setContentType(ContentType::Music)
        ->setDeviceId(outputId)
        ->setDataCallback(this)
        ->setErrorCallback(this);

    r = ob.openStream(mOut);
    if (r != Result::OK) {
        snprintf(msg, sizeof msg, "Não consegui abrir a saída: %s", convertToText(r));
        mLastError = msg;
        return r;
    }

    int burst = mOut->getFramesPerBurst();
    if (burst > 0) mOut->setBufferSizeInFrames(burst * (lowLatency ? 2 : 4));

    /* começo do fluxo: descarta o que acumulou na entrada e deixa uma folga */
    mDrain = 20;
    mInBurst = mIn->getFramesPerBurst();
    mCushionFrames = (lowLatency ? 1 : 2) * (mInBurst > 0 ? mInBurst : 192);
    mCushionWait = 0;
    mCushionDone = false;
    mSteady = 0;
    mAvgAvail = mTargetAvail = 0.0f;
    mInRaw = mIn.get();

    r = mIn->requestStart();
    if (r == Result::OK) r = mOut->requestStart();
    if (r != Result::OK) {
        snprintf(msg, sizeof msg, "Não consegui iniciar o áudio: %s", convertToText(r));
        mLastError = msg;
        return r;
    }

    LOGI("aberto: entrada id=%d %d Hz %d canais %s %s | saída id=%d %d Hz %d canais %s burst=%d buffer=%d",
         mIn->getDeviceId(), mIn->getSampleRate(), mIn->getChannelCount(),
         mIn->getSharingMode() == SharingMode::Exclusive ? "exclusivo" : "compartilhado",
         mUsedUnprocessed ? "Unprocessed" : "VoiceRecognition",
         mOut->getDeviceId(), mOut->getSampleRate(), mOut->getChannelCount(),
         mOut->getSharingMode() == SharingMode::Exclusive ? "exclusivo" : "compartilhado",
         burst, mOut->getBufferSizeInFrames());
    return Result::OK;
}

/* Fecha primeiro a saída (o stop espera o callback terminar), depois a entrada. */
void Engine::closeStreams()
{
    if (mOut) { mOut->stop(); mOut->close(); mOut.reset(); }
    mInRaw = nullptr;
    if (mIn) { mIn->stop(); mIn->close(); mIn.reset(); }
}

/* Fone tirado, Bluetooth desligado, USB removido... A Oboe já fechou o fluxo;
   reabre numa thread separada (não dá para fazer isso dentro do callback de erro). */
void Engine::onErrorAfterClose(AudioStream *, Result error)
{
    LOGW("fluxo fechado por erro: %s", convertToText(error));
    if (error != Result::ErrorDisconnected) return;
    if (mRestartPending.exchange(true)) return;
    std::thread([this] { restartAfterDisconnect(); }).detach();
}

void Engine::restartAfterDisconnect()
{
    std::this_thread::sleep_for(std::chrono::milliseconds(200));   /* deixa o sistema trocar a rota */
    std::lock_guard<std::mutex> g(mLock);
    mRestartPending = false;
    if (!mWanted) return;
    closeStreams();
    Result r = openStreams(mReqIn, mReqOut, mReqLowLatency);
    if (r != Result::OK) {
        LOGW("reabrir com os dispositivos escolhidos falhou; usando o padrão");
        closeStreams();
        r = openStreams(0, 0, mReqLowLatency);
        if (r == Result::OK) {
            /* daqui em diante usa o padrão; o Kotlin vê o aviso em getInfo e atualiza a tela */
            mReqIn = mReqOut = 0;
            mFellBack = 1;
        }
    }
    if (r != Result::OK) {
        closeStreams();
        mWanted = false;
        return;
    }
    mRestarts++;
}

/* ------------------------------------------------------------------ */
/* Callback de áudio: nada de malloc, mutex, log, arquivo ou JNI aqui  */
/* ------------------------------------------------------------------ */
DataCallbackResult Engine::onAudioReady(AudioStream *stream, void *audioData, int32_t numFrames)
{
    ligarFlushToZero();

    /* preset novo vindo do Kotlin (seqlock: só aceita uma cópia inteira) */
    uint32_t s1 = mPresetSeq.load(std::memory_order_acquire);
    if (!(s1 & 1u) && s1 != mPresetApplied.load(std::memory_order_relaxed)) {
        Preset tmp = mPending;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (mPresetSeq.load(std::memory_order_relaxed) == s1) {
            mMotor->p = tmp;
            mPresetApplied.store(s1, std::memory_order_relaxed);
        }
    }

    float *out = static_cast<float *>(audioData);
    const int outCh = stream->getChannelCount();
    AudioStream *in = mInRaw;

    if (mDrain > 0) {
        /* joga fora o que acumulou na entrada antes da saída começar */
        if (in) {
            for (int k = 0; k < 64; k++) {
                auto rr = in->read(mInBuf.data(), kMaxFrames, 0);
                if (!rr || rr.value() < kMaxFrames) break;
            }
        }
        mDrain--;
        memset(out, 0, sizeof(float) * (size_t)numFrames * outCh);
        return DataCallbackResult::Continue;
    }
    if (!mCushionDone) {
        /* folga medida em blocos DA ENTRADA (como a FullDuplexStream da Oboe): espera
           acumular o bloco pedido + a folga antes de começar a ler. Se a entrada entrega
           pedaços maiores que os da saída, uma folga em blocos da saída não cobriria o
           intervalo entre um pedaço e outro e faltaria amostra o tempo todo. */
        bool pronto = true;
        if (in) {
            auto av = in->getAvailableFrames();
            pronto = !av || av.value() >= mCushionFrames + numFrames;
        }
        if (!pronto && ++mCushionWait < kMaxCushionWait) {
            memset(out, 0, sizeof(float) * (size_t)numFrames * outCh);
            return DataCallbackResult::Continue;
        }
        mCushionDone = true;
    }

    /* ---- compensação de relógio ----
       Entrada e saída em aparelhos diferentes (ex.: interface USB + fone do celular)
       andam com relógios um pouco diferentes. Sem correção, a folga na entrada cresce
       (latência subindo) ou acaba (buracos no som). Mede a folga média e, quando ela
       se afasta da folga natural, joga fora ou repete UMA amostra por bloco. */
    int ajuste = 0;   /* +1 = descartar uma amostra; -1 = repetir uma amostra */
    if (in) {
        auto av = in->getAvailableFrames();
        if (av) {
            float disp = (float)av.value();
            if (mSteady < kWarmupCallbacks) {
                /* aquecimento: aprende a folga natural deste par de dispositivos */
                mAvgAvail = mSteady == 0 ? disp : mAvgAvail + 0.05f * (disp - mAvgAvail);
                if (++mSteady == kWarmupCallbacks) mTargetAvail = mAvgAvail;
            } else {
                mAvgAvail += 0.01f * (disp - mAvgAvail);
                float tol = (float)(mInBurst > 48 ? mInBurst : 48);
                if (disp > mTargetAvail + 8.0f * tol + numFrames) {
                    /* pulo grande (o sistema travou um instante): volta direto para a folga */
                    int sobra = (int)(disp - mTargetAvail);
                    while (sobra > 0) {
                        int n = sobra > kMaxFrames ? kMaxFrames : sobra;
                        auto rr = in->read(mInBuf.data(), n, 0);
                        if (!rr || rr.value() <= 0) break;
                        sobra -= rr.value();
                    }
                    mAvgAvail = mTargetAvail;
                    mCorrections.fetch_add(1, std::memory_order_relaxed);
                } else if (mAvgAvail > mTargetAvail + tol) {
                    ajuste = 1;
                    mAvgAvail -= 1.0f;
                } else if (mAvgAvail < mTargetAvail - 0.5f * tol) {
                    ajuste = -1;
                    mAvgAvail += 1.0f;
                }
            }
        }
    }
    if (ajuste == 1) {
        auto rr = in->read(mInBuf.data(), 1, 0);   /* descarta uma amostra */
        if (rr && rr.value() == 1) mCorrections.fetch_add(1, std::memory_order_relaxed);
    }

    int feito = 0;
    while (feito < numFrames) {
        int pedaco = numFrames - feito;
        if (pedaco > kMaxFrames) pedaco = kMaxFrames;
        /* repetir uma amostra: lê uma a menos e duplica a última */
        int pedir = (ajuste == -1 && pedaco > 1) ? pedaco - 1 : pedaco;
        if (pedir != pedaco) { ajuste = 0; mCorrections.fetch_add(1, std::memory_order_relaxed); }
        int lidos = 0;
        if (in) {
            auto rr = in->read(mInBuf.data(), pedir, 0);
            if (rr) lidos = rr.value();
        }
        if (lidos < pedaco) {
            if (lidos < pedir) mInputShortfalls.fetch_add(1, std::memory_order_relaxed);
            /* completa repetindo a última amostra (ou silêncio se não veio nada):
               segurar o valor estala bem menos que pular para zero */
            float *b = mInBuf.data();
            for (int f = lidos; f < pedaco; f++)
                for (int c = 0; c < mInChannels; c++)
                    b[(size_t)f * mInChannels + c] = lidos > 0 ? b[(size_t)(lidos - 1) * mInChannels + c] : 0.0f;
        }
        motor_bloco(mMotor, mInBuf.data(), mInChannels, out + (size_t)feito * outCh, outCh, pedaco);
        feito += pedaco;
    }
    return DataCallbackResult::Continue;
}

/* ------------------------------------------------------------------ */
/* Parâmetros e leituras (chamados pelo Kotlin)                        */
/* ------------------------------------------------------------------ */
void Engine::setPreset(const float *v, int n)
{
    if (n < kPresetFloats || !mMotor) return;
    std::lock_guard<std::mutex> g(mPresetWriteLock);
    Preset p = mPending;
    /* mesma ordem dos campos do struct Preset (sem o nome) */
    p.ganho_db = v[0];
    p.gate_on  = v[1] > 0.5f;
    p.gate_db  = v[2];
    p.dist_on  = v[3] > 0.5f;
    p.dist     = v[4];
    p.graves   = v[5];
    p.medios   = v[6];
    p.agudos   = v[7];
    p.caixa_on = v[8] > 0.5f;
    p.eco_on   = v[9] > 0.5f;
    p.eco_ms   = v[10];
    p.eco_mix  = v[11];
    p.rev_on   = v[12] > 0.5f;
    p.rev_tam  = v[13];
    p.rev_mix  = v[14];
    p.volume   = v[15];

    uint32_t s = mPresetSeq.load(std::memory_order_relaxed);
    mPresetSeq.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    mPending = p;
    mPresetSeq.store(s + 2, std::memory_order_release);
}

void Engine::setMute(bool on)
{
    if (mMotor) mMotor->mudo = on ? 1 : 0;
}

void Engine::setMetronome(bool on, float bpm, int beats, float volume)
{
    if (!mMotor) return;
    mMotor->bpm = bpm < 20 ? 20 : bpm;
    mMotor->compasso = beats < 1 ? 4 : beats;
    mMotor->metro_vol = volume;
    if ((mMotor->metro_on != 0) != on) motor_metronomo(mMotor, on ? 1 : 0);
}

int Engine::getBeat()
{
    if (!mMotor || !mMotor->metro_on) return -1;
    return mMotor->metro_batida;
}

void Engine::getMeters(float out[3])
{
    if (!mMotor) { out[0] = out[1] = out[2] = 0; return; }
    out[0] = mMotor->pico_in;  mMotor->pico_in = 0.0f;
    out[1] = mMotor->pico_out; mMotor->pico_out = 0.0f;
    out[2] = (float)mMotor->clip; mMotor->clip = 0;
}

float Engine::getFrequency()
{
    return mMotor ? motor_frequencia(mMotor) : 0.0f;
}

float Engine::getLatencyMs()
{
    std::lock_guard<std::mutex> g(mLock);
    if (!mIn || !mOut) return 0.0f;
    auto lo = mOut->calculateLatencyMillis();
    auto li = mIn->calculateLatencyMillis();
    if (lo && li) return (float)(lo.value() + li.value());
    /* estimativa pelos buffers quando o aparelho não dá timestamps */
    int sr = mOut->getSampleRate() > 0 ? mOut->getSampleRate() : TAXA;
    double frames = mOut->getBufferSizeInFrames() + 2.0 * mIn->getFramesPerBurst();
    return (float)(1000.0 * frames / sr);
}

void Engine::getInfo(int o[15])
{
    std::lock_guard<std::mutex> g(mLock);
    bool ok = mIn && mOut;
    o[0]  = ok ? 1 : 0;
    o[1]  = mUsedUnprocessed;
    o[2]  = ok ? mIn->getSampleRate() : 0;
    o[3]  = ok ? mOut->getSampleRate() : 0;
    o[4]  = ok ? mIn->getChannelCount() : 0;
    o[5]  = ok ? mOut->getChannelCount() : 0;
    o[6]  = ok && mIn->getSharingMode() == SharingMode::Exclusive;
    o[7]  = ok && mOut->getSharingMode() == SharingMode::Exclusive;
    o[8]  = ok ? mOut->getFramesPerBurst() : 0;
    o[9]  = ok ? mOut->getBufferSizeInFrames() : 0;
    int xr = 0;
    if (ok) { auto x = mOut->getXRunCount(); if (x) xr = x.value(); }
    o[10] = xr;
    o[11] = mRestarts;
    o[12] = mInputShortfalls;
    o[13] = mCorrections;
    o[14] = mFellBack;
}

std::string Engine::lastError()
{
    std::lock_guard<std::mutex> g(mLock);
    return mLastError;
}
