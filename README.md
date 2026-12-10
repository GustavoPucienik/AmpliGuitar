# AmpliGuitar

Amplificador de guitarra em software: ligue a guitarra no computador ou no celular,
aplique efeitos e ouça no fone.

| Pasta | O que é |
|---|---|
| [`GuitarraAmp2/`](GuitarraAmp2/) | Versão para PC (Windows/Linux), em C com raylib e miniaudio |
| [`GuitarraAmpAndroid/`](GuitarraAmpAndroid/) | Versão para Android (Kotlin + Compose + C++ com Oboe), em desenvolvimento |

As duas versões usam o mesmo motor de som, o `motor.h`: ganho, noise gate, distorção,
equalizador de 3 bandas, caixa (interna ou IR .wav), eco, reverb, metrônomo e afinador.

## Como ligar a guitarra

Um adaptador P10 → P2 simples **não funciona**. Use:

- um splitter P2 fone + microfone (TRRS), com a guitarra na saída rosa (microfone); ou
- uma interface de áudio USB.

Cuidados com o splitter P2:

- **Não deixe o volume da guitarra no zero.** A saída fica em curto e o celular pode entender
  como o botão play/pause do fone.
- **O som pode ficar abafado ou fraco.** A entrada de microfone do celular carrega demais o
  captador passivo. Uma interface com entrada de guitarra (alta impedância) resolve.

Ouça de preferência num fone com fio: Bluetooth sempre atrasa 150–300 ms.
