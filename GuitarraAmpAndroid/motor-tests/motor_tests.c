/*
 * motor_tests.c - testes do motor.h fora do Android
 *
 * Compila no computador (llvm-mingw / gcc / clang) e também como executável
 * Android (NDK), para medir o desempenho no próprio celular:
 *   ver run_tests.sh
 */
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include "../app/src/main/cpp/motor.h"

#define PI_D 3.14159265358979323846

static int falhas = 0, testes = 0;

#define CONFERE(cond, ...)                                               \
    do {                                                                 \
        testes++;                                                        \
        if (!(cond)) { falhas++; printf("  FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    } while (0)

/* o motor.h só liga o flush-to-zero em x86; no ARM é o engine.cpp que liga */
static void ligar_ftz(void)
{
#if defined(__aarch64__)
    uint64_t fpcr;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= (1ull << 24);
    __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
#endif
}

static double agora(void)
{
    struct timespec t;
#ifdef _WIN32
    timespec_get(&t, TIME_UTC);
#else
    clock_gettime(CLOCK_MONOTONIC, &t);   /* timespec_get só existe no Android 10+ */
#endif
    return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

/* gerador simples e repetível */
static uint32_t semente = 12345;
static float ruido(void)
{
    semente = semente * 1664525u + 1013904223u;
    return (float)((semente >> 8) & 0xFFFF) / 32768.0f - 1.0f;
}

/* "corda" sintética: fundamental + harmônicos com decaimento */
static float corda(double t, float f)
{
    double env = exp(-t * 1.5);
    double s = sin(2 * PI_D * f * t) + 0.5 * sin(2 * PI_D * 2 * f * t) + 0.25 * sin(2 * PI_D * 3 * f * t)
             + 0.12 * sin(2 * PI_D * 4 * f * t);
    return (float)(0.25 * env * s);
}

static const Preset FABRICA[6] = {
    {"Limpo",                 4,   1,   -60,   0,   8,   0,   0,   1.5f, 1,  0,  350,  0.30f, 1, 0.45f, 0.18f, 0.70f},
    {"Limpo Strato (pos. 4)", 4,   1,   -60,   0,   8,  -2,   0,   4,    1,  0,  350,  0.30f, 1, 0.55f, 0.25f, 0.70f},
    {"Crunch",                8,   1,   -58,   1,   4,   1,   2,   1,    1,  0,  350,  0.30f, 1, 0.40f, 0.12f, 0.65f},
    {"Rock",                  10,  1,   -55,   1,   12,  2,   1,   2,    1,  0,  350,  0.30f, 1, 0.40f, 0.10f, 0.60f},
    {"Metal",                 12,  1,   -50,   1,   35,  4,  -4,   3,    1,  0,  350,  0.30f, 1, 0.30f, 0.05f, 0.55f},
    {"Solo",                  10,  1,   -55,   1,   18,  0,   4,   2,    1,  1,  380,  0.25f, 1, 0.60f, 0.20f, 0.60f},
};

#define BLOCO 192
static float in_buf[BLOCO * 2], out_buf[BLOCO * 2];

/* ------------------------------------------------------------------ */
static void teste_afinador(void)
{
    printf("Afinador: 6 cordas soltas\n");
    static const float cordas[6] = {82.41f, 110.00f, 146.83f, 196.00f, 246.94f, 329.63f};
    static const char *nomes[6] = {"Mi2", "Lá2", "Ré3", "Sol3", "Si3", "Mi4"};
    static Motor m;
    for (int c = 0; c < 6; c++) {
        motor_iniciar(&m);
        long n = 0;
        for (int b = 0; b < TAXA / 2 / BLOCO; b++) {   /* meio segundo de corda */
            for (int i = 0; i < BLOCO; i++, n++) in_buf[i] = corda((double)n / TAXA, cordas[c]);
            motor_bloco(&m, in_buf, 1, out_buf, 2, BLOCO);
        }
        float f = motor_frequencia(&m);
        float cents = f > 0 ? 1200.0f * log2f(f / cordas[c]) : 9999.0f;
        printf("  %-4s esperado %6.2f Hz, medido %7.2f Hz (%+.1f cents)\n", nomes[c], cordas[c], f, cents);
        CONFERE(fabsf(cents) < 3.0f, "afinador errou %s: %.2f Hz", nomes[c], f);
        motor_liberar(&m);
    }
    /* silêncio: sem nota */
    motor_iniciar(&m);
    memset(in_buf, 0, sizeof in_buf);
    for (int b = 0; b < 200; b++) motor_bloco(&m, in_buf, 1, out_buf, 2, BLOCO);
    CONFERE(motor_frequencia(&m) == 0.0f, "afinador inventou nota no silêncio");
    motor_liberar(&m);
}

/* ------------------------------------------------------------------ */
static int bloco_valido(const float *o, int n, float *pico)
{
    for (int i = 0; i < n; i++) {
        if (!isfinite(o[i]) || o[i] > 1.0f || o[i] < -1.0f) return 0;
        if (fabsf(o[i]) > *pico) *pico = fabsf(o[i]);
    }
    return 1;
}

static void teste_sem_nan(void)
{
    printf("Saída finita e entre -1 e 1\n");
    static Motor m;
    Preset extremos = {"Extremo", 36, 1, -30, 1, 60, 12, 12, 12, 1, 1, 1000, 0.8f, 1, 1.0f, 1.0f, 1.5f};
    Preset lista[7];
    memcpy(lista, FABRICA, sizeof FABRICA);
    lista[6] = extremos;
    for (int p = 0; p < 7; p++) {
        motor_iniciar(&m);
        m.p = lista[p];
        int ok = 1; float pico = 0; long n = 0;
        /* 3 s: ruído alto, acorde, entrada saturada e depois silêncio */
        for (int b = 0; b < 3 * TAXA / BLOCO; b++) {
            for (int i = 0; i < BLOCO; i++, n++) {
                float x;
                if (n < TAXA / 2) x = ruido();
                else if (n < TAXA) x = corda((double)(n - TAXA / 2) / TAXA, 110) * 3.0f;
                else if (n < TAXA + TAXA / 4) x = (n & 64) ? 1.0f : -1.0f;
                else x = 0.0f;
                in_buf[2 * i] = x; in_buf[2 * i + 1] = 0.01f * ruido();   /* estéreo: um canal quase vazio */
            }
            motor_bloco(&m, in_buf, 2, out_buf, 2, BLOCO);
            ok &= bloco_valido(out_buf, BLOCO * 2, &pico);
        }
        printf("  %-22s pico %.2f %s\n", lista[p].nome, pico, ok ? "ok" : "PROBLEMA");
        CONFERE(ok, "preset %s gerou NaN/infinito/fora de [-1,1]", lista[p].nome);
        CONFERE(p == 6 || pico > 0.01f, "preset %s ficou mudo", lista[p].nome);
        motor_liberar(&m);
    }
}

/* ------------------------------------------------------------------ */
static void teste_metronomo(void)
{
    printf("Metrônomo: 120 BPM em 4, 10 s\n");
    static Motor m;
    motor_iniciar(&m);
    m.bpm = 120; m.compasso = 4; m.metro_vol = 1.0f;
    motor_metronomo(&m, 1);
    memset(in_buf, 0, sizeof in_buf);
    long inicio[64]; int qtd = 0, ultima = -99, primeiras_ok = 1;
    for (long n = 0; n < 10L * TAXA; n++) {
        motor_bloco(&m, in_buf, 1, out_buf, 1, 1);    /* uma amostra por vez: posição exata */
        if (m.metro_batida != ultima) {
            if (qtd < 64) inicio[qtd] = n;
            if (qtd < 8 && m.metro_batida != qtd % 4) primeiras_ok = 0;
            qtd++; ultima = m.metro_batida;
        }
    }
    int intervalo_ok = 1;
    for (int i = 1; i < qtd && i < 64; i++) if (inicio[i] - inicio[i - 1] != TAXA / 2) intervalo_ok = 0;
    printf("  %d batidas, primeira na amostra %ld, intervalo %ld amostras\n",
           qtd, qtd ? inicio[0] : -1, qtd > 1 ? inicio[1] - inicio[0] : -1);
    CONFERE(qtd == 20, "esperava 20 batidas em 10 s, contou %d", qtd);
    CONFERE(qtd > 0 && inicio[0] == 0, "a primeira batida devia sair na hora");
    CONFERE(intervalo_ok, "intervalo entre batidas diferente de 0,5 s");
    CONFERE(primeiras_ok, "contagem do compasso fora da ordem 0,1,2,3");
    motor_liberar(&m);
}

/* ------------------------------------------------------------------ */
static void teste_ir(void)
{
    printf("IR: troca segura e IR de impulso igual a sem caixa\n");
    static Motor a, b;
    motor_iniciar(&a); motor_iniciar(&b);
    a.p.caixa_on = 1; a.p.rev_on = 0;    /* A: caixa com IR de impulso */
    b.p.caixa_on = 0; b.p.rev_on = 0;    /* B: sem caixa */

    float impulso[128] = {1.0f};
    IR *ir1 = ir_criar(impulso, 128, "impulso");
    CONFERE(ir1 && ir1->n == 128, "ir_criar falhou");
    a.ir_novo = ir1;

    float dif = 0; long n = 0;
    for (int k = 0; k < 200; k++) {
        for (int i = 0; i < BLOCO; i++, n++) in_buf[i] = corda((double)n / TAXA, 196);
        static float oa[BLOCO], ob[BLOCO];
        motor_bloco(&a, in_buf, 1, oa, 1, BLOCO);
        motor_bloco(&b, in_buf, 1, ob, 1, BLOCO);
        for (int i = 0; i < BLOCO; i++) if (fabsf(oa[i] - ob[i]) > dif) dif = fabsf(oa[i] - ob[i]);
    }
    printf("  diferença máxima com IR de impulso: %.2e\n", dif);
    CONFERE(a.ir == ir1 && a.ir_novo == NULL, "o áudio não trocou para o IR novo");
    CONFERE(dif < 1e-4f, "IR de impulso devia deixar o som igual ao sem caixa (%.2e)", dif);

    /* segunda troca: o IR antigo (NULL) foi devolvido em ir_velho; a janela libera e pede outro */
    a.ir_velho = NULL;
    float longo[IR_MAX * 2];
    for (int i = 0; i < IR_MAX * 2; i++) longo[i] = ruido() * expf(-i / 300.0f);
    IR *ir2 = ir_criar(longo, IR_MAX * 2, "longo");
    CONFERE(ir2 && ir2->n == IR_MAX, "IR longo devia ser cortado em IR_MAX");
    a.ir_novo = ir2;
    float pico = 0; int ok = 1;
    for (int k = 0; k < 100; k++) {
        for (int i = 0; i < BLOCO; i++) in_buf[i] = ruido() * 0.5f;
        motor_bloco(&a, in_buf, 1, out_buf, 1, BLOCO);
        ok &= bloco_valido(out_buf, BLOCO, &pico);
    }
    CONFERE(a.ir == ir2 && a.ir_velho == ir1, "segunda troca: esperava ir=longo e ir_velho=impulso");
    CONFERE(ok && pico > 0.01f, "IR longo gerou saída inválida ou muda");

    /* com ir_velho ainda ocupado, o áudio não pode trocar de novo */
    IR *ir3 = ir_criar(impulso, 64, "terceiro");
    a.ir_novo = ir3;
    motor_bloco(&a, in_buf, 1, out_buf, 1, BLOCO);
    CONFERE(a.ir == ir2 && a.ir_novo == ir3, "trocou o IR sem a janela liberar o antigo");

    motor_liberar(&a); motor_liberar(&b);
}

/* ------------------------------------------------------------------ */
static void teste_desempenho(void)
{
    printf("Desempenho (tudo ligado + IR de %d amostras)\n", IR_MAX);
    static Motor m;
    motor_iniciar(&m);
    m.p = FABRICA[5];
    m.p.eco_on = 1; m.p.rev_on = 1; m.p.dist_on = 1; m.p.caixa_on = 1;
    float longo[IR_MAX];
    for (int i = 0; i < IR_MAX; i++) longo[i] = ruido() * expf(-i / 400.0f);
    m.ir_novo = ir_criar(longo, IR_MAX, "teste");
    m.metro_on = 1;

    const int segundos = 10;
    long n = 0;
    double t0 = agora();
    for (int b = 0; b < segundos * TAXA / BLOCO; b++) {
        for (int i = 0; i < BLOCO; i++, n++) in_buf[i] = n < TAXA ? corda((double)n / TAXA, 110) : 0.0f;
        motor_bloco(&m, in_buf, 1, out_buf, 2, BLOCO);
    }
    double t = agora() - t0;
    double fracao = t / segundos;
    printf("  %d s de áudio em %.3f s: %.1f%% do tempo real (%.0fx mais rápido)\n",
           segundos, t, 100 * fracao, 1 / fracao);
    CONFERE(fracao < 0.5, "processar 1 s levou %.2f s: perto demais do limite", fracao);

    /* rastro do reverb/eco em silêncio: sem flush-to-zero isso fica dezenas de vezes mais lento */
    m.p.eco_on = 0; m.p.rev_on = 0; m.p.caixa_on = 0;
    memset(in_buf, 0, sizeof in_buf);
    t0 = agora();
    for (int b = 0; b < segundos * TAXA / BLOCO; b++) motor_bloco(&m, in_buf, 1, out_buf, 2, BLOCO);
    double ts = agora() - t0;
    printf("  rastro em silêncio: %.1f%% do tempo real\n", 100 * ts / segundos);
    CONFERE(ts / segundos < 0.5, "rastro em silêncio lento demais (denormais?)");
    motor_liberar(&m);
}

int main(void)
{
    ligar_ftz();
    SEM_DENORMAIS();
    teste_afinador();
    teste_sem_nan();
    teste_metronomo();
    teste_ir();
    teste_desempenho();
    printf("\n%d verificações, %d falhas\n", testes, falhas);
    return falhas ? 1 : 0;
}
