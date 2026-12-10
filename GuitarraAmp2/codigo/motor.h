/*
 * motor.h - processamento de áudio do GuitarraAmp (só DSP, sem janela)
 *
 * Cadeia:  entrada -> tira DC -> ganho -> noise gate -> distorção
 *          -> equalizador (graves/médios/agudos) -> caixa (interna ou IR)
 *          -> eco -> reverb -> volume -> saída (+ metrônomo)
 */
#ifndef MOTOR_H
#define MOTOR_H

#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
  #include <xmmintrin.h>
  /* liga "flush-to-zero" e "denormals-are-zero": números minúsculos nos rastros
     do reverb/eco deixariam a CPU dezenas de vezes mais lenta */
  #define SEM_DENORMAIS() _mm_setcsr(_mm_getcsr() | 0x8040)
#else
  #define SEM_DENORMAIS() ((void)0)
#endif

#define TAXA          48000
#define ECO_MAX       (TAXA * 2)
#define AFINADOR_N    4096
#define AFINADOR_BUF  8192
#define IR_MAX        2048          /* ~43 ms de IR, suficiente para caixas */
#define GRAV_BUF      (TAXA * 4)    /* 4 s de folga para a gravação */
#define PI_F          3.14159265358979f

/* ------------------------------------------------------------------ */
/* Parâmetros de um preset                                             */
/* ------------------------------------------------------------------ */
typedef struct {
    char  nome[32];
    float ganho_db;          /* -12..36 dB */
    int   gate_on;
    float gate_db;           /* -80..-30 dB */
    int   dist_on;
    float dist;              /* 1..60 */
    float graves, medios, agudos;  /* -12..+12 dB */
    int   caixa_on;
    int   eco_on;
    float eco_ms;            /* 80..1000 */
    float eco_mix;           /* 0..0.8 */
    int   rev_on;
    float rev_tam;           /* 0..1 */
    float rev_mix;           /* 0..1 */
    float volume;            /* 0..1.5 */
} Preset;

/* ------------------------------------------------------------------ */
/* Biquad (fórmulas do "Audio EQ Cookbook", R. Bristow-Johnson)        */
/* ------------------------------------------------------------------ */
enum { BQ_PB, BQ_PA, BQ_PICO, BQ_GRAVE, BQ_AGUDO };
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Biquad;

static void bq_ajustar(Biquad *q, int tipo, float f, float Q, float gdb)
{
    float A = powf(10.0f, gdb / 40.0f);
    float w = 2.0f * PI_F * f / TAXA, cw = cosf(w), sw = sinf(w);
    float al = sw / (2.0f * Q);
    float sa = 2.0f * sqrtf(A) * (sw / 2.0f * sqrtf(2.0f));   /* prateleiras com S = 1 */
    float b0, b1, b2, a0, a1, a2;
    switch (tipo) {
    case BQ_PB:   b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    case BQ_PA:   b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    case BQ_PICO: b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break;
    case BQ_GRAVE:
        b0 = A * ((A + 1) - (A - 1) * cw + sa); b1 = 2 * A * ((A - 1) - (A + 1) * cw);
        b2 = A * ((A + 1) - (A - 1) * cw - sa); a0 = (A + 1) + (A - 1) * cw + sa;
        a1 = -2 * ((A - 1) + (A + 1) * cw);     a2 = (A + 1) + (A - 1) * cw - sa; break;
    default: /* BQ_AGUDO */
        b0 = A * ((A + 1) + (A - 1) * cw + sa); b1 = -2 * A * ((A - 1) + (A + 1) * cw);
        b2 = A * ((A + 1) + (A - 1) * cw - sa); a0 = (A + 1) - (A - 1) * cw + sa;
        a1 = 2 * ((A - 1) - (A + 1) * cw);      a2 = (A + 1) - (A - 1) * cw - sa; break;
    }
    q->b0 = b0 / a0; q->b1 = b1 / a0; q->b2 = b2 / a0; q->a1 = a1 / a0; q->a2 = a2 / a0;
}

static inline float bq(Biquad *q, float x)
{
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}

/* ------------------------------------------------------------------ */
/* Reverb (Freeverb mono simplificado)                                 */
/* ------------------------------------------------------------------ */
#define REV_COMBS 8
#define REV_APS   4
static const int rev_comb_tam[REV_COMBS] = {1215, 1293, 1390, 1476, 1548, 1623, 1695, 1760};
static const int rev_ap_tam[REV_APS]     = {605, 480, 371, 245};
typedef struct {
    float comb[REV_COMBS][1800]; int ci[REV_COMBS]; float filt[REV_COMBS];
    float ap[REV_APS][640];      int ai[REV_APS];
} Reverb;

static float reverb(Reverb *r, float x, float tam)
{
    float fb = 0.70f + 0.28f * tam, amort = 0.35f, saida = 0.0f;
    x *= 0.015f;
    for (int i = 0; i < REV_COMBS; i++) {
        float y = r->comb[i][r->ci[i]];
        r->filt[i] = y * (1 - amort) + r->filt[i] * amort;
        r->comb[i][r->ci[i]] = x + r->filt[i] * fb;
        if (++r->ci[i] >= rev_comb_tam[i]) r->ci[i] = 0;
        saida += y;
    }
    for (int i = 0; i < REV_APS; i++) {
        float b = r->ap[i][r->ai[i]];
        r->ap[i][r->ai[i]] = saida + b * 0.5f;
        saida = b - saida;
        if (++r->ai[i] >= rev_ap_tam[i]) r->ai[i] = 0;
    }
    return saida;
}

/* ------------------------------------------------------------------ */
/* IR (resposta de impulso de caixa)                                   */
/* ------------------------------------------------------------------ */
typedef struct {
    int    n;
    float  coef[IR_MAX];
    float  hist[2 * IR_MAX];
    int    pos;
    char   nome[128];
} IR;

/* Prepara um IR a partir de amostras mono a 48 kHz (corta em IR_MAX e normaliza). */
static IR *ir_criar(const float *amostras, int n, const char *nome)
{
    if (n <= 0) return NULL;
    IR *ir = (IR *)calloc(1, sizeof(IR));
    if (!ir) return NULL;
    if (n > IR_MAX) n = IR_MAX;
    double soma = 0.0;
    for (int i = 0; i < n; i++) soma += (double)amostras[i] * amostras[i];
    float esc = soma > 1e-12 ? (float)(0.5 / sqrt(soma)) : 1.0f;
    for (int i = 0; i < n; i++) {
        float janela = (i > n - 64) ? (float)(n - i) / 64.0f : 1.0f;   /* fim suave */
        ir->coef[i] = amostras[i] * esc * janela;
    }
    ir->n = n;
    strncpy(ir->nome, nome ? nome : "IR", sizeof ir->nome - 1);
    return ir;
}

static inline float ir_processar(IR *ir, float x)
{
    int n = ir->n;
    ir->pos = (ir->pos - 1 + n) % n;
    ir->hist[ir->pos] = ir->hist[ir->pos + n] = x;
    const float *h = ir->hist + ir->pos, *c = ir->coef;
    float s = 0.0f;
    for (int k = 0; k < n; k++) s += c[k] * h[k];
    return s;
}

/* ------------------------------------------------------------------ */
/* Motor                                                               */
/* ------------------------------------------------------------------ */
typedef struct {
    /* controles (escritos pela janela, lidos pelo áudio) */
    Preset p;
    volatile int   mudo;
    volatile int   metro_on;
    volatile float bpm;
    volatile int   compasso;
    volatile float metro_vol;
    volatile int   gravando;

    /* IR: a janela coloca em ir_novo, o áudio troca e devolve o antigo em ir_velho */
    IR *volatile ir_novo;
    IR *volatile ir_velho;
    IR *ir;

    /* estados internos */
    float dc_x1, dc_y1, hp_x1, hp_y1;
    float env, gate_g, vol;
    float energia_canal[8];
    Biquad eq[3];   float eq_cache[3];
    Biquad cab[5];
    float *eco; int eco_pos;
    Reverb *rev;
    /* metrônomo */
    double metro_cont; volatile int metro_batida; float clique_env, clique_fase, clique_freq;
    /* medidores */
    volatile float pico_in, pico_out;
    volatile int   clip;
    /* afinador */
    float afin[AFINADOR_BUF];
    volatile unsigned afin_pos;
    /* gravação (fila de uma escrita / uma leitura) */
    float *grav; volatile unsigned grav_esc, grav_lei;
    volatile unsigned grav_perdidas;   /* amostras jogadas fora com a fila cheia */
} Motor;

static const Preset PRESET_PADRAO = {
    "Limpo", 4.0f, 1, -60.0f, 0, 8.0f, 0, 0, 1.5f, 1, 0, 350.0f, 0.3f, 1, 0.45f, 0.18f, 0.7f
};

static int motor_iniciar(Motor *m)
{
    memset(m, 0, sizeof *m);
    m->p = PRESET_PADRAO;
    m->bpm = 90.0f; m->compasso = 4; m->metro_vol = 0.5f;
    m->gate_g = 1.0f;
    m->eco  = (float *)calloc(ECO_MAX, sizeof(float));
    m->rev  = (Reverb *)calloc(1, sizeof(Reverb));
    m->grav = (float *)calloc(GRAV_BUF, sizeof(float));
    for (int i = 0; i < 3; i++) m->eq_cache[i] = 999.0f;
    /* caixa interna: parecida com uma caixa 1x12 / 4x12 microfonada */
    bq_ajustar(&m->cab[0], BQ_PA,   85.0f, 0.71f, 0.0f);
    bq_ajustar(&m->cab[1], BQ_PICO, 120.0f, 1.0f, 3.0f);
    bq_ajustar(&m->cab[2], BQ_PICO, 2600.0f, 1.3f, 4.0f);
    bq_ajustar(&m->cab[3], BQ_PB,   5200.0f, 0.71f, 0.0f);
    bq_ajustar(&m->cab[4], BQ_PB,   5200.0f, 0.71f, 0.0f);
    return m->eco && m->rev && m->grav;
}

static void motor_liberar(Motor *m)
{
    free(m->eco); free(m->rev); free(m->grav);
    free(m->ir); free(m->ir_novo); free(m->ir_velho);
    m->eco = NULL; m->rev = NULL; m->grav = NULL; m->ir = m->ir_novo = m->ir_velho = NULL;
}

static float db_lin(float db) { return powf(10.0f, db / 20.0f); }

/* Processa um bloco. in: intercalado com canais_in; out: intercalado com canais_out. */
static void motor_bloco(Motor *m, const float *in, int canais_in, float *out, int canais_out, int frames)
{
    SEM_DENORMAIS();
    Preset p = m->p;   /* cópia: parâmetros fixos durante o bloco */

    /* troca de IR pedida pela janela */
    if (m->ir_novo && !m->ir_velho) { m->ir_velho = m->ir; m->ir = m->ir_novo; m->ir_novo = NULL; }

    /* equalizador: recalcula só quando mudar */
    float eqv[3] = {p.graves, p.medios, p.agudos};
    for (int i = 0; i < 3; i++) if (eqv[i] != m->eq_cache[i]) {
        m->eq_cache[i] = eqv[i];
        if (i == 0) bq_ajustar(&m->eq[0], BQ_GRAVE, 120.0f, 0.71f, eqv[0]);
        if (i == 1) bq_ajustar(&m->eq[1], BQ_PICO, 750.0f, 0.8f, eqv[1]);
        if (i == 2) bq_ajustar(&m->eq[2], BQ_AGUDO, 3200.0f, 0.71f, eqv[2]);
    }

    float k_ganho = db_lin(p.ganho_db);
    float k_gate  = db_lin(p.gate_db + p.ganho_db);
    float vol_alvo = m->mudo ? 0.0f : p.volume;
    int atraso = (int)(p.eco_ms * TAXA / 1000.0f);
    if (atraso < 1) atraso = 1;
    if (atraso >= ECO_MAX) atraso = ECO_MAX - 1;
    float dist_norm = tanhf(p.dist > 1.0f ? p.dist * 0.5f : 1.0f);
    double metro_int = 60.0 * TAXA / (m->bpm < 20 ? 20 : m->bpm);
    int gravando = m->gravando;

    /* escolhe o canal de entrada com mais sinal (ignora o DC) */
    int nc = canais_in > 8 ? 8 : canais_in, canal = 0;
    if (in && nc > 1) {
        for (int c = 0; c < nc; c++) {
            float media = 0.0f, en = 0.0f;
            for (int i = 0; i < frames; i++) media += in[i * canais_in + c];
            media /= (float)(frames ? frames : 1);
            for (int i = 0; i < frames; i++) { float v = in[i * canais_in + c] - media; en += v * v; }
            m->energia_canal[c] = 0.9f * m->energia_canal[c] + 0.1f * en;
            if (m->energia_canal[c] > m->energia_canal[canal]) canal = c;
        }
    }

    for (int i = 0; i < frames; i++) {
        float x = in ? in[i * canais_in + canal] : 0.0f;

        /* tira DC (polarização do microfone) */
        float y = x - m->dc_x1 + 0.995f * m->dc_y1;
        m->dc_x1 = x; m->dc_y1 = y; x = y;

        float a = fabsf(x);
        if (a > m->pico_in) m->pico_in = a;
        if (a > 0.98f) m->clip = 1;
        unsigned ap = m->afin_pos;
        m->afin[ap % AFINADOR_BUF] = x;
        m->afin_pos = ap + 1;

        x *= k_ganho;

        /* noise gate */
        float ax = fabsf(x);
        m->env += (ax > m->env ? 0.01f : 0.0005f) * (ax - m->env);
        float alvo = (p.gate_on && m->env < k_gate) ? 0.0f : 1.0f;
        m->gate_g += (alvo > m->gate_g ? 0.02f : 0.0008f) * (alvo - m->gate_g);
        x *= m->gate_g;

        /* distorção */
        if (p.dist_on) {
            float h = 0.9844f * (m->hp_y1 + x - m->hp_x1);   /* corta abaixo de ~120 Hz */
            m->hp_x1 = x; m->hp_y1 = h;
            x = 0.6f * tanhf(h * p.dist) / dist_norm;
        }

        /* equalizador */
        x = bq(&m->eq[0], x);
        x = bq(&m->eq[1], x);
        x = bq(&m->eq[2], x);

        /* caixa */
        if (p.caixa_on) {
            if (m->ir) x = ir_processar(m->ir, x) * 2.0f;
            else for (int k = 0; k < 5; k++) x = bq(&m->cab[k], x);
        }

        /* eco (o rastro continua soando depois de desligar) */
        {
            int lido = m->eco_pos - atraso; if (lido < 0) lido += ECO_MAX;
            float atrasado = m->eco[lido];
            m->eco[m->eco_pos] = (p.eco_on ? x : 0.0f) + atrasado * 0.38f;
            if (++m->eco_pos >= ECO_MAX) m->eco_pos = 0;
            x += atrasado * p.eco_mix;
        }

        /* reverb */
        {
            float r = reverb(m->rev, p.rev_on ? x : 0.0f, p.rev_tam);
            x = x * (1.0f - 0.25f * (p.rev_on ? p.rev_mix : 0.0f)) + r * p.rev_mix * 2.5f;
        }

        /* volume suave */
        m->vol += 0.002f * (vol_alvo - m->vol);
        x *= m->vol;
        if (x > 1.0f) x = 1.0f; else if (x < -1.0f) x = -1.0f;
        float s = fabsf(x);
        if (s > m->pico_out) m->pico_out = s;

        /* gravação: guitarra processada, sem o metrônomo */
        if (gravando) {
            unsigned e = m->grav_esc;
            if (e - m->grav_lei < GRAV_BUF) { m->grav[e % GRAV_BUF] = x; m->grav_esc = e + 1; }
            else m->grav_perdidas++;
        }

        /* metrônomo */
        float clique = 0.0f;
        if (m->metro_on) {
            m->metro_cont += 1.0;
            if (m->metro_cont >= metro_int) {
                m->metro_cont = (m->metro_cont > 2.0 * metro_int) ? 0.0 : m->metro_cont - metro_int;
                int comp = m->compasso < 1 ? 4 : m->compasso;
                m->metro_batida = (m->metro_batida + 1) % comp;
                m->clique_env = 1.0f;
                m->clique_freq = m->metro_batida == 0 ? 1760.0f : 1100.0f;
                m->clique_fase = 0.0f;
            }
        }
        if (m->clique_env > 0.001f) {
            m->clique_fase += 2.0f * PI_F * m->clique_freq / TAXA;
            if (m->clique_fase > 2.0f * PI_F) m->clique_fase -= 2.0f * PI_F;
            clique = sinf(m->clique_fase) * m->clique_env * m->metro_vol * 0.6f;
            m->clique_env *= 0.9982f;   /* ~12 ms */
        }
        float o = x + clique;
        if (o > 1.0f) o = 1.0f; else if (o < -1.0f) o = -1.0f;
        for (int c = 0; c < canais_out; c++) out[i * canais_out + c] = o;
    }
}

/* Liga o metrônomo já batendo o primeiro tempo. */
static void motor_metronomo(Motor *m, int ligar)
{
    if (ligar) { m->metro_batida = -1; m->metro_cont = 1e12; }
    m->metro_on = ligar;
}

/* ------------------------------------------------------------------ */
/* Afinador (YIN simplificado). Chamar da janela, não do áudio.        */
/* ------------------------------------------------------------------ */
static float motor_frequencia(Motor *m)
{
    static float buf[AFINADOR_N], d[AFINADOR_N / 2];
    unsigned fim = m->afin_pos;
    float energia = 0.0f;
    for (int i = 0; i < AFINADOR_N; i++) {
        buf[i] = m->afin[(fim - AFINADOR_N + i) % AFINADOR_BUF];
        energia += buf[i] * buf[i];
    }
    if (energia / AFINADOR_N < 1e-7f) return 0.0f;
    int tau_min = TAXA / 1100, tau_max = TAXA / 60, W = AFINADOR_N - tau_max;
    float soma = 0.0f;
    d[0] = 1.0f;
    for (int tau = 1; tau <= tau_max; tau++) {
        float s = 0.0f;
        for (int j = 0; j < W; j++) { float df = buf[j] - buf[j + tau]; s += df * df; }
        soma += s;
        d[tau] = soma > 0.0f ? s * tau / soma : 1.0f;
    }
    int melhor = -1;
    for (int tau = tau_min; tau < tau_max; tau++)
        if (d[tau] < 0.15f) {
            while (tau + 1 < tau_max && d[tau + 1] < d[tau]) tau++;
            melhor = tau; break;
        }
    if (melhor < 0) return 0.0f;
    float t = (float)melhor;
    if (melhor > 1 && melhor < tau_max) {
        float a = d[melhor - 1], b = d[melhor], c = d[melhor + 1], den = a - 2 * b + c;
        if (fabsf(den) > 1e-9f) t += 0.5f * (a - c) / den;
    }
    return TAXA / t;
}

#endif
