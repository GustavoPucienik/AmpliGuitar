package app.guitarraamp.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val Laranja = Color(0xFFFF8C1A)
val Verde = Color(0xFF4CC36A)
val Vermelho = Color(0xFFE5484D)

private val esquema = darkColorScheme(
    primary = Laranja,
    onPrimary = Color.Black,
    secondary = Laranja,
    onSecondary = Color.Black,
    background = Color(0xFF181818),
    onBackground = Color(0xFFE8E8E8),
    surface = Color(0xFF202020),
    onSurface = Color(0xFFE8E8E8),
    surfaceVariant = Color(0xFF2C2C2C),
    onSurfaceVariant = Color(0xFFBDBDBD),
    error = Vermelho,
)

@Composable
fun GuitarraAmpTema(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = esquema, content = content)
}
