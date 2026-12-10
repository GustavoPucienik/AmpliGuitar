package app.guitarraamp.ui

import android.content.res.Configuration
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Star
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel

private data class Aba(val titulo: String, val icone: ImageVector)

private val abas = listOf(
    Aba("Tocar", Icons.Filled.PlayArrow),
    Aba("Amp", Icons.Filled.Settings),
    Aba("Efeitos", Icons.Filled.Star),
    Aba("Afinador", Icons.Filled.Build),
    Aba("Metrônomo", Icons.Filled.DateRange),
)

@Composable
fun App(vm: MainViewModel = viewModel()) {
    val state by vm.state.collectAsStateWithLifecycle()
    var aba by rememberSaveable { mutableIntStateOf(0) }

    // tela sempre ligada enquanto o áudio estiver ativo
    val view = LocalView.current
    DisposableEffect(state.running) {
        view.keepScreenOn = state.running
        onDispose { view.keepScreenOn = false }
    }

    Scaffold(
        bottomBar = {
            NavigationBar {
                abas.forEachIndexed { i, a ->
                    NavigationBarItem(
                        selected = aba == i,
                        onClick = { aba = i },
                        icon = { Icon(a.icone, contentDescription = a.titulo) },
                        label = { Text(a.titulo, maxLines = 1) },
                    )
                }
            }
        },
    ) { pad ->
        Box(Modifier.padding(pad).fillMaxSize()) {
            val paisagem = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
            when (aba) {
                0 -> TocarScreen(state, vm)
                1, 2 -> if (paisagem) {
                    // em paisagem, Amp e Efeitos ficam lado a lado
                    Row(Modifier.fillMaxSize()) {
                        AmpScreen(state, vm, Modifier.weight(1f))
                        EfeitosScreen(state, vm, Modifier.weight(1f))
                    }
                } else if (aba == 1) AmpScreen(state, vm) else EfeitosScreen(state, vm)
                3 -> AfinadorScreen(state, vm)
                else -> MetronomoScreen(state, vm)
            }
        }
    }
}

