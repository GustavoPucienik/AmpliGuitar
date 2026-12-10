package app.guitarraamp.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import kotlin.math.roundToInt

private val COMPASSOS = listOf(2, 3, 4, 6)

@Composable
fun MetronomoScreen(state: UiState, vm: MainViewModel) {
    // luzes: lê a batida atual ~30 vezes/s
    val batida by produceState(-1, state.metroOn, state.running) {
        while (state.metroOn && state.running) {
            value = vm.batidaAtual()
            delay(30)
        }
        value = -1
    }

    Column(
        Modifier.verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Quadro("Metrônomo") {
            Chave("Ligado", state.metroOn, vm::setMetronomo)
            Row(
                Modifier.fillMaxWidth().padding(vertical = 8.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp, Alignment.CenterHorizontally),
            ) {
                for (i in 0 until state.compasso) {
                    val acesa = batida == i
                    val cor = when {
                        !acesa -> Color(0xFF3A3A3A)
                        i == 0 -> Laranja
                        else -> Verde
                    }
                    Box(Modifier.size(28.dp).background(cor, CircleShape))
                }
            }
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = { vm.setBpm(state.bpm - 1) }, modifier = Modifier.height(52.dp)) { Text("−") }
                Text(
                    "${state.bpm.roundToInt()} BPM",
                    style = MaterialTheme.typography.headlineSmall,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.weight(1f),
                    textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                )
                OutlinedButton(onClick = { vm.setBpm(state.bpm + 1) }, modifier = Modifier.height(52.dp)) { Text("+") }
            }
            Controle("Andamento", "${state.bpm.roundToInt()}", state.bpm, 30f..240f) { vm.setBpm(it) }

            Text("Compasso", modifier = Modifier.padding(top = 4.dp, bottom = 4.dp))
            SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth()) {
                COMPASSOS.forEachIndexed { i, c ->
                    SegmentedButton(
                        selected = state.compasso == c,
                        onClick = { vm.setCompasso(c) },
                        shape = SegmentedButtonDefaults.itemShape(i, COMPASSOS.size),
                        modifier = Modifier.height(48.dp),
                    ) { Text("$c") }
                }
            }
            Controle("Volume", "%.2f".format(state.metroVol), state.metroVol, 0f..1f) { vm.setMetroVol(it) }
            if (!state.running) {
                Text("Ligue o áudio na aba Tocar para ouvir o metrônomo.",
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    style = MaterialTheme.typography.bodySmall)
            }
        }
        Quadro("Gravação") {
            Text("Gravar em WAV chega na Etapa 4.", color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}
