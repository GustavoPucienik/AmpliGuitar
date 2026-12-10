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

        const val QTD = 6

        /** Mesmos presets de fábrica do app do PC (app.c, presets_fabrica). */
        val FABRICA: List<Preset> = listOf(
            Preset("Limpo", 4f, true, -60f, false, 8f, 0f, 0f, 1.5f, true, false, 350f, 0.30f, true, 0.45f, 0.18f, 0.70f),
            Preset("Limpo Strato (pos. 4)", 4f, true, -60f, false, 8f, -2f, 0f, 4f, true, false, 350f, 0.30f, true, 0.55f, 0.25f, 0.70f),
            Preset("Crunch", 8f, true, -58f, true, 4f, 1f, 2f, 1f, true, false, 350f, 0.30f, true, 0.40f, 0.12f, 0.65f),
            Preset("Rock", 10f, true, -55f, true, 12f, 2f, 1f, 2f, true, false, 350f, 0.30f, true, 0.40f, 0.10f, 0.60f),
            Preset("Metal", 12f, true, -50f, true, 35f, 4f, -4f, 3f, true, false, 350f, 0.30f, true, 0.30f, 0.05f, 0.55f),
            Preset("Solo", 10f, true, -55f, true, 18f, 0f, 4f, 2f, true, true, 380f, 0.25f, true, 0.60f, 0.20f, 0.60f),
        )
    }
}
