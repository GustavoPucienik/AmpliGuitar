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
import app.guitarraamp.data.PresetRepository
import app.guitarraamp.data.Settings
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
import kotlin.math.abs
import kotlin.math.log10
import kotlin.math.log2
import kotlin.math.roundToInt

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
    /** aviso que não impede de tocar (ex.: voltou para o dispositivo padrão) */
    val aviso: String? = null,
    /** o aparelho confirma suporte a entrada sem processamento */
    val unprocessedSupported: Boolean = false,

    /** presets salvos */
    val presets: List<Preset> = Preset.FABRICA,
    val presetSel: Int = 0,
    /** preset em uso, com as mudanças ainda não salvas */
    val preset: Preset = Preset.FABRICA[0],

    val metroOn: Boolean = false,
    val bpm: Float = 90f,
    val compasso: Int = 4,
    val metroVol: Float = 0.5f,
) {
    val outputIsBluetooth: Boolean
        get() = outputs.firstOrNull { it.id == outputId }?.let { DeviceRepository.ehBluetooth(it.tipo) } ?: false

    /** o preset em uso foi mexido e não foi salvo */
    val modificado: Boolean get() = preset != presets[presetSel]
}

/** Estado do afinador (atualizado ~20 vezes/s só com a aba aberta). */
data class TunerState(
    val freq: Float = 0f,
    /** ponteiro suavizado, -50..+50 */
    val centsPonteiro: Float = 0f,
    val nota: String = "",
    val cientifico: String = "",
    val cents: Float = 0f,
)

class MainViewModel(app: Application) : AndroidViewModel(app) {
    private val devices = DeviceRepository(app)
    private val repo = PresetRepository(app)
    private val _state = MutableStateFlow(UiState())
    val state: StateFlow<UiState> = _state
    private val _tuner = MutableStateFlow(TunerState())
    val tuner: StateFlow<TunerState> = _tuner

    private val engineLock = Mutex()
    private var pollJob: Job? = null
    private var carregado = false

    /** dispositivos que o usuário escolheu (pelo nome), para voltar a usar quando forem replugados */
    private var entradaDesejada: String? = null
    private var saidaDesejada: String? = null
    /** ids da última lista, para saber se algo foi plugado ou tirado */
    private var idsAnteriores: Pair<Set<Int>, Set<Int>>? = null

    init {
        AudioEngine.create()
        _state.update { it.copy(unprocessedSupported = devices.unprocessedSupported) }
        AudioEngine.setPreset(_state.value.preset.toFloatArray())

        viewModelScope.launch {
            val s = repo.load()
            entradaDesejada = s.inputName
            saidaDesejada = s.outputName
            _state.update {
                it.copy(
                    presets = s.presets, presetSel = s.presetSel, preset = s.presets[s.presetSel],
                    lowLatency = s.lowLatency, bpm = s.bpm, compasso = s.compasso, metroVol = s.metroVol,
                )
            }
            AudioEngine.setPreset(_state.value.preset.toFloatArray())
            enviarMetronomo()
            carregado = true

            combine(devices.inputs, devices.outputs) { i, o -> i to o }.collect { (i, o) -> listaMudou(i, o) }
        }
    }

    private fun listaMudou(i: List<AudioDevice>, o: List<AudioDevice>) {
        val s = _state.value
        // o dispositivo em uso sumiu (fone tirado, USB removido...): volta para o padrão;
        // o desejado voltou (replugado): usa de novo
        val novoIn = i.firstOrNull { it.id == s.inputId && it.id != 0 }?.id
            ?: i.firstOrNull { entradaDesejada != null && it.nome == entradaDesejada }?.id ?: 0
        val novoOut = o.firstOrNull { it.id == s.outputId && it.id != 0 }?.id
            ?: o.firstOrNull { saidaDesejada != null && it.nome == saidaDesejada }?.id ?: 0
        _state.update { it.copy(inputs = i, outputs = o, inputId = novoIn, outputId = novoOut) }

        val ids = i.map { it.id }.toSet() to o.map { it.id }.toSet()
        val algoMudou = idsAnteriores != null && idsAnteriores != ids
        idsAnteriores = ids
        val escolhaMudou = novoIn != s.inputId || novoOut != s.outputId
        // No "Padrão do sistema" quem reabre é o C++, quando o Android avisa a desconexão.
        // Algumas versões não avisam: se algo foi plugado ou tirado, reabre por garantia.
        val padraoAfetado = algoMudou && (novoIn == 0 || novoOut == 0)
        if (s.running && (escolhaMudou || padraoAfetado)) {
            Log.i(TAG, "dispositivos mudaram; reabrindo (entrada $novoIn, saída $novoOut)")
            reabrir()
        }
    }

    // ------------------------------------------------------------------ áudio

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
        val s = _state.value
        entradaDesejada = s.inputs.firstOrNull { it.id == id && id != 0 }?.nome
        _state.update { it.copy(inputId = id) }
        salvarConfig()
        if (s.running) reabrir()
    }

    fun escolherSaida(id: Int) {
        val s = _state.value
        saidaDesejada = s.outputs.firstOrNull { it.id == id && id != 0 }?.nome
        _state.update { it.copy(outputId = id) }
        salvarConfig()
        if (s.running) reabrir()
    }

    fun setLowLatency(on: Boolean) {
        _state.update { it.copy(lowLatency = on) }
        salvarConfig()
        if (_state.value.running) reabrir()
    }

    fun alternarMudo() {
        val m = !_state.value.muted
        AudioEngine.setMute(m)
        _state.update { it.copy(muted = m) }
    }

    fun avisarSemPermissao() {
        _state.update { it.copy(error = "Sem a permissão do microfone o app não consegue ouvir a guitarra.") }
    }

    // ------------------------------------------------------------------ preset em uso

    /** Muda um parâmetro: vai para o motor na hora, sem esperar salvar. */
    fun mudar(f: (Preset) -> Preset) {
        val p = f(_state.value.preset)
        _state.update { it.copy(preset = p) }
        AudioEngine.setPreset(p.toFloatArray())
    }

    // ------------------------------------------------------------------ presets salvos

    fun escolherPreset(i: Int) {
        val s = _state.value
        if (i !in s.presets.indices) return
        val p = s.presets[i]
        _state.update { it.copy(presetSel = i, preset = p) }
        AudioEngine.setPreset(p.toFloatArray())
        salvarConfig()
    }

    /** Grava as mudanças no preset selecionado. */
    fun salvarPreset() {
        val s = _state.value
        val lista = s.presets.toMutableList().also { it[s.presetSel] = s.preset }
        _state.update { it.copy(presets = lista) }
        salvarConfig()
    }

    fun renomearPreset(nome: String) {
        val n = nome.trim().take(31).ifEmpty { return }
        val s = _state.value
        val lista = s.presets.toMutableList().also { it[s.presetSel] = it[s.presetSel].copy(nome = n) }
        _state.update { it.copy(presets = lista, preset = it.preset.copy(nome = n)) }
        salvarConfig()
    }

    /** Volta o preset em uso para o que está salvo. */
    fun desfazerMudancas() = escolherPreset(_state.value.presetSel)

    fun restaurarFabrica() {
        _state.update { it.copy(presets = Preset.FABRICA) }
        escolherPreset(_state.value.presetSel)
    }

    // ------------------------------------------------------------------ metrônomo

    fun setMetronomo(on: Boolean) { _state.update { it.copy(metroOn = on) }; enviarMetronomo() }
    fun setBpm(v: Float) { _state.update { it.copy(bpm = v.roundToInt().toFloat().coerceIn(30f, 240f)) }; enviarMetronomo(); salvarConfig() }
    fun setCompasso(v: Int) { _state.update { it.copy(compasso = v) }; enviarMetronomo(); salvarConfig() }
    fun setMetroVol(v: Float) { _state.update { it.copy(metroVol = v) }; enviarMetronomo(); salvarConfig() }

    private fun enviarMetronomo() {
        val s = _state.value
        AudioEngine.setMetronome(s.metroOn, s.bpm, s.compasso, s.metroVol)
    }

    fun batidaAtual(): Int = AudioEngine.getBeat()

    // ------------------------------------------------------------------ afinador

    /** Roda enquanto a aba Afinador estiver aberta (chamar de um LaunchedEffect). */
    suspend fun rodarAfinador() {
        var freq = 0f
        var ponteiro = 0f
        while (true) {
            val f = withContext(Dispatchers.Default) { AudioEngine.getFrequency() }
            // mesma suavização do app do PC
            freq = if (f > 0) {
                if (freq > 0 && abs(f - freq) / freq < 0.03f) 0.7f * freq + 0.3f * f else f
            } else 0f
            if (freq > 0) {
                val n = nota(freq)
                ponteiro += 0.35f * (n.cents - ponteiro)
                _tuner.value = TunerState(freq, ponteiro, n.nome, n.cientifico, n.cents)
            } else {
                _tuner.value = TunerState(centsPonteiro = ponteiro * 0.8f)
                ponteiro *= 0.8f
            }
            delay(50)
        }
    }

    // ------------------------------------------------------------------ interno

    private fun salvarConfig() {
        if (!carregado) return
        val s = _state.value
        val cfg = Settings(
            presets = s.presets, presetSel = s.presetSel,
            inputName = entradaDesejada, outputName = saidaDesejada,
            lowLatency = s.lowLatency, bpm = s.bpm, compasso = s.compasso, metroVol = s.metroVol,
        )
        viewModelScope.launch { repo.save(cfg) }
    }

    private fun reabrir() {
        viewModelScope.launch { abrir() }
    }

    private suspend fun abrir() = engineLock.withLock {
        val s = _state.value
        _state.update { it.copy(busy = true, error = null, aviso = null) }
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
                    if (info.fellBack && (_state.value.inputId != 0 || _state.value.outputId != 0)) {
                        _state.update {
                            it.copy(inputId = 0, outputId = 0,
                                aviso = "Os dispositivos escolhidos não abriram; tocando no padrão do sistema.")
                        }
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

    data class Nota(val nome: String, val cientifico: String, val cents: Float)

    companion object {
        private const val TAG = "GuitarraAmp"
        private val PT = arrayOf("Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si")
        private val EN = arrayOf("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

        /** pico linear -> 0..1 numa escala de -60..0 dB */
        fun escala(p: Float): Float {
            if (p <= 0.001f) return 0f
            return ((20f * log10(p) + 60f) / 60f).coerceIn(0f, 1f)
        }

        /** Frequência -> nota em português, nome científico (E2, A2...) e desvio em cents. */
        fun nota(freq: Float): Nota {
            val midi = 69f + 12f * log2(freq / 440f)
            val m = midi.roundToInt()
            val i = ((m % 12) + 12) % 12
            return Nota(PT[i], "${EN[i]}${Math.floorDiv(m, 12) - 1}", (midi - m) * 100f)
        }
    }
}
