package app.guitarraamp.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

@Composable
fun EfeitosScreen(state: UiState, vm: MainViewModel, modifier: Modifier = Modifier) {
    val p = state.preset
    Column(
        modifier.verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Quadro("Eco") {
            Chave("Ligado", p.ecoOn) { v -> vm.mudar { it.copy(ecoOn = v) } }
            Controle("Tempo", "${p.ecoMs.roundToInt()} ms", p.ecoMs, 80f..1000f, p.ecoOn) { v ->
                vm.mudar { it.copy(ecoMs = v) }
            }
            Controle("Mistura", "%.2f".format(p.ecoMix), p.ecoMix, 0f..0.8f, p.ecoOn) { v ->
                vm.mudar { it.copy(ecoMix = v) }
            }
        }
        Quadro("Reverb") {
            Chave("Ligado", p.revOn) { v -> vm.mudar { it.copy(revOn = v) } }
            Controle("Tamanho", "%.2f".format(p.revTam), p.revTam, 0f..1f, p.revOn) { v ->
                vm.mudar { it.copy(revTam = v) }
            }
            Controle("Mistura", "%.2f".format(p.revMix), p.revMix, 0f..1f, p.revOn) { v ->
                vm.mudar { it.copy(revMix = v) }
            }
        }
    }
}
