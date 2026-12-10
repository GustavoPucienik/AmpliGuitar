package app.guitarraamp.audio

/**
 * Ponte para o C++ (jni_bridge.cpp). O Kotlin só envia parâmetros e lê estados;
 * as amostras de áudio nunca passam por aqui.
 */
object AudioEngine {
    init {
        System.loadLibrary("guitarraamp")
    }

    external fun create(): Boolean
    external fun destroy()

    /** Abre o full-duplex. 0 = dispositivo padrão. Devolve 0 ou um código de erro da Oboe. */
    external fun start(inputId: Int, outputId: Int, lowLatency: Boolean): Int
    external fun stop()

    /** Todos os campos numéricos do Preset, na ordem do struct (ver Preset.toFloatArray). */
    external fun setPreset(values: FloatArray)
    external fun setMute(on: Boolean)

    /** Liga/ajusta o metrônomo (bpm 30..240, beats 2/3/4/6, volume 0..1). */
    external fun setMetronome(on: Boolean, bpm: Float, beats: Int, volume: Float)

    /** Batida atual (0 = primeira do compasso); -1 = desligado. */
    external fun getBeat(): Int

    /** [picoEntrada, picoSaida, clip]; zera os picos a cada leitura. */
    external fun getMeters(): FloatArray

    /** Frequência do afinador em Hz; 0 = sem nota. Chamar fora da thread principal. */
    external fun getFrequency(): Float
    external fun getLatencyMs(): Float

    /** Ver [EngineInfo]. */
    external fun getInfo(): IntArray
    external fun getLastError(): String
}

/** Leitura de getInfo(), para a tela e para diagnóstico. */
data class EngineInfo(
    val running: Boolean = false,
    val unprocessed: Boolean = false,
    val inRate: Int = 0,
    val outRate: Int = 0,
    val inChannels: Int = 0,
    val outChannels: Int = 0,
    val inExclusive: Boolean = false,
    val outExclusive: Boolean = false,
    val outBurst: Int = 0,
    val outBuffer: Int = 0,
    val xruns: Int = 0,
    val restarts: Int = 0,
    /** vezes em que faltou amostra na entrada */
    val shortfalls: Int = 0,
    /** amostras descartadas/repetidas para acompanhar o relógio da saída */
    val corrections: Int = 0,
    /** o C++ não conseguiu reabrir nos dispositivos escolhidos e foi para o padrão */
    val fellBack: Boolean = false,
) {
    companion object {
        fun from(v: IntArray) = if (v.size < 15) EngineInfo() else EngineInfo(
            running = v[0] != 0, unprocessed = v[1] != 0, inRate = v[2], outRate = v[3],
            inChannels = v[4], outChannels = v[5], inExclusive = v[6] != 0, outExclusive = v[7] != 0,
            outBurst = v[8], outBuffer = v[9], xruns = v[10], restarts = v[11],
            shortfalls = v[12], corrections = v[13], fellBack = v[14] != 0,
        )
    }
}
