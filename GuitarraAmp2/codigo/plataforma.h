/*
 * plataforma.h - áudio (miniaudio) e coisas do sistema operacional.
 * Fica separado da janela porque o <windows.h> conflita com o raylib.
 */
#ifndef PLATAFORMA_H
#define PLATAFORMA_H

#include <stdio.h>
#include "motor.h"

#define MAX_DISP 32
#define NOME_DISP 128

typedef struct {
    int  qtd_in, qtd_out;
    char in[MAX_DISP][NOME_DISP];
    char out[MAX_DISP][NOME_DISP];
} ListaDispositivos;

int   audio_iniciar(void);
void  audio_finalizar(void);
void  audio_listar(ListaDispositivos *l);
/* idx = -1 usa o padrão do sistema. Devolve 1 se abriu; msg recebe o motivo do erro. */
/* bloco: período pedido em quadros no Windows (0 = 128); maior = mais latência, menos estalos. */
int   audio_abrir(Motor *m, int idx_in, int idx_out, int exclusivo, int bloco, char *msg, int tam_msg);
void  audio_fechar(void);
int   audio_aberto(void);
int   audio_tocando(void);   /* aberto e rodando (0 se o dispositivo caiu) */
float audio_latencia_ms(void);      /* buffers de entrada + saída, como o dispositivo aceitou */
float audio_periodo_ms(void);       /* maior período (bloco) entre entrada e saída */
int   audio_taxa_dispositivo(void); /* taxa interna da saída, em Hz */
int   audio_exclusivo(void);        /* 1 se abriu em modo exclusivo */
const char *audio_nome_entrada(void);
const char *audio_nome_saida(void);
const char *audio_backend(void);

/* Lê um .wav (ou .mp3/.flac) e converte para mono 48 kHz. Quem chama libera *amostras com free(). */
int   arquivo_ler_audio(const char *caminho, float **amostras, int *n, int max_n, char *erro, int tam_erro);

/* Gravação em WAV 16 bits mono 48 kHz */
int   gravador_iniciar(const char *caminho);
void  gravador_escrever(const float *amostras, int n);
void  gravador_parar(void);

/* Sistema */
int   dialogo_abrir_wav(char *caminho, int tam);          /* só Windows; devolve 1 se escolheu */
void  pasta_programa(char *out, int tam);                 /* termina com / ou \ */
void  criar_pasta(const char *caminho);
FILE *abrir_arquivo(const char *caminho, const char *modo); /* caminho em UTF-8 */
void  abrir_pasta(const char *caminho);
void  data_hora(char *out, int tam);                      /* AAAA-MM-DD_HH-MM-SS */

#endif
