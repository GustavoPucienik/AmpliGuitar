package app.guitarraamp.data

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** Tudo que o app lembra entre uma abertura e outra. */
@Serializable
data class Settings(
    val presets: List<Preset> = Preset.FABRICA,
    val presetSel: Int = 0,
    /** dispositivos guardados pelo nome: o id muda quando o aparelho é replugado */
    val inputName: String? = null,
    val outputName: String? = null,
    val lowLatency: Boolean = true,
    val bpm: Float = 90f,
    val compasso: Int = 4,
    val metroVol: Float = 0.5f,
) {
    /** Corrige valores fora do lugar (arquivo antigo ou corrompido). */
    fun validado(): Settings = copy(
        presets = if (presets.size == Preset.QTD) presets else Preset.FABRICA,
        presetSel = presetSel.coerceIn(0, Preset.QTD - 1),
        bpm = bpm.coerceIn(30f, 240f),
        compasso = if (compasso in listOf(2, 3, 4, 6)) compasso else 4,
        metroVol = metroVol.coerceIn(0f, 1f),
    )

    companion object {
        private val json = Json { ignoreUnknownKeys = true; encodeDefaults = true }

        fun encode(s: Settings): String = json.encodeToString(serializer(), s)

        /** Texto inválido ou vazio volta para o padrão, nunca derruba o app. */
        fun decode(texto: String?): Settings {
            if (texto.isNullOrBlank()) return Settings()
            return try {
                json.decodeFromString(serializer(), texto).validado()
            } catch (e: Exception) {
                Settings()
            }
        }
    }
}
