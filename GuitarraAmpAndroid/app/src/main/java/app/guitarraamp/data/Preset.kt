package app.guitarraamp.data

import kotlinx.serialization.Serializable

/** Mesmos campos do struct Preset do motor.h. */
@Serializable
data class Preset(
    val nome: String = "Limpo",
    val ganhoDb: Float = 4f,        // -12..36
    val gateOn: Boolean = true,
    val gateDb: Float = -60f,       // -80..-30
    val distOn: Boolean = false,
    val dist: Float = 8f,           // 1..60
    val graves: Float = 0f,         // -12..12
    val medios: Float = 0f,
    val agudos: Float = 1.5f,
    val caixaOn: Boolean = true,
    val ecoOn: Boolean = false,
    val ecoMs: Float = 350f,        // 80..1000
    val ecoMix: Float = 0.3f,       // 0..0.8
    val revOn: Boolean = true,
    val revTam: Float = 0.45f,      // 0..1
    val revMix: Float = 0.18f,      // 0..1
    val volume: Float = 0.7f,       // 0..1.5
) {
    /** Ordem igual à do struct Preset (sem o nome), lida por Engine::setPreset. */
    fun toFloatArray(): FloatArray = floatArrayOf(
        ganhoDb, b(gateOn), gateDb, b(distOn), dist, graves, medios, agudos,
        b(caixaOn), b(ecoOn), ecoMs, ecoMix, b(revOn), revTam, revMix, volume,
    )

    companion object {
        private fun b(v: Boolean) = if (v) 1f else 0f
    }
}
