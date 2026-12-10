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

Ouça de preferência num fone com fio: Bluetooth sempre atrasa 150–300 ms.
