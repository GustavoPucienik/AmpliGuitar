package app.guitarraamp.audio

import android.content.Context
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/** Um dispositivo de áudio para o menu. id = 0 significa "padrão do sistema". */
data class AudioDevice(val id: Int, val nome: String, val tipo: Int)

/**
 * Lista entradas e saídas com AudioManager.getDevices() e avisa quando algo é plugado
 * ou removido (AudioDeviceCallback).
 */
class DeviceRepository(context: Context) {
    private val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager

    private val _inputs = MutableStateFlow<List<AudioDevice>>(emptyList())
    private val _outputs = MutableStateFlow<List<AudioDevice>>(emptyList())
    val inputs: StateFlow<List<AudioDevice>> = _inputs
    val outputs: StateFlow<List<AudioDevice>> = _outputs

    /** Chamado depois que a lista muda (no thread principal). */
    var onChanged: (() -> Unit)? = null

    private val callback = object : AudioDeviceCallback() {
        override fun onAudioDevicesAdded(added: Array<out AudioDeviceInfo>) = refresh()
        override fun onAudioDevicesRemoved(removed: Array<out AudioDeviceInfo>) = refresh()
    }

    init {
        refresh()
        am.registerAudioDeviceCallback(callback, Handler(Looper.getMainLooper()))
    }

    /**
     * O aparelho declara suportar entrada sem processamento (sem AGC / redução de ruído)?
     * Muitos aceitam o pedido InputPreset::Unprocessed e ignoram em silêncio, então só esta
     * propriedade confirma.
     */
    val unprocessedSupported: Boolean =
        am.getProperty(AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED) == "true"

    fun close() = am.unregisterAudioDeviceCallback(callback)

    fun refresh() {
        _inputs.value = listOf(AudioDevice(0, "Padrão do sistema", 0)) +
            nomear(am.getDevices(AudioManager.GET_DEVICES_INPUTS).filter { entradaUtil(it.type) }, true)
        _outputs.value = listOf(AudioDevice(0, "Padrão do sistema", 0)) +
            nomear(am.getDevices(AudioManager.GET_DEVICES_OUTPUTS).filter { saidaUtil(it.type) }, false)
        onChanged?.invoke()
    }

    private fun nomear(lista: List<AudioDeviceInfo>, entrada: Boolean): List<AudioDevice> {
        val base = lista.map { it to rotulo(it, entrada) }
        // o microfone interno costuma aparecer 2-3 vezes (baixo, trás...): numera os repetidos
        val contagem = base.groupingBy { it.second }.eachCount()
        val vistos = mutableMapOf<String, Int>()
        return base.map { (d, nome) ->
            val final = if ((contagem[nome] ?: 0) > 1) {
                val n = (vistos[nome] ?: 0) + 1
                vistos[nome] = n
                // getAddress() só existe a partir do Android 9 (API 28)
                val endereco = if (Build.VERSION.SDK_INT >= 28) d.address else ""
                val extra = endereco.takeIf { it.isNotBlank() } ?: "$n"
                "$nome ($extra)"
            } else nome
            AudioDevice(d.id, final, d.type)
        }
    }

    private fun rotulo(d: AudioDeviceInfo, entrada: Boolean): String {
        val produto = d.productName?.toString().orEmpty()
        return when (d.type) {
            AudioDeviceInfo.TYPE_BUILTIN_MIC -> "Microfone do celular"
            AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "Alto-falante"
            AudioDeviceInfo.TYPE_WIRED_HEADSET ->
                if (entrada) "Microfone da P2 (splitter)" else "Fone com fio (P2)"
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "Fone com fio (P2)"
            AudioDeviceInfo.TYPE_BLUETOOTH_A2DP -> "Bluetooth: $produto"
            AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> "Bluetooth (chamada): $produto"
            AudioDeviceInfo.TYPE_USB_DEVICE,
            AudioDeviceInfo.TYPE_USB_HEADSET,
            AudioDeviceInfo.TYPE_USB_ACCESSORY -> "USB: $produto"
            AudioDeviceInfo.TYPE_LINE_ANALOG -> "Linha analógica"
            AudioDeviceInfo.TYPE_HDMI -> "HDMI"
            TYPE_HEARING_AID -> "Aparelho auditivo: $produto"
            TYPE_BLE_HEADSET, TYPE_BLE_SPEAKER -> "Bluetooth LE: $produto"
            else -> "Tipo ${d.type}: $produto"
        }
    }

    private fun entradaUtil(t: Int) = t in setOf(
        AudioDeviceInfo.TYPE_BUILTIN_MIC,
        AudioDeviceInfo.TYPE_WIRED_HEADSET,
        AudioDeviceInfo.TYPE_USB_DEVICE,
        AudioDeviceInfo.TYPE_USB_HEADSET,
        AudioDeviceInfo.TYPE_USB_ACCESSORY,
        AudioDeviceInfo.TYPE_LINE_ANALOG,
        // microfones Bluetooth ficam de fora: usam o modo de ligação (som de telefone)
        // e só funcionam ativando esse modo à parte; para guitarra nunca servem
    )

    private fun saidaUtil(t: Int) = t in setOf(
        AudioDeviceInfo.TYPE_BUILTIN_SPEAKER,
        AudioDeviceInfo.TYPE_WIRED_HEADSET,
        AudioDeviceInfo.TYPE_WIRED_HEADPHONES,
        AudioDeviceInfo.TYPE_BLUETOOTH_A2DP,
        AudioDeviceInfo.TYPE_USB_DEVICE,
        AudioDeviceInfo.TYPE_USB_HEADSET,
        AudioDeviceInfo.TYPE_USB_ACCESSORY,
        AudioDeviceInfo.TYPE_LINE_ANALOG,
        AudioDeviceInfo.TYPE_HDMI,
        TYPE_HEARING_AID,
        TYPE_BLE_HEADSET,
        TYPE_BLE_SPEAKER,
    )

    companion object {
        // constantes de versões mais novas (API 28 e 31); os valores fixos funcionam em qualquer versão
        private const val TYPE_BLE_HEADSET = 26
        private const val TYPE_BLE_SPEAKER = 27
        private const val TYPE_HEARING_AID = 23   // API 28

        fun ehBluetooth(tipo: Int) = tipo == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP ||
            tipo == AudioDeviceInfo.TYPE_BLUETOOTH_SCO || tipo == TYPE_BLE_HEADSET || tipo == TYPE_BLE_SPEAKER
    }
}
