package app.guitarraamp

import app.guitarraamp.data.Preset
import app.guitarraamp.data.Settings
import app.guitarraamp.ui.MainViewModel
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class PresetTest {

    @Test
    fun toFloatArray_segueAOrdemDoStructPreset() {
        val p = Preset(
            nome = "X", ganhoDb = 1f, gateOn = true, gateDb = 2f, distOn = false, dist = 3f,
            graves = 4f, medios = 5f, agudos = 6f, caixaOn = true, ecoOn = false, ecoMs = 7f, ecoMix = 8f,
            revOn = true, revTam = 9f, revMix = 10f, volume = 11f,
        )
        val esperado = floatArrayOf(1f, 1f, 2f, 0f, 3f, 4f, 5f, 6f, 1f, 0f, 7f, 8f, 1f, 9f, 10f, 11f)
        assertArrayEquals(esperado, p.toFloatArray(), 0f)
    }

    @Test
    fun presetPadrao_igualAoPRESET_PADRAO_doMotor() {
        // motor.h: {"Limpo", 4, 1, -60, 0, 8, 0, 0, 1.5, 1, 0, 350, 0.3, 1, 0.45, 0.18, 0.7}
        assertEquals(Preset(), Preset.FABRICA[0])
    }

    @Test
    fun fabrica_temOsSeisDoPc() {
        assertEquals(
            listOf("Limpo", "Limpo Strato (pos. 4)", "Crunch", "Rock", "Metal", "Solo"),
            Preset.FABRICA.map { it.nome },
        )
        assertEquals(Preset.QTD, Preset.FABRICA.size)
        assertTrue(Preset.FABRICA[5].ecoOn)   // Solo já vem com eco
    }

    @Test
    fun settings_idaEVoltaPeloJson() {
        val presets = Preset.FABRICA.toMutableList().also { it[2] = it[2].copy(nome = "Meu crunch", dist = 22f) }
        val s = Settings(
            presets = presets, presetSel = 2, inputName = "USB: Interface", outputName = "Fone com fio (P2)",
            lowLatency = false, bpm = 132f, compasso = 3, metroVol = 0.8f,
        )
        assertEquals(s, Settings.decode(Settings.encode(s)))
    }

    @Test
    fun settings_textoInvalidoVoltaAoPadrao() {
        assertEquals(Settings(), Settings.decode(null))
        assertEquals(Settings(), Settings.decode(""))
        assertEquals(Settings(), Settings.decode("{isso não é json"))
    }

    @Test
    fun settings_valoresForaDoLugarSaoCorrigidos() {
        val s = Settings.decode("""{"presets":[],"presetSel":9,"bpm":999,"compasso":5,"metroVol":3,"campoNovo":1}""")
        assertEquals(Preset.FABRICA, s.presets)
        assertEquals(5, s.presetSel)
        assertEquals(240f, s.bpm)
        assertEquals(4, s.compasso)
        assertEquals(1f, s.metroVol)
    }

    @Test
    fun nota_cordasSoltas() {
        val esperado = listOf(82.41f to "Mi" to "E2", 110f to "Lá" to "A2", 146.83f to "Ré" to "D3",
            196f to "Sol" to "G3", 246.94f to "Si" to "B3", 329.63f to "Mi" to "E4")
        for ((par, cient) in esperado) {
            val n = MainViewModel.nota(par.first)
            assertEquals(par.second, n.nome)
            assertEquals(cient, n.cientifico)
            assertTrue("cents ${n.cents}", kotlin.math.abs(n.cents) < 1f)
        }
        val desafinado = MainViewModel.nota(108.9f)   // Lá baixo
        assertEquals("Lá", desafinado.nome)
        assertTrue(desafinado.cents < -10f)
    }
}
