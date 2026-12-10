/*
 * GuitarraAmp 2 - janela (raylib + raygui)
 *
 * Amplificador de guitarra para o computador: entrada de microfone -> efeitos -> saída.
 */
#include "raylib.h"
#define RAYGUI_IMPLEMENTATION
#include "raygui.h"
#include "style_dark.h"
#include "fontes.h"
#include "motor.h"
#include "plataforma.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef _WIN32
  #define SEP "\\"
#else
  #define SEP "/"
#endif

#define LARG 1120
#define ALT  700
#define NPRESETS 6

static Motor g_m;
static Preset g_presets[NPRESETS];
static int    g_preset_sel = 0;
static ListaDispositivos g_disp;
static int    g_sel_in = -1, g_sel_out = -1;      /* -1 = padrão */
static int    g_exclusivo = 0;                    /* WASAPI em modo exclusivo */
static int    g_bloco = 128;                      /* período pedido ao Windows, em quadros (ini: bloco) */
static char   g_pasta[1024], g_ini[1100], g_ir_caminho[1024];
static char   g_status[600] = "";
static int    g_status_erro = 0;
static Font   g_fonte, g_fonte_neg, g_fonte_grande;

/* ------------------------------------------------------------------ */
/* Presets de fábrica                                                  */
/* ------------------------------------------------------------------ */
static void presets_fabrica(void)
{
    /*            nome            ganho gate  limiar dist qtd  grav med  agu  caixa eco ms    mix  rev tam   mix   vol */
    Preset p[NPRESETS] = {
        {"Limpo",                 4,   1,   -60,   0,   8,   0,   0,   1.5f, 1,  0,  350,  0.30f, 1, 0.45f, 0.18f, 0.70f},
        {"Limpo Strato (pos. 4)", 4,   1,   -60,   0,   8,  -2,   0,   4,    1,  0,  350,  0.30f, 1, 0.55f, 0.25f, 0.70f},
        {"Crunch",                8,   1,   -58,   1,   4,   1,   2,   1,    1,  0,  350,  0.30f, 1, 0.40f, 0.12f, 0.65f},
        {"Rock",                  10,  1,   -55,   1,   12,  2,   1,   2,    1,  0,  350,  0.30f, 1, 0.40f, 0.10f, 0.60f},
        {"Metal",                 12,  1,   -50,   1,   35,  4,  -4,   3,    1,  0,  350,  0.30f, 1, 0.30f, 0.05f, 0.55f},
        {"Solo",                  10,  1,   -55,   1,   18,  0,   4,   2,    1,  1,  380,  0.25f, 1, 0.60f, 0.20f, 0.60f},
    };
    memcpy(g_presets, p, sizeof p);
}

/* ------------------------------------------------------------------ */
/* Configuração (.ini ao lado do programa)                             */
/* ------------------------------------------------------------------ */
static void salvar_config(void)
{
    FILE *f = abrir_arquivo(g_ini, "w");
    if (!f) return;
    fprintf(f, "[config]\n");
    fprintf(f, "entrada=%s\n", g_sel_in >= 0 ? g_disp.in[g_sel_in] : "");
    fprintf(f, "saida=%s\n", g_sel_out >= 0 ? g_disp.out[g_sel_out] : "");
    fprintf(f, "exclusivo=%d\n", g_exclusivo);
    fprintf(f, "preset=%d\n", g_preset_sel);
    fprintf(f, "ir=%s\n", g_ir_caminho);
    fprintf(f, "bpm=%.0f\ncompasso=%d\nmetronomo_volume=%.2f\n", g_m.bpm, g_m.compasso, g_m.metro_vol);
    for (int i = 0; i < NPRESETS; i++) {
        Preset *p = &g_presets[i];
        fprintf(f, "\n[preset%d]\nnome=%s\nganho=%.2f\ngate=%d\nlimiar=%.2f\ndistorcao=%d\nquantidade=%.2f\n"
                   "graves=%.2f\nmedios=%.2f\nagudos=%.2f\ncaixa=%d\neco=%d\neco_ms=%.0f\neco_mix=%.2f\n"
                   "reverb=%d\nreverb_tamanho=%.2f\nreverb_mix=%.2f\nvolume=%.2f\n",
                i + 1, p->nome, p->ganho_db, p->gate_on, p->gate_db, p->dist_on, p->dist,
                p->graves, p->medios, p->agudos, p->caixa_on, p->eco_on, p->eco_ms, p->eco_mix,
                p->rev_on, p->rev_tam, p->rev_mix, p->volume);
    }
    fclose(f);
}

static void carregar_config(char *entrada, char *saida)
{
    entrada[0] = saida[0] = 0;
    FILE *f = abrir_arquivo(g_ini, "r");
    if (!f) return;
    char linha[600];
    int sec = -1;   /* -1 config, 0..5 presets */
    while (fgets(linha, sizeof linha, f)) {
        linha[strcspn(linha, "\r\n")] = 0;
        if (linha[0] == '[') {
            int n;
            if (sscanf(linha, "[preset%d]", &n) == 1 && n >= 1 && n <= NPRESETS) sec = n - 1; else sec = -1;
            continue;
        }
        char *ig = strchr(linha, '=');
        if (!ig) continue;
        *ig = 0;
        const char *k = linha, *v = ig + 1;
        float fv = (float)atof(v); int iv = atoi(v);
        if (sec < 0) {
            if (!strcmp(k, "entrada")) snprintf(entrada, NOME_DISP, "%s", v);
            else if (!strcmp(k, "saida")) snprintf(saida, NOME_DISP, "%s", v);
            else if (!strcmp(k, "exclusivo")) g_exclusivo = iv != 0;
            else if (!strcmp(k, "bloco")) g_bloco = iv < 32 ? 32 : (iv > 2048 ? 2048 : iv);
            else if (!strcmp(k, "preset") && iv >= 0 && iv < NPRESETS) g_preset_sel = iv;
            else if (!strcmp(k, "ir")) snprintf(g_ir_caminho, sizeof g_ir_caminho, "%s", v);
            else if (!strcmp(k, "bpm")) g_m.bpm = fv < 30 ? 90 : (fv > 240 ? 240 : fv);
            else if (!strcmp(k, "compasso")) g_m.compasso = iv >= 2 && iv <= 6 ? iv : 4;
            else if (!strcmp(k, "metronomo_volume")) g_m.metro_vol = fv;
        } else {
            Preset *p = &g_presets[sec];
            if (!strcmp(k, "nome")) snprintf(p->nome, sizeof p->nome, "%s", v);
            else if (!strcmp(k, "ganho")) p->ganho_db = fv;
            else if (!strcmp(k, "gate")) p->gate_on = iv;
            else if (!strcmp(k, "limiar")) p->gate_db = fv;
            else if (!strcmp(k, "distorcao")) p->dist_on = iv;
            else if (!strcmp(k, "quantidade")) p->dist = fv;
            else if (!strcmp(k, "graves")) p->graves = fv;
            else if (!strcmp(k, "medios")) p->medios = fv;
            else if (!strcmp(k, "agudos")) p->agudos = fv;
            else if (!strcmp(k, "caixa")) p->caixa_on = iv;
            else if (!strcmp(k, "eco")) p->eco_on = iv;
            else if (!strcmp(k, "eco_ms")) p->eco_ms = fv;
            else if (!strcmp(k, "eco_mix")) p->eco_mix = fv;
            else if (!strcmp(k, "reverb")) p->rev_on = iv;
            else if (!strcmp(k, "reverb_tamanho")) p->rev_tam = fv;
            else if (!strcmp(k, "reverb_mix")) p->rev_mix = fv;
            else if (!strcmp(k, "volume")) p->volume = fv;
        }
    }
    fclose(f);
}

static int achar_disp(char lista[][NOME_DISP], int qtd, const char *nome)
{
    if (!nome[0]) return -1;
    for (int i = 0; i < qtd; i++) if (!strcmp(lista[i], nome)) return i;
    return -1;
}

static void status(int erro, const char *msg)
{
    snprintf(g_status, sizeof g_status, "%s", msg);
    g_status_erro = erro;
}

static const char MSG_AUDIO_CAIU[] =
    "O áudio parou: a entrada ou a saída foi desconectada? Religue o cabo "
    "ou escolha outro dispositivo e clique em Aplicar.";
static int g_audio_caiu = 0;   /* já avisou que o dispositivo parou */

static void status_audio_ok(void)
{
    /* modo do WASAPI: com período abaixo de 10 ms no compartilhado, o Windows aceitou a baixa latência */
    const char *modo = "";
    if (!strcmp(audio_backend(), "WASAPI"))
        modo = audio_exclusivo() ? "exclusivo  |  "
             : audio_periodo_ms() < 9.5f ? "compartilhado, baixa latência  |  " : "compartilhado  |  ";
    char msg[320];
    snprintf(msg, sizeof msg, "%.30s → %.30s  |  latência ~%.0f ms (blocos de %.1f ms)  |  %s%s %.1f kHz",
             audio_nome_entrada(), audio_nome_saida(), audio_latencia_ms(), audio_periodo_ms(),
             modo, audio_backend(), audio_taxa_dispositivo() / 1000.0f);
    status(0, msg);
}

static void abrir_audio(void)
{
    char msg[256];
    g_audio_caiu = 0;
    if (audio_abrir(&g_m, g_sel_in, g_sel_out, g_exclusivo, g_bloco, msg, sizeof msg)) {
        if (g_exclusivo && !audio_exclusivo()) status(1, msg);   /* pediu exclusivo e não conseguiu */
        else status_audio_ok();
    } else status(1, msg);
}

/* Troca o IR em uso (NULL = caixa interna).
   Com o áudio rodando, o callback adota o novo IR (ir_novo) e devolve o antigo (ir_velho).
   Se o áudio estiver parado (dispositivo desconectado) o callback não roda e esperar por
   ele travaria a janela: nesse caso fecha o áudio, troca direto e tenta reabrir. */
static void trocar_ir(IR *ir)
{
    if (g_m.ir_velho) { free(g_m.ir_velho); g_m.ir_velho = NULL; }
    double limite = GetTime() + 0.5;
    while (g_m.ir_novo && audio_tocando() && GetTime() < limite) WaitTime(0.005);   /* troca anterior */

    if (ir && !g_m.ir_novo && audio_tocando()) { g_m.ir_novo = ir; return; }

    int reabrir = audio_aberto();
    audio_fechar();                                 /* daqui em diante o callback não roda */
    free(g_m.ir_novo);  g_m.ir_novo = NULL;
    free(g_m.ir_velho); g_m.ir_velho = NULL;
    IR *velho = g_m.ir; g_m.ir = ir; free(velho);
    if (reabrir) abrir_audio();
}

static void carregar_ir(const char *caminho)
{
    float *a = NULL; int n = 0; char erro[200];
    if (!arquivo_ler_audio(caminho, &a, &n, IR_MAX, erro, sizeof erro)) { status(1, erro); return; }
    IR *ir = ir_criar(a, n, GetFileName(caminho));
    free(a);
    if (!ir) { status(1, "Sem memória para o IR."); return; }
    char msg[300]; snprintf(msg, sizeof msg, "IR carregado: %s (%.0f ms)", ir->nome, 1000.0f * ir->n / TAXA);
    int ligado = audio_aberto();
    trocar_ir(ir);
    snprintf(g_ir_caminho, sizeof g_ir_caminho, "%s", caminho);
    g_m.p.caixa_on = 1;
    if (ligado && !audio_tocando()) {
        char m2[600]; snprintf(m2, sizeof m2, "%s. Mas: %s", msg, MSG_AUDIO_CAIU);
        status(1, m2); g_audio_caiu = 1;
    } else status(0, msg);
}

static void usar_caixa_interna(void)
{
    trocar_ir(NULL);
    g_ir_caminho[0] = 0;
}

/* ------------------------------------------------------------------ */
/* Gravação: a fila é enchida pelo áudio e esvaziada aqui (na janela)  */
/* ------------------------------------------------------------------ */
static unsigned long g_amostras_gravadas = 0;

static void descarregar_gravacao(void)
{
    static float tmp[8192];
    unsigned esc = g_m.grav_esc;
    while (g_m.grav_lei != esc) {
        int n = 0;
        while (g_m.grav_lei != esc && n < 8192) { tmp[n++] = g_m.grav[g_m.grav_lei % GRAV_BUF]; g_m.grav_lei++; }
        gravador_escrever(tmp, n);
        g_amostras_gravadas += (unsigned long)n;
    }
}

/* ------------------------------------------------------------------ */
/* Desenho                                                             */
/* ------------------------------------------------------------------ */
static Color COR_FUNDO, COR_TEXTO, COR_FRACO, COR_LINHA;
static const Color COR_VERDE = {80, 200, 120, 255}, COR_AMARELO = {240, 190, 60, 255},
                   COR_VERMELHO = {230, 70, 60, 255}, COR_LARANJA = {245, 140, 40, 255};

static void texto(Font f, const char *t, float x, float y, float tam, Color c)
{
    DrawTextEx(f, t, (Vector2){x, y}, tam, 0, c);
}

static void texto_centro(Font f, const char *t, float cx, float y, float tam, Color c)
{
    Vector2 m = MeasureTextEx(f, t, tam, 0);
    DrawTextEx(f, t, (Vector2){cx - m.x / 2, y}, tam, 0, c);
}

static void nome_nota(float freq, char *nome, char *cientifico, float *cents)
{
    static const char *pt[12] = {"Dó", "Dó#", "Ré", "Ré#", "Mi", "Fá", "Fá#", "Sol", "Sol#", "Lá", "Lá#", "Si"};
    static const char *en[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    float midi = 69.0f + 12.0f * log2f(freq / 440.0f);
    int m = (int)lroundf(midi);
    *cents = (midi - m) * 100.0f;
    int i = ((m % 12) + 12) % 12;
    sprintf(nome, "%s", pt[i]);
    sprintf(cientifico, "%s%d", en[i], m / 12 - 1);
}

static void desenhar_afinador(Rectangle r, float freq, float cents_mostrado, int ligado)
{
    Vector2 c = {r.x + r.width / 2, r.y + 152};
    float raio = 112;
    DrawRing(c, raio - 10, raio, -150, -30, 60, COR_LINHA);
    DrawRing(c, raio - 10, raio, -90 - 24, -90 + 24, 30, Fade(COR_AMARELO, 0.55f));
    DrawRing(c, raio - 10, raio, -90 - 6, -90 + 6, 10, COR_VERDE);
    for (int k = -50; k <= 50; k += 10) {
        float a = (-90 + k * 1.2f) * DEG2RAD;
        float r1 = (k % 50 == 0) ? raio - 26 : raio - 18;
        DrawLineEx((Vector2){c.x + cosf(a) * r1, c.y + sinf(a) * r1},
                   (Vector2){c.x + cosf(a) * (raio + 2), c.y + sinf(a) * (raio + 2)}, 2, COR_FRACO);
    }
    texto_centro(g_fonte, "-50", c.x - raio * 0.87f - 16, c.y - raio * 0.5f - 4, 15, COR_FRACO);
    texto_centro(g_fonte, "+50", c.x + raio * 0.87f + 16, c.y - raio * 0.5f - 4, 15, COR_FRACO);
    texto_centro(g_fonte, "0", c.x, c.y - raio - 22, 15, COR_FRACO);

    if (!ligado) {
        DrawCircleV(c, 6, COR_LINHA);
        texto_centro(g_fonte, "Afinador desligado", c.x, c.y + 26, 20, COR_FRACO);
        texto_centro(g_fonte, "(marque a caixa abaixo ou aperte T)", c.x, c.y + 54, 15, COR_FRACO);
        return;
    }
    if (freq <= 0) {
        DrawLineEx(c, (Vector2){c.x, c.y - raio + 14}, 3, COR_LINHA);
        DrawCircleV(c, 6, COR_LINHA);
        texto_centro(g_fonte_grande, "--", c.x, c.y + 10, 52, COR_FRACO);
        texto_centro(g_fonte, "toque uma corda solta", c.x, c.y + 72, 17, COR_FRACO);
        return;
    }
    char nome[16], cient[16]; float cents;
    nome_nota(freq, nome, cient, &cents);
    float ac = fabsf(cents_mostrado);
    Color cor = ac < 5 ? COR_VERDE : (ac < 20 ? COR_AMARELO : COR_VERMELHO);
    float lim = cents_mostrado < -50 ? -50 : (cents_mostrado > 50 ? 50 : cents_mostrado);
    float a = (-90 + lim * 1.2f) * DEG2RAD;
    DrawLineEx(c, (Vector2){c.x + cosf(a) * (raio - 14), c.y + sinf(a) * (raio - 14)}, 4, cor);
    DrawCircleV(c, 7, cor);

    texto_centro(g_fonte_grande, nome, c.x, c.y + 8, 52, cor);
    char linha[96];
    snprintf(linha, sizeof linha, "%s   %+.0f cents   %.1f Hz", cient, cents, freq);
    texto_centro(g_fonte, linha, c.x, c.y + 64, 16, COR_TEXTO);
    const char *dica = fabsf(cents) < 5 ? "afinado!" : (cents < 0 ? "suba (aperte a tarraxa)" : "desça (afrouxe a tarraxa)");
    texto_centro(g_fonte, dica, c.x, c.y + 86, 17, cor);
}

static void desenhar_medidor(float x, float y, float w, const char *rot, float db, float pico_db, int clip)
{
    texto(g_fonte, rot, x, y + 2, 17, COR_TEXTO);
    float bx = x + 72, bw = w - 72 - 70, bh = 18;
    DrawRectangle((int)bx, (int)y + 2, (int)bw, (int)bh, COR_LINHA);
    float frac = (db + 60) / 60; if (frac < 0) frac = 0; if (frac > 1) frac = 1;
    float verde = bw * (48.0f / 60.0f), amarelo = bw * (54.0f / 60.0f);
    float cheio = bw * frac;
    DrawRectangle((int)bx, (int)y + 2, (int)fminf(cheio, verde), (int)bh, COR_VERDE);
    if (cheio > verde) DrawRectangle((int)(bx + verde), (int)y + 2, (int)(fminf(cheio, amarelo) - verde), (int)bh, COR_AMARELO);
    if (cheio > amarelo) DrawRectangle((int)(bx + amarelo), (int)y + 2, (int)(cheio - amarelo), (int)bh, COR_VERMELHO);
    float pf = (pico_db + 60) / 60; if (pf > 0 && pf <= 1) DrawRectangle((int)(bx + bw * pf) - 1, (int)y + 2, 2, (int)bh, RAYWHITE);
    char v[32];
    if (clip) snprintf(v, sizeof v, "CLIP!"); else if (db < -59) snprintf(v, sizeof v, "-∞ dB"); else snprintf(v, sizeof v, "%.0f dB", db);
    texto(g_fonte, v, bx + bw + 8, y + 2, 17, clip ? COR_VERMELHO : COR_TEXTO);
}

/* slider com rótulo à esquerda e valor à direita */
static void slider(float x, float y, float w, const char *rot, float *v, float mn, float mx, const char *fmt)
{
    char val[32]; snprintf(val, sizeof val, fmt, *v);
    GuiSliderBar((Rectangle){x + 92, y, w - 92 - 62, 22}, rot, val, v, mn, mx);
}

static bool caixa(float x, float y, const char *rot, int *v)
{
    bool b = *v != 0;
    GuiCheckBox((Rectangle){x, y + 2, 18, 18}, rot, &b);
    *v = b;
    return b;
}

/* ------------------------------------------------------------------ */
int main(void)
{
    motor_iniciar(&g_m);
    presets_fabrica();
    pasta_programa(g_pasta, sizeof g_pasta);
    snprintf(g_ini, sizeof g_ini, "%sguitarraamp.ini", g_pasta);

    char nome_in[NOME_DISP], nome_out[NOME_DISP];
    carregar_config(nome_in, nome_out);
    g_m.p = g_presets[g_preset_sel];

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(LARG, ALT, "GuitarraAmp");
    SetWindowMinSize(LARG / 2, ALT / 2);
    {   /* telas pequenas (ex.: 1366x768 com zoom do Windows): começa menor */
        int mon = GetCurrentMonitor();
        int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon) - 90;
        if (mw > 0 && mh > 0 && (mw < LARG + 20 || mh < ALT)) {
            float e = fminf((float)(mw - 20) / LARG, (float)mh / ALT);
            SetWindowSize((int)(LARG * e), (int)(ALT * e));
            SetWindowPosition((mw - (int)(LARG * e)) / 2, 30);
        }
    }
    RenderTexture2D tela = LoadRenderTexture(LARG, ALT);
    SetTextureFilter(tela.texture, TEXTURE_FILTER_BILINEAR);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    /* fontes com acentos */
    static int cps[260]; int ncp = 0;
    for (int i = 32; i < 256; i++) cps[ncp++] = i;
    cps[ncp++] = 0x2192; cps[ncp++] = 0x2022; cps[ncp++] = 0x2013; cps[ncp++] = 0x221E; cps[ncp++] = 0x25CF; cps[ncp++] = 0x25A0;
    g_fonte       = LoadFontFromMemory(".ttf", fonte_normal, (int)fonte_normal_tam, 34, cps, ncp);
    g_fonte_neg   = LoadFontFromMemory(".ttf", fonte_negrito, (int)fonte_negrito_tam, 34, cps, ncp);
    g_fonte_grande = LoadFontFromMemory(".ttf", fonte_negrito, (int)fonte_negrito_tam, 64, cps, ncp);
    SetTextureFilter(g_fonte.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(g_fonte_neg.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(g_fonte_grande.texture, TEXTURE_FILTER_BILINEAR);

    GuiLoadStyleDark();
    GuiSetFont(g_fonte);
    GuiSetStyle(DEFAULT, TEXT_SIZE, 17);
    GuiSetStyle(DEFAULT, TEXT_SPACING, 0);
    GuiSetStyle(DROPDOWNBOX, DROPDOWN_ITEMS_SPACING, 0);
    COR_FUNDO = GetColor((unsigned)GuiGetStyle(DEFAULT, BACKGROUND_COLOR));
    COR_TEXTO = GetColor((unsigned)GuiGetStyle(LABEL, TEXT_COLOR_NORMAL));
    COR_LINHA = GetColor((unsigned)GuiGetStyle(DEFAULT, LINE_COLOR));
    COR_FRACO = Fade(COR_TEXTO, 0.55f);

    /* áudio */
    if (!audio_iniciar()) status(1, "Não consegui iniciar o sistema de áudio do computador.");
    else {
        audio_listar(&g_disp);
        g_sel_in = achar_disp(g_disp.in, g_disp.qtd_in, nome_in);
        g_sel_out = achar_disp(g_disp.out, g_disp.qtd_out, nome_out);
        if (g_ir_caminho[0]) { char c[1024]; snprintf(c, sizeof c, "%s", g_ir_caminho); carregar_ir(c); }
        abrir_audio();
    }

    /* textos das listas de dispositivos */
    static char lista_in[MAX_DISP * NOME_DISP + 64], lista_out[MAX_DISP * NOME_DISP + 64];
    int dd_in = 0, dd_out = 0; bool edit_in = false, edit_out = false;
    #define MONTAR_LISTAS() do { \
        strcpy(lista_in, "Padrão do sistema"); strcpy(lista_out, "Padrão do sistema"); \
        for (int i = 0; i < g_disp.qtd_in; i++) { strcat(lista_in, ";"); strncat(lista_in, g_disp.in[i], 60); } \
        for (int i = 0; i < g_disp.qtd_out; i++) { strcat(lista_out, ";"); strncat(lista_out, g_disp.out[i], 60); } \
        dd_in = g_sel_in + 1; dd_out = g_sel_out + 1; } while (0)
    MONTAR_LISTAS();

    char nome_preset[32]; snprintf(nome_preset, sizeof nome_preset, "%s", g_presets[g_preset_sel].nome);
    bool edit_nome = false;
    int afinador = 0, quadro = 0;
    float freq = 0, cents_ponteiro = 0, db_in = -90, db_out = -90, pico_in_db = -90, pico_out_db = -90;
    double t_pico_in = 0, t_pico_out = 0, t_clip = -10;
    int compasso_idx = g_m.compasso == 2 ? 0 : g_m.compasso == 3 ? 1 : g_m.compasso == 6 ? 3 : 2;
    float bpm_f = g_m.bpm, metro_vol = g_m.metro_vol;
    char arq_gravacao[1200] = "", nome_gravacao[300] = "";

    while (!WindowShouldClose()) {
        double agora = GetTime();
#ifdef GUITARRA_DEMO
        {   /* só para testes: simula uma corda Lá levemente desafinada e grava uma captura de tela */
            static double fase = 0; afinador = 1;
            if (quadro == 0) status(0, "(captura de tela de teste, com sinal simulado)");
            for (int i = 0; i < 800; i++) {
                unsigned ap = g_m.afin_pos; fase += 2 * 3.14159265 * 108.9 / TAXA;
                g_m.afin[ap % AFINADOR_BUF] = 0.2f * (float)(sin(fase) + 0.4 * sin(2 * fase)); g_m.afin_pos = ap + 1;
            }
            g_m.pico_in = 0.35f; g_m.pico_out = 0.5f; g_m.metro_on = 1; g_m.metro_batida = 1;
            if (quadro == 90) { TakeScreenshot(getenv("GUITARRA_DEMO_PNG") ? getenv("GUITARRA_DEMO_PNG") : "tela.png"); break; }
        }
#endif

        /* IR antigo devolvido pelo áudio */
        if (g_m.ir_velho) { free(g_m.ir_velho); g_m.ir_velho = NULL; }

        /* dispositivo desconectado (o miniaudio para o áudio) ou religado */
        if (audio_aberto()) {
            int tocando = audio_tocando();
            if (!tocando && !g_audio_caiu) { g_audio_caiu = 1; status(1, MSG_AUDIO_CAIU); }
            else if (tocando && g_audio_caiu) { g_audio_caiu = 0; status_audio_ok(); }
        }

        /* --------- arquivos arrastados para a janela (IR) --------- */
        if (IsFileDropped()) {
            FilePathList fl = LoadDroppedFiles();
            if (fl.count > 0) carregar_ir(fl.paths[0]);
            UnloadDroppedFiles(fl);
        }

        /* --------- teclado --------- */
        if (!edit_nome && !edit_in && !edit_out) {
            for (int i = 0; i < NPRESETS; i++) if (IsKeyPressed(KEY_F1 + i)) {
                g_preset_sel = i; g_m.p = g_presets[i];
                snprintf(nome_preset, sizeof nome_preset, "%s", g_presets[i].nome);
            }
            if (IsKeyPressed(KEY_M)) g_m.mudo = !g_m.mudo;
            if (IsKeyPressed(KEY_T)) afinador = !afinador;
            if (IsKeyPressed(KEY_SPACE)) motor_metronomo(&g_m, !g_m.metro_on);
            if (IsKeyPressed(KEY_D)) g_m.p.dist_on = !g_m.p.dist_on;
        }

        /* --------- afinador e medidores --------- */
        if (afinador && quadro % 3 == 0) {
            float f = motor_frequencia(&g_m);
            if (f > 0) freq = (freq > 0 && fabsf(f - freq) / freq < 0.03f) ? 0.7f * freq + 0.3f * f : f;
            else freq = 0;
        }
        if (freq > 0) {
            float midi = 69.0f + 12.0f * log2f(freq / 440.0f);
            float alvo = (midi - lroundf(midi)) * 100.0f;
            cents_ponteiro += 0.25f * (alvo - cents_ponteiro);
        }
        {
            float pi = g_m.pico_in, po = g_m.pico_out;
            g_m.pico_in = 0; g_m.pico_out = 0;
            if (g_m.clip) { t_clip = agora; g_m.clip = 0; }
            float di = pi > 1e-6f ? 20 * log10f(pi) : -90, dout = po > 1e-6f ? 20 * log10f(po) : -90;
            db_in = di > db_in ? di : db_in - 1.2f;
            db_out = dout > db_out ? dout : db_out - 1.2f;
            if (di > pico_in_db || agora - t_pico_in > 1.5) { pico_in_db = di; t_pico_in = agora; }
            if (dout > pico_out_db || agora - t_pico_out > 1.5) { pico_out_db = dout; t_pico_out = agora; }
        }

        /* --------- gravação: tira da fila e escreve no disco --------- */
        if (g_m.gravando || g_m.grav_esc != g_m.grav_lei) descarregar_gravacao();

        /* ================== desenho ================== */
        /* a interface é desenhada em 1120x700 e esticada para o tamanho da janela */
        float esc = fminf((float)GetScreenWidth() / LARG, (float)GetScreenHeight() / ALT);
        float ox = (GetScreenWidth() - LARG * esc) / 2, oy = (GetScreenHeight() - ALT * esc) / 2;
        SetMouseOffset((int)-ox, (int)-oy);
        SetMouseScale(1 / esc, 1 / esc);
        BeginTextureMode(tela);
        ClearBackground(COR_FUNDO);
        if (edit_in || edit_out) GuiLock();

        /* cabeçalho */
        texto(g_fonte_neg, "GuitarraAmp", 20, 12, 28, COR_LARANJA);
        GuiLabel((Rectangle){225, 14, 70, 28}, "Entrada:");
        GuiLabel((Rectangle){600, 14, 50, 28}, "Saída:");
        if (GuiButton((Rectangle){953, 14, 72, 28}, "Aplicar")) {
            g_sel_in = dd_in - 1; g_sel_out = dd_out - 1;
            abrir_audio(); salvar_config();
        }
        if (GuiButton((Rectangle){1030, 14, 72, 28}, "Atualizar")) {
            audio_listar(&g_disp);
            if (g_sel_in >= g_disp.qtd_in) g_sel_in = -1;
            if (g_sel_out >= g_disp.qtd_out) g_sel_out = -1;
            MONTAR_LISTAS();
        }
        {   /* status: diminui a letra se não couber antes da caixa "Exclusivo" */
            float tam = 15;
            while (tam > 11 && MeasureTextEx(g_fonte, g_status, tam, 0).x > 920) tam -= 1;
            texto(g_fonte, g_status, 20, 50, tam, g_status_erro ? COR_VERMELHO : COR_FRACO);
        }
#ifdef _WIN32
        {   /* WASAPI exclusivo: menor latência, mas os outros programas ficam sem som */
            int ex = g_exclusivo;
            caixa(953, 46, "Exclusivo", &ex);
            if (ex != g_exclusivo) { g_exclusivo = ex; abrir_audio(); salvar_config(); }
        }
#endif

        /* ---------- coluna 1: afinador e medidores ---------- */
        Rectangle ra = {20, 80, 340, 300};
        GuiGroupBox(ra, "Afinador");
        desenhar_afinador(ra, freq, cents_ponteiro, afinador);
        caixa(ra.x + 14, ra.y + ra.height - 34, "Afinador ligado (T)", &afinador);
        texto(g_fonte, "Mi2 Lá2 Ré3 Sol3 Si3 Mi4", ra.x + 182, ra.y + ra.height - 30, 14, COR_FRACO);

        Rectangle rm = {20, 395, 340, 155};
        GuiGroupBox(rm, "Sinal");
        int clip_on = agora - t_clip < 1.0;
        desenhar_medidor(rm.x + 14, rm.y + 18, rm.width - 20, "Entrada", db_in, pico_in_db, clip_on);
        desenhar_medidor(rm.x + 14, rm.y + 50, rm.width - 20, "Saída", db_out, pico_out_db, 0);
        {
            const char *dica = clip_on ? "Muito forte: abaixe o volume da guitarra."
                             : (db_in < -58 ? "Sem sinal? Confira a entrada escolhida." : "Sinal chegando. Bom som!");
            texto(g_fonte, dica, rm.x + 14, rm.y + 82, 15, clip_on ? COR_VERMELHO : COR_FRACO);
        }
        bool mudo = g_m.mudo;
        GuiToggle((Rectangle){rm.x + 14, rm.y + 110, rm.width - 28, 30}, mudo ? "MUDO (M) - clique para ouvir" : "Mudo (M)", &mudo);
        g_m.mudo = mudo;

        /* ---------- coluna 2: amplificador ---------- */
        Rectangle rb = {380, 80, 360, 470};
        GuiGroupBox(rb, "Amplificador");
        float x = rb.x + 14, y = rb.y + 20, w = rb.width - 28;
        Preset *p = &g_m.p;
        slider(x, y, w, "Ganho", &p->ganho_db, -12, 36, "%+.0f dB"); y += 38;
        caixa(x, y, "Noise gate", &p->gate_on);
        GuiSliderBar((Rectangle){x + 150, y, w - 150 - 62, 22}, NULL, TextFormat("%.0f dB", p->gate_db), &p->gate_db, -80, -30); y += 38;
        caixa(x, y, "Distorção (D)", &p->dist_on);
        GuiSliderBar((Rectangle){x + 150, y, w - 150 - 62, 22}, NULL, TextFormat("%.0f", p->dist), &p->dist, 1, 60); y += 46;
        texto(g_fonte_neg, "Equalizador", x, y, 17, COR_TEXTO); y += 26;
        slider(x, y, w, "Graves", &p->graves, -12, 12, "%+.0f dB"); y += 34;
        slider(x, y, w, "Médios", &p->medios, -12, 12, "%+.0f dB"); y += 34;
        slider(x, y, w, "Agudos", &p->agudos, -12, 12, "%+.0f dB"); y += 44;
        texto(g_fonte_neg, "Caixa", x, y, 17, COR_TEXTO); y += 26;
        caixa(x, y, "Simular caixa de amplificador", &p->caixa_on); y += 32;
        if (GuiButton((Rectangle){x, y, 160, 28}, "Carregar IR (.wav)...")) {
            char c[1024];
            if (dialogo_abrir_wav(c, sizeof c)) { carregar_ir(c); salvar_config(); }
            else status(0, "Arraste um arquivo .wav de IR para dentro da janela.");
        }
        if (GuiButton((Rectangle){x + 170, y, 160, 28}, "Usar caixa interna")) { usar_caixa_interna(); salvar_config(); }
        y += 34;
        texto(g_fonte, g_m.ir ? TextFormat("IR: %s", g_m.ir->nome) : "Caixa interna (ou arraste um IR .wav aqui)", x, y, 15, COR_FRACO);
        y += 30;
        slider(x, y, w, "Volume", &p->volume, 0, 1.5f, "%.2f");

        /* ---------- coluna 3: efeitos, metrônomo, gravação ---------- */
        Rectangle rc = {760, 80, 340, 195};
        GuiGroupBox(rc, "Efeitos");
        x = rc.x + 14; y = rc.y + 18; w = rc.width - 28;
        caixa(x, y, "Eco", &p->eco_on); y += 28;
        slider(x, y, w, "  Tempo", &p->eco_ms, 80, 1000, "%.0f ms"); y += 30;
        slider(x, y, w, "  Mistura", &p->eco_mix, 0, 0.8f, "%.2f"); y += 32;
        caixa(x, y, "Reverb", &p->rev_on); y += 28;
        slider(x, y, w, "  Tamanho", &p->rev_tam, 0, 1, "%.2f"); y += 30;
        slider(x, y, w, "  Mistura", &p->rev_mix, 0, 1, "%.2f");

        Rectangle rmt = {760, 290, 340, 150};
        GuiGroupBox(rmt, "Metrônomo");
        x = rmt.x + 14; y = rmt.y + 18;
        int mon = g_m.metro_on;
        if (caixa(x, y, "Ligado (Espaço)", &mon) != (g_m.metro_on != 0)) motor_metronomo(&g_m, mon);
        {   /* luzes das batidas */
            int comp = g_m.compasso;
            for (int i = 0; i < comp; i++) {
                Color cl = (g_m.metro_on && g_m.metro_batida == i) ? (i == 0 ? COR_LARANJA : COR_VERDE) : COR_LINHA;
                DrawCircle((int)(x + 175 + i * 24), (int)(y + 11), 8, cl);
            }
        }
        y += 30;
        if (GuiButton((Rectangle){x, y, 28, 22}, "-")) bpm_f = fmaxf(30, roundf(bpm_f) - 1);
        GuiSliderBar((Rectangle){x + 34, y, w - 34 - 124, 22}, NULL, NULL, &bpm_f, 30, 240);
        if (GuiButton((Rectangle){x + w - 84, y, 28, 22}, "+")) bpm_f = fminf(240, roundf(bpm_f) + 1);
        texto(g_fonte, TextFormat("%.0f BPM", roundf(bpm_f)), x + w - 50, y + 3, 15, COR_TEXTO);
        g_m.bpm = roundf(bpm_f);
        y += 32;
        GuiLabel((Rectangle){x, y, 80, 24}, "Compasso");
        GuiToggleGroup((Rectangle){x + 92, y, 50, 24}, "2;3;4;6", &compasso_idx);
        { static const int cv[4] = {2, 3, 4, 6}; g_m.compasso = cv[compasso_idx]; }
        y += 32;
        slider(x, y, w, "Volume", &metro_vol, 0, 1, "%.2f");
        g_m.metro_vol = metro_vol;

        Rectangle rg = {760, 455, 340, 95};
        GuiGroupBox(rg, "Gravação");
        x = rg.x + 14; y = rg.y + 16;
        if (!g_m.gravando) {
            if (GuiButton((Rectangle){x, y, 150, 30}, "● Gravar")) {
                char pasta[1100], dh[40];
                snprintf(pasta, sizeof pasta, "%sgravacoes", g_pasta);
                criar_pasta(pasta);
                data_hora(dh, sizeof dh);
                snprintf(nome_gravacao, sizeof nome_gravacao, "Gravacao_%s.wav", dh);
                snprintf(arq_gravacao, sizeof arq_gravacao, "%s" SEP "%s", pasta, nome_gravacao);
                if (gravador_iniciar(arq_gravacao)) {
                    g_m.grav_lei = g_m.grav_esc; g_m.grav_perdidas = 0; g_amostras_gravadas = 0; g_m.gravando = 1;
                } else status(1, "Não consegui criar o arquivo de gravação.");
            }
        } else {
            int cor_antiga = GuiGetStyle(BUTTON, BASE_COLOR_NORMAL);
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, (int)0x8a2a22ff);
            int parar = GuiButton((Rectangle){x, y, 150, 30}, "■ Parar");
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, cor_antiga);
            if (parar) {
                g_m.gravando = 0;
                WaitTime(0.03);                     /* deixa o bloco de áudio em andamento terminar */
                descarregar_gravacao();
                gravador_parar();
                char msg[600];
                unsigned perdidas = g_m.grav_perdidas;
                if (perdidas)
                    snprintf(msg, sizeof msg, "Gravação salva: gravacoes" SEP "%s.  ATENÇÃO: perdeu %.1f s "
                             "(o programa ficou parado, ex.: janela arrastada).",
                             nome_gravacao, (double)perdidas / TAXA);
                else snprintf(msg, sizeof msg, "Gravação salva: gravacoes" SEP "%s", nome_gravacao);
                status(perdidas != 0, msg);
            }
        }
        if (GuiButton((Rectangle){x + 160, y, 152, 30}, "Abrir pasta")) {
            char pasta[1100]; snprintf(pasta, sizeof pasta, "%sgravacoes", g_pasta);
            criar_pasta(pasta); abrir_pasta(pasta);
        }
        y += 38;
        {
            int seg = (int)(g_amostras_gravadas / TAXA);
            if (g_m.gravando) {
                if (((int)(agora * 2)) % 2) DrawCircle((int)x + 6, (int)y + 9, 6, COR_VERMELHO);
                texto(g_fonte, TextFormat("Gravando  %02d:%02d%s", seg / 60, seg % 60,
                                          g_m.grav_perdidas ? "  (perdeu trechos!)" : ""), x + 18, y, 16, COR_VERMELHO);
            } else if (nome_gravacao[0])
                texto(g_fonte, TextFormat("Última: %s (%02d:%02d)", nome_gravacao, seg / 60, seg % 60), x, y, 14, COR_FRACO);
            else texto(g_fonte, "Grava só a guitarra (sem o metrônomo).", x, y, 14, COR_FRACO);
        }

        /* ---------- presets ---------- */
        Rectangle rp = {20, 565, 1080, 122};
        GuiGroupBox(rp, "Presets");
        for (int i = 0; i < NPRESETS; i++) {
            bool ativo = (g_preset_sel == i);
            Rectangle bt = {rp.x + 14 + i * 176, rp.y + 18, 168, 40};
            GuiToggle(bt, TextFormat("F%d  %s", i + 1, g_presets[i].nome), &ativo);
            if (ativo && g_preset_sel != i) {
                g_preset_sel = i; g_m.p = g_presets[i];
                snprintf(nome_preset, sizeof nome_preset, "%s", g_presets[i].nome);
                salvar_config();
            }
        }
        y = rp.y + 66;
        GuiLabel((Rectangle){rp.x + 14, y, 60, 30}, "Nome:");
        if (GuiTextBox((Rectangle){rp.x + 70, y, 250, 30}, nome_preset, 24, edit_nome)) edit_nome = !edit_nome;
        if (GuiButton((Rectangle){rp.x + 330, y, 230, 30}, "Salvar ajustes neste preset")) {
            g_presets[g_preset_sel] = g_m.p;
            snprintf(g_presets[g_preset_sel].nome, sizeof g_presets[g_preset_sel].nome, "%s", nome_preset[0] ? nome_preset : "Preset");
            snprintf(g_m.p.nome, sizeof g_m.p.nome, "%s", g_presets[g_preset_sel].nome);
            salvar_config();
            status(0, TextFormat("Preset \"%s\" salvo.", g_presets[g_preset_sel].nome));
        }
        if (GuiButton((Rectangle){rp.x + 570, y, 150, 30}, "Desfazer mudanças")) g_m.p = g_presets[g_preset_sel];
        if (GuiButton((Rectangle){rp.x + 730, y, 200, 30}, "Restaurar presets de fábrica")) {
            presets_fabrica(); g_m.p = g_presets[g_preset_sel];
            snprintf(nome_preset, sizeof nome_preset, "%s", g_presets[g_preset_sel].nome);
            salvar_config(); status(0, "Presets de fábrica restaurados.");
        }
        texto(g_fonte, "Atalhos: F1–F6 presets  •  D distorção  •  M mudo  •  T afinador  •  Espaço metrônomo"
                       "  •  Arraste um IR .wav para a janela", rp.x + 14, y + 35, 14, COR_FRACO);

        /* listas de dispositivos por último (ficam por cima) */
        GuiUnlock();
        if (edit_in) GuiLock();
        if (GuiDropdownBox((Rectangle){650, 14, 295, 28}, lista_out, &dd_out, edit_out)) edit_out = !edit_out;
        GuiUnlock();
        if (edit_out) GuiLock();
        if (GuiDropdownBox((Rectangle){295, 14, 300, 28}, lista_in, &dd_in, edit_in)) edit_in = !edit_in;
        GuiUnlock();

        EndTextureMode();
        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(tela.texture, (Rectangle){0, 0, LARG, -ALT}, (Rectangle){ox, oy, LARG * esc, ALT * esc},
                       (Vector2){0, 0}, 0, WHITE);
        EndDrawing();
        quadro++;
    }

    salvar_config();
    audio_finalizar();                      /* para o áudio antes: nada mais entra na fila */
    if (g_m.gravando) { g_m.gravando = 0; descarregar_gravacao(); gravador_parar(); }
    motor_liberar(&g_m);
    UnloadFont(g_fonte); UnloadFont(g_fonte_neg); UnloadFont(g_fonte_grande);
    UnloadRenderTexture(tela);
    CloseWindow();
    return 0;
}
