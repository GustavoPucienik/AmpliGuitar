package app.guitarraamp.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

@Composable
fun AmpScreen(state: UiState, vm: MainViewModel, modifier: Modifier = Modifier) {
    val p = state.preset
    Column(
        modifier.verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Quadro("Amplificador") {
            Controle("Ganho", db(p.ganhoDb), p.ganhoDb, -12f..36f) { v -> vm.mudar { it.copy(ganhoDb = v) } }
            Chave("Noise gate", p.gateOn) { v -> vm.mudar { it.copy(gateOn = v) } }
            Controle("Limiar", "${p.gateDb.roundToInt()} dB", p.gateDb, -80f..-30f, p.gateOn) { v ->
                vm.mudar { it.copy(gateDb = v) }
            }
            Chave("Distorção", p.distOn) { v -> vm.mudar { it.copy(distOn = v) } }
            Controle("Quantidade", "${p.dist.roundToInt()}", p.dist, 1f..60f, p.distOn) { v ->
                vm.mudar { it.copy(dist = v) }
            }
        }
        Quadro("Equalizador") {
            Controle("Graves", db(p.graves), p.graves, -12f..12f) { v -> vm.mudar { it.copy(graves = v) } }
            Controle("Médios", db(p.medios), p.medios, -12f..12f) { v -> vm.mudar { it.copy(medios = v) } }
            Controle("Agudos", db(p.agudos), p.agudos, -12f..12f) { v -> vm.mudar { it.copy(agudos = v) } }
        }
        Quadro("Caixa") {
            Chave("Simular caixa de amplificador", p.caixaOn) { v -> vm.mudar { it.copy(caixaOn = v) } }
            Text(
                "Caixa interna. Carregar IR (.wav) chega na Etapa 4.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        Quadro("Saída") {
            Controle("Volume", "%.2f".format(p.volume), p.volume, 0f..1.5f) { v -> vm.mudar { it.copy(volume = v) } }
        }
        if (!state.running) {
            Text("O áudio está desligado: ligue na aba Tocar para ouvir.",
                color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = Modifier.fillMaxWidth())
        }
    }
}
