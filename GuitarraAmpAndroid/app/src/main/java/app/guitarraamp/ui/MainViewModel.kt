package app.guitarraamp.ui

import android.app.Application
import android.os.SystemClock
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import app.guitarraamp.audio.AudioDevice
import app.guitarraamp.audio.AudioEngine
import app.guitarraamp.audio.DeviceRepository
import app.guitarraamp.audio.EngineInfo
import app.guitarraamp.data.Preset
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlin.math.log10

data class UiState(
    val running: Boolean = false,
    val busy: Boolean = false,
    val inputs: List<AudioDevice> = emptyList(),
    val outputs: List<AudioDevice> = emptyList(),
    val inputId: Int = 0,
    val outputId: Int = 0,
    val lowLatency: Boolean = true,
    val muted: Boolean = false,
    /** 0..1 em escala de dB (-60..0 dB) */
    val meterIn: Float = 0f,
    val meterOut: Float = 0f,
    val clip: Boolean = false,
    val latencyMs: Float = 0f,
    val info: EngineInfo = EngineInfo(),
    val error: String? = null,
    /** o aparelho confirma suporte a entrada sem processamento */
    val unprocessedSupported: Boolean = false,
    val preset: Preset = Preset(),
) {
    val outputIsBluetooth: Boolean
        get() = outputs.firstOrNull { it.id == outputId }?.let { DeviceRepository.ehBluetooth(it.tipo) } ?: false
}

class MainViewModel(app: Application) : AndroidViewModel(app) {
    private val devices = DeviceRepository(app)
    private val _state = MutableStateFlow(UiState())
    val state: StateFlow<UiState> = _state

    private val engineLock = Mutex()
    private var pollJob: Job? = null

    init {
        AudioEngine.create()
        _state.update { it.copy(unprocessedSupported = devices.unprocessedSupported) }
        AudioEngine.setPreset(_state.value.preset.toFloatArray())

        viewModelScope.launch {
            combine(devices.inputs, devices.outputs) { i, o -> i to o }.collect { (i, o) ->
                val s = _state.value
                // o dispositivo em uso sumiu (fone tirado, USB removido...): volta para o padrão
                val inSumiu = s.inputId != 0 && i.none { it.id == s.inputId }
                val outSumiu = s.outputId != 0 && o.none { it.id == s.outputId }
                _state.update {
                    it.copy(
                        inputs = i, outputs = o,
                        inputId = if (inSumiu) 0 else it.inputId,
                        outputId = if (outSumiu) 0 else it.outputId,
                    )
                }
                if ((inSumiu || outSumiu) && s.running) {
                    Log.i(TAG, "dispositivo em uso sumiu; reabrindo no padrão")
                    reabrir()
                }
            }
        }
    }

    fun ligar() {
        if (_state.value.running || _state.value.busy) return
        viewModelScope.launch { abrir() }
    }

    fun desligar() {
        viewModelScope.launch {
            engineLock.withLock {
                pollJob?.cancel()
                withContext(Dispatchers.IO) { AudioEngine.stop() }
                _state.update { it.copy(running = false, meterIn = 0f, meterOut = 0f, clip = false, latencyMs = 0f) }
            }
        }
    }

    fun escolherEntrada(id: Int) {
        _state.update { it.copy(inputId = id) }
        if (_state.value.running) reabrir()
    }

    fun escolherSaida(id: Int) {
        _state.update { it.copy(outputId = id) }
        if (_state.value.running) reabrir()
    }

    fun setLowLatency(on: Boolean) {
        _state.update { it.copy(lowLatency = on) }
        if (_state.value.running) reabrir()
    }

    fun alternarMudo() {
        val m = !_state.value.muted
        AudioEngine.setMute(m)
        _state.update { it.copy(muted = m) }
    }

    fun setGanho(db: Float) = mudarPreset { it.copy(ganhoDb = db) }
    fun setVolume(v: Float) = mudarPreset { it.copy(volume = v) }

    fun avisarSemPermissao() {
        _state.update { it.copy(error = "Sem a permissão do microfone o app não consegue ouvir a guitarra.") }
    }

    private fun mudarPreset(f: (Preset) -> Preset) {
        val p = f(_state.value.preset)
        _state.update { it.copy(preset = p) }
        AudioEngine.setPreset(p.toFloatArray())
    }

    private fun reabrir() {
        viewModelScope.launch { abrir() }
    }

    private suspend fun abrir() = engineLock.withLock {
        val s = _state.value
        _state.update { it.copy(busy = true, error = null) }
        pollJob?.cancel()
        val r = withContext(Dispatchers.IO) {
            AudioEngine.stop()
            AudioEngine.start(s.inputId, s.outputId, s.lowLatency)
        }
        if (r == 0) {
            _state.update { it.copy(running = true, busy = false) }
            iniciarLeituras()
        } else {
            val msg = AudioEngine.getLastError().ifBlank { "Erro $r ao abrir o áudio." }
            Log.w(TAG, "start falhou: $r $msg")
            _state.update { it.copy(running = false, busy = false, error = msg) }
        }
    }

    /** Medidores ~30 vezes/s; latência e informações a cada ~0,5 s. */
    private fun iniciarLeituras() {
        pollJob = viewModelScope.launch {
            var clipAte = 0L
            var n = 0
            var lastIn = 0f
            var lastOut = 0f
            while (isActive) {
                val m = AudioEngine.getMeters()
                val agora = SystemClock.elapsedRealtime()
                if (m[2] > 0f) clipAte = agora + 1500
                // queda suave para a barra não piscar
                lastIn = maxOf(escala(m[0]), lastIn * 0.85f)
                lastOut = maxOf(escala(m[1]), lastOut * 0.85f)
                _state.update { it.copy(meterIn = lastIn, meterOut = lastOut, clip = agora < clipAte) }

                if (n++ % 15 == 0) {
                    val (lat, info) = withContext(Dispatchers.IO) {
                        AudioEngine.getLatencyMs() to EngineInfo.from(AudioEngine.getInfo())
                    }
                    if (!info.running) {
                        // o C++ não conseguiu reabrir depois de uma desconexão
                        _state.update {
                            it.copy(running = false, meterIn = 0f, meterOut = 0f,
                                error = AudioEngine.getLastError().ifBlank { "O áudio parou." })
                        }
                        break
                    }
                    _state.update { it.copy(latencyMs = lat, info = info) }
                }
                delay(33)
            }
        }
    }

    override fun onCleared() {
        pollJob?.cancel()
        AudioEngine.stop()
        devices.close()
    }

    companion object {
        private const val TAG = "GuitarraAmp"

        /** pico linear -> 0..1 numa escala de -60..0 dB */
        fun escala(p: Float): Float {
            if (p <= 0.001f) return 0f
            return ((20f * log10(p) + 60f) / 60f).coerceIn(0f, 1f)
        }
    }
}
