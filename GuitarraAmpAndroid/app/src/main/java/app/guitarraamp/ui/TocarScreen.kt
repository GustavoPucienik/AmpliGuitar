package app.guitarraamp.ui

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import app.guitarraamp.audio.AudioDevice
import kotlin.math.roundToInt

@Composable
fun TocarScreen(state: UiState, vm: MainViewModel) {
    val context = LocalContext.current
    var explicar by remember { mutableStateOf(false) }

    val permissoes = buildList {
        add(Manifest.permission.RECORD_AUDIO)
        if (Build.VERSION.SDK_INT >= 33) add(Manifest.permission.POST_NOTIFICATIONS)
    }.toTypedArray()

    val pedir = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { r ->
        if (r[Manifest.permission.RECORD_AUDIO] == true) vm.ligar() else vm.avisarSemPermissao()
    }

    fun temMicrofone() = ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) ==
        PackageManager.PERMISSION_GRANTED

    if (explicar) {
        AlertDialog(
            onDismissRequest = { explicar = false },
            title = { Text("Acesso ao microfone") },
            text = {
                Text(
                    "A guitarra entra no celular pela entrada de microfone (splitter P2) ou pela " +
                        "interface USB. O GuitarraAmp precisa dessa permissão para ouvir a guitarra; " +
                        "nada é gravado sem você pedir.",
                )
            },
            confirmButton = {
                TextButton(onClick = { explicar = false; pedir.launch(permissoes) }) { Text("Continuar") }
            },
            dismissButton = { TextButton(onClick = { explicar = false }) { Text("Agora não") } },
        )
    }

    Column(
        Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        Text("GuitarraAmp", style = MaterialTheme.typography.headlineSmall, color = Laranja, fontWeight = FontWeight.Bold)

        // ---- liga / desliga ----
        Button(
            onClick = {
                when {
                    state.running -> vm.desligar()
                    temMicrofone() -> vm.ligar()
                    else -> explicar = true
                }
            },
            enabled = !state.busy,
            modifier = Modifier.fillMaxWidth().height(64.dp),
            colors = if (state.running) ButtonDefaults.buttonColors(containerColor = Color(0xFF3A3A3A), contentColor = Color.White)
            else ButtonDefaults.buttonColors(),
        ) {
            Text(
                when {
                    state.busy -> "Abrindo..."
                    state.running -> "Desligar"
                    else -> "Ligar"
                },
                style = MaterialTheme.typography.titleLarge,
            )
        }

        state.error?.let { Text(it, color = Vermelho) }

        // ---- dispositivos ----
        Seletor("Entrada", state.inputs, state.inputId, vm::escolherEntrada)
        Seletor("Saída", state.outputs, state.outputId, vm::escolherSaida)
        if (state.outputIsBluetooth) {
            Text(
                "Bluetooth sempre atrasa 150–300 ms. Para tocar, prefira fone com fio.",
                color = Laranja, style = MaterialTheme.typography.bodySmall,
            )
        }

        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.heightIn(min = 48.dp)) {
            Column(Modifier.weight(1f)) {
                Text(if (state.lowLatency) "Latência baixa" else "Estável (buffer maior)")
                Text(
                    "Se o som picotar, troque para Estável.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            Switch(checked = state.lowLatency, onCheckedChange = vm::setLowLatency)
        }

        // ---- medidores ----
        Medidor("Entrada", state.meterIn)
        Medidor("Saída", state.meterOut)
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                if (state.running) "Latência: ${state.latencyMs.roundToInt()} ms" else "Latência: –",
                style = MaterialTheme.typography.titleMedium,
                modifier = Modifier.weight(1f),
            )
            if (state.clip) {
                Text(
                    "CLIP!",
                    color = Color.White,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier.clip(RoundedCornerShape(6.dp)).background(Vermelho).padding(horizontal = 10.dp, vertical = 4.dp),
                )
            }
        }
        if (state.running) {
            val i = state.info
            Text(
                "Entrada ${i.inRate} Hz · ${i.inChannels} canal(is) · ${if (i.inExclusive) "exclusivo" else "compartilhado"} · " +
                    when {
                        !i.unprocessed -> "VoiceRecognition"
                        state.unprocessedSupported -> "sem processamento"
                        else -> "sem processamento pedido (o aparelho não confirma)"
                    } +
                    "\nSaída ${i.outRate} Hz · ${if (i.outExclusive) "exclusivo" else "compartilhado"} · " +
                    "buffer ${i.outBuffer} (burst ${i.outBurst}) · falhas ${i.xruns} · reaberturas ${i.restarts}" +
                    "\nFaltas na entrada ${i.shortfalls} · correções de relógio ${i.corrections}",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }

        // ---- mudo ----
        Button(
            onClick = vm::alternarMudo,
            modifier = Modifier.fillMaxWidth().height(64.dp),
            colors = if (state.muted) ButtonDefaults.buttonColors(containerColor = Vermelho, contentColor = Color.White)
            else ButtonDefaults.buttonColors(containerColor = Color(0xFF3A3A3A), contentColor = Color.White),
        ) {
            Text(if (state.muted) "MUDO (toque para voltar)" else "Mudo", style = MaterialTheme.typography.titleLarge)
        }

        // ---- ajustes rápidos (o resto vem na aba Amp) ----
        Controle("Ganho", "${state.preset.ganhoDb.roundToInt()} dB", state.preset.ganhoDb, -12f..36f, vm::setGanho)
        Controle("Volume", "${(state.preset.volume * 100).roundToInt()}%", state.preset.volume, 0f..1.5f, vm::setVolume)
    }
}

@Composable
private fun Seletor(titulo: String, itens: List<AudioDevice>, selecionado: Int, onEscolher: (Int) -> Unit) {
    var aberto by remember { mutableStateOf(false) }
    val atual = itens.firstOrNull { it.id == selecionado }?.nome ?: "Padrão do sistema"
    Column {
        Text(titulo, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Box {
            OutlinedButton(onClick = { aberto = true }, modifier = Modifier.fillMaxWidth().heightIn(min = 52.dp)) {
                Text(atual, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                Icon(Icons.Filled.ArrowDropDown, contentDescription = null)
            }
            DropdownMenu(expanded = aberto, onDismissRequest = { aberto = false }) {
                itens.forEach { d ->
                    DropdownMenuItem(
                        text = { Text(d.nome, fontWeight = if (d.id == selecionado) FontWeight.Bold else FontWeight.Normal) },
                        onClick = { aberto = false; onEscolher(d.id) },
                        modifier = Modifier.heightIn(min = 48.dp),
                    )
                }
            }
        }
    }
}

@Composable
private fun Medidor(titulo: String, valor: Float) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(titulo, modifier = Modifier.width(72.dp))
        Box(
            Modifier.weight(1f).height(18.dp).clip(RoundedCornerShape(4.dp)).background(Color(0xFF2C2C2C)),
        ) {
            val cor = when {
                valor > 0.95f -> Vermelho
                valor > 0.8f -> Laranja
                else -> Verde
            }
            Box(Modifier.fillMaxHeight().fillMaxWidth(valor.coerceIn(0f, 1f)).background(cor))
        }
    }
}

@Composable
private fun Controle(
    titulo: String,
    texto: String,
    valor: Float,
    faixa: ClosedFloatingPointRange<Float>,
    onMudar: (Float) -> Unit,
) {
    Column {
        Row {
            Text(titulo, modifier = Modifier.weight(1f))
            Text(texto, color = Laranja)
        }
        Slider(value = valor, onValueChange = onMudar, valueRange = faixa, modifier = Modifier.heightIn(min = 48.dp))
    }
}
