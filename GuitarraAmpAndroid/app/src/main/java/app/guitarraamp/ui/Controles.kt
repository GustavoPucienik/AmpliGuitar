package app.guitarraamp.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp

/** Slider com nome à esquerda e valor em laranja à direita (mínimo 48 dp de altura). */
@Composable
fun Controle(
    titulo: String,
    texto: String,
    valor: Float,
    faixa: ClosedFloatingPointRange<Float>,
    habilitado: Boolean = true,
    onMudar: (Float) -> Unit,
) {
    Column {
        Row {
            Text(titulo, modifier = Modifier.weight(1f),
                color = if (habilitado) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant)
            Text(texto, color = if (habilitado) Laranja else MaterialTheme.colorScheme.onSurfaceVariant)
        }
        Slider(value = valor.coerceIn(faixa), onValueChange = onMudar, valueRange = faixa, enabled = habilitado,
            modifier = Modifier.heightIn(min = 48.dp))
    }
}

/** Linha com texto e chave liga/desliga. */
@Composable
fun Chave(titulo: String, ligado: Boolean, onMudar: (Boolean) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth().heightIn(min = 48.dp)) {
        Text(titulo, modifier = Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
        Switch(checked = ligado, onCheckedChange = onMudar)
    }
}

/** Quadro com título, como os "GroupBox" do app do PC. */
@Composable
fun Quadro(titulo: String, modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    Card(
        modifier = modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
    ) {
        Column(Modifier.padding(14.dp)) {
            Text(titulo, color = Laranja, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.titleMedium)
            content()
        }
    }
}

fun db(v: Float) = "%+.0f dB".format(v)
