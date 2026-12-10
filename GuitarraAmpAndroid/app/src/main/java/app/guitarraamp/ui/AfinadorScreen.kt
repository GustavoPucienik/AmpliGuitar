package app.guitarraamp.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sin

private val Amarelo = Color(0xFFE5C23A)
private val Linha = Color(0xFF444444)

@Composable
fun AfinadorScreen(state: UiState, vm: MainViewModel) {
    // o afinador só roda com a aba aberta e o áudio ligado
    if (state.running) LaunchedEffect(Unit) { vm.rodarAfinador() }
    val t by vm.tuner.collectAsStateWithLifecycle()
    val temNota = state.running && t.freq > 0
    val ac = abs(t.cents)
    val cor = when {
        !temNota -> Linha
        ac < 5 -> Verde
        ac < 20 -> Amarelo
        else -> Vermelho
    }

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Canvas(Modifier.fillMaxWidth().widthIn(max = 420.dp).aspectRatio(1.6f)) {
            val raio = size.width * 0.42f
            val c = Offset(size.width / 2, size.height * 0.92f)
            val arco = Size(raio * 2, raio * 2)
            val topo = Offset(c.x - raio, c.y - raio)
            val traco = raio * 0.09f
            // ±50 cents = ±60 graus em volta do topo (-90°)
            drawArc(Linha, -150f, 120f, false, topo, arco, style = Stroke(traco))
            drawArc(Amarelo.copy(alpha = 0.55f), -90f - 24f, 48f, false, topo, arco, style = Stroke(traco))
            drawArc(Verde, -90f - 6f, 12f, false, topo, arco, style = Stroke(traco))
            for (k in -50..50 step 10) {
                val a = Math.toRadians(-90.0 + k * 1.2).toFloat()
                val r1 = if (k % 50 == 0) raio * 0.78f else raio * 0.85f
                drawLine(
                    Color(0xFF8A8A8A),
                    Offset(c.x + cos(a) * r1, c.y + sin(a) * r1),
                    Offset(c.x + cos(a) * (raio + traco / 2), c.y + sin(a) * (raio + traco / 2)),
                    strokeWidth = 2.dp.toPx(),
                )
            }
            val lim = t.centsPonteiro.coerceIn(-50f, 50f)
            val a = Math.toRadians(-90.0 + lim * 1.2).toFloat()
            drawLine(cor, c, Offset(c.x + cos(a) * raio * 0.9f, c.y + sin(a) * raio * 0.9f),
                strokeWidth = 5.dp.toPx(), cap = StrokeCap.Round)
            drawCircle(cor, radius = 8.dp.toPx(), center = c)
        }

        when {
            !state.running -> {
                Text("--", fontSize = 56.sp, color = Linha)
                Text("Ligue o áudio na aba Tocar para afinar.", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
            !temNota -> {
                Text("--", fontSize = 56.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text("Toque uma corda solta.", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
            else -> {
                Text(t.nota, fontSize = 56.sp, fontWeight = FontWeight.Bold, color = cor)
                Text(
                    "${t.cientifico}   %+.0f cents   %.1f Hz".format(t.cents, t.freq),
                    style = MaterialTheme.typography.titleMedium,
                )
                Text(
                    when {
                        ac < 5 -> "afinado!"
                        t.cents < 0 -> "suba (aperte a tarraxa)"
                        else -> "desça (afrouxe a tarraxa)"
                    },
                    color = cor, style = MaterialTheme.typography.titleLarge,
                )
            }
        }
        Text(
            "Cordas soltas: Mi2 Lá2 Ré3 Sol3 Si3 Mi4",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.padding(top = 12.dp),
        )
    }
}
