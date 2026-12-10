package app.guitarraamp.data

import android.content.Context
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.first

private val Context.dataStore by preferencesDataStore(name = "guitarraamp")

/** Guarda as configurações (presets, dispositivos, metrônomo) em JSON no DataStore. */
class PresetRepository(private val context: Context) {
    private val chave = stringPreferencesKey("settings_json")

    suspend fun load(): Settings = Settings.decode(context.dataStore.data.first()[chave])

    suspend fun save(s: Settings) {
        context.dataStore.edit { it[chave] = Settings.encode(s) }
    }
}
