# GuitarraAmp 2 (PC)

Amplificador de guitarra para Windows e Linux.

![Tela do GuitarraAmp 2](tela.png)

## Recursos

- Ganho, noise gate, distorção e equalizador (graves, médios, agudos)
- Caixa interna ou IR de caixa (.wav)
- Eco e reverb
- Afinador, metrônomo e gravação em WAV
- 6 presets: Limpo, Limpo Strato (pos. 4), Crunch, Rock, Metal e Solo

## Uso

Veja o [LEIA-ME.txt](LEIA-ME.txt): como ligar a guitarra, abrir o programa, atalhos e problemas comuns.

## Compilar

Veja [codigo/COMPILAR.txt](codigo/COMPILAR.txt).

## Código

| Arquivo | O que faz |
|---|---|
| `codigo/app.c` | Janela (raylib + raygui) |
| `codigo/audio.c` | Áudio (miniaudio), arquivos e gravação |
| `codigo/motor.h` | Processamento de som (compartilhado com a versão Android) |
| `codigo/plataforma.h` | Ligação entre janela e áudio |

Bibliotecas: miniaudio (domínio público/MIT-0), raylib e raygui (zlib), fonte DejaVu.
As licenças estão na pasta `codigo`.
