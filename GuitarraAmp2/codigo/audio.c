/*
 * audio.c - parte de áudio e sistema do GuitarraAmp (miniaudio + Windows/Linux)
 */
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
#include "plataforma.h"

#include <string.h>
#include <time.h>

#ifdef _WIN32
  #include <windows.h>
  #include <commdlg.h>
  #include <shellapi.h>
  #include <direct.h>
  static void utf8_para_wide(const char *s, wchar_t *w, int tam) { MultiByteToWideChar(CP_UTF8, 0, s, -1, w, tam); }
  static void wide_para_utf8(const wchar_t *w, char *s, int tam) { WideCharToMultiByte(CP_UTF8, 0, w, -1, s, tam, NULL, NULL); }
#else
  #include <sys/stat.h>
  #include <unistd.h>
#endif

static ma_context      g_ctx;
static int             g_ctx_ok = 0;
static ma_device       g_dev;
static int             g_dev_ok = 0;
static ma_device_info *g_in, *g_out;
static ma_uint32       g_qin, g_qout;
static Motor          *g_motor;

static void callback(ma_device *d, void *saida, const void *entrada, ma_uint32 frames)
{
    motor_bloco(g_motor, (const float *)entrada, (int)d->capture.channels,
                (float *)saida, (int)d->playback.channels, (int)frames);
}

int audio_iniciar(void)
{
    if (ma_context_init(NULL, 0, NULL, &g_ctx) != MA_SUCCESS) return 0;
    g_ctx_ok = 1;
    return 1;
}

void audio_finalizar(void)
{
    audio_fechar();
    if (g_ctx_ok) ma_context_uninit(&g_ctx);
    g_ctx_ok = 0;
}

static void copiar_nome(char *dst, const char *src)
{
    /* o raygui separa itens com ';' e o nome não pode ser gigante */
    int k = 0;
    for (int i = 0; src[i] && k < NOME_DISP - 1; i++) dst[k++] = (src[i] == ';') ? ',' : src[i];
    dst[k] = 0;
}

void audio_listar(ListaDispositivos *l)
{
    memset(l, 0, sizeof *l);
    if (!g_ctx_ok) return;
    if (ma_context_get_devices(&g_ctx, &g_out, &g_qout, &g_in, &g_qin) != MA_SUCCESS) { g_qin = g_qout = 0; return; }
    l->qtd_in  = g_qin  > MAX_DISP ? MAX_DISP : (int)g_qin;
    l->qtd_out = g_qout > MAX_DISP ? MAX_DISP : (int)g_qout;
    for (int i = 0; i < l->qtd_in; i++)  copiar_nome(l->in[i], g_in[i].name);
    for (int i = 0; i < l->qtd_out; i++) copiar_nome(l->out[i], g_out[i].name);
}

int audio_abrir(Motor *m, int idx_in, int idx_out, int exclusivo, int bloco, char *msg, int tam_msg)
{
    audio_fechar();
    g_motor = m;
    ma_device_config cfg = ma_device_config_init(ma_device_type_duplex);
    cfg.capture.pDeviceID  = (idx_in >= 0 && (ma_uint32)idx_in < g_qin) ? &g_in[idx_in].id : NULL;
    cfg.capture.format     = ma_format_f32;
    cfg.capture.channels   = 0;
    cfg.playback.pDeviceID = (idx_out >= 0 && (ma_uint32)idx_out < g_qout) ? &g_out[idx_out].id : NULL;
    cfg.playback.format    = ma_format_f32;
    cfg.playback.channels  = 2;
    cfg.sampleRate         = TAXA;
#ifdef _WIN32
    /* WASAPI: pede um período pequeno (128 quadros = 2,7 ms). Para o modo de baixa latência
       (IAudioClient3) o miniaudio arredonda o pedido para baixo até um múltiplo do período
       fundamental do driver, sobe até o mínimo dele e só usa o modo se o resultado não ficar
       menor que o pedido. Com 240 (5 ms) e um driver de passo 32, dava 224 < 240 e ele caía
       nos 10 ms de sempre; 128 é múltiplo dos passos comuns. Estalos? Aumente "bloco" no .ini. */
    cfg.periodSizeInFrames = bloco > 0 ? (ma_uint32)bloco : 128;
    /* Baixa latência só funciona com a taxa nativa do dispositivo: se ele não estiver em 48 kHz,
       a conversão é feita pelo miniaudio (não pelo Windows), e assim ela continua valendo. */
    cfg.wasapi.noAutoConvertSRC = MA_TRUE;
    cfg.wasapi.usage = ma_wasapi_usage_pro_audio;   /* prioridade de áudio profissional (MMCSS) */
#else
    (void)bloco;
    cfg.periodSizeInMilliseconds = 5;
#endif
    cfg.performanceProfile = ma_performance_profile_low_latency;
    cfg.dataCallback       = callback;
    if (exclusivo) cfg.capture.shareMode = cfg.playback.shareMode = ma_share_mode_exclusive;

    ma_result r = ma_device_init(&g_ctx, &cfg, &g_dev);
    int caiu_para_compartilhado = 0;
    if (r != MA_SUCCESS && exclusivo) {
        cfg.capture.shareMode = cfg.playback.shareMode = ma_share_mode_shared;
        r = ma_device_init(&g_ctx, &cfg, &g_dev);
        caiu_para_compartilhado = (r == MA_SUCCESS);
    }
    if (r != MA_SUCCESS) {
        snprintf(msg, tam_msg, "Não consegui abrir o áudio: %s", ma_result_description(r));
        return 0;
    }
    if (ma_device_start(&g_dev) != MA_SUCCESS) {
        ma_device_uninit(&g_dev);
        snprintf(msg, tam_msg, "Não consegui iniciar o áudio.");
        return 0;
    }
    g_dev_ok = 1;
    snprintf(msg, tam_msg, caiu_para_compartilhado
             ? "O modo exclusivo não está disponível neste dispositivo; usando o compartilhado."
             : "Áudio ligado.");
    return 1;
}

void audio_fechar(void)
{
    if (g_dev_ok) ma_device_uninit(&g_dev);
    g_dev_ok = 0;
}

int audio_aberto(void) { return g_dev_ok; }

/* O miniaudio para o dispositivo sozinho quando ele é desconectado (e, no Windows,
   religa quando o mesmo dispositivo volta). Aberto mas parado = sem som. */
int audio_tocando(void) { return g_dev_ok && ma_device_get_state(&g_dev) == ma_device_state_started; }
const char *audio_nome_entrada(void) { return g_dev_ok ? g_dev.capture.name : "-"; }
const char *audio_nome_saida(void)   { return g_dev_ok ? g_dev.playback.name : "-"; }
const char *audio_backend(void)      { return g_ctx_ok ? ma_get_backend_name(g_ctx.backend) : "-"; }

/* Tempos em ms do que o dispositivo realmente aceitou (os quadros internos estão na taxa do
   dispositivo, que pode não ser 48 kHz). */
static double ms_internos(double quadros, ma_uint32 taxa) { return 1000.0 * quadros / (taxa ? taxa : TAXA); }

float audio_latencia_ms(void)
{
    if (!g_dev_ok) return 0.0f;
    return (float)(ms_internos((double)g_dev.capture.internalPeriodSizeInFrames * g_dev.capture.internalPeriods,
                               g_dev.capture.internalSampleRate)
                 + ms_internos((double)g_dev.playback.internalPeriodSizeInFrames * g_dev.playback.internalPeriods,
                               g_dev.playback.internalSampleRate));
}

float audio_periodo_ms(void)
{
    if (!g_dev_ok) return 0.0f;
    double a = ms_internos(g_dev.capture.internalPeriodSizeInFrames, g_dev.capture.internalSampleRate);
    double b = ms_internos(g_dev.playback.internalPeriodSizeInFrames, g_dev.playback.internalSampleRate);
    return (float)(a > b ? a : b);
}

int audio_taxa_dispositivo(void) { return g_dev_ok ? (int)g_dev.playback.internalSampleRate : 0; }

int audio_exclusivo(void)
{
    return g_dev_ok && g_dev.playback.shareMode == ma_share_mode_exclusive;
}

/* ------------------------------------------------------------------ */
int arquivo_ler_audio(const char *caminho, float **amostras, int *n, int max_n, char *erro, int tam_erro)
{
    ma_decoder dec;
    ma_decoder_config dc = ma_decoder_config_init(ma_format_f32, 1, TAXA);
    ma_result r;
#ifdef _WIN32
    wchar_t w[1024]; utf8_para_wide(caminho, w, 1024);
    r = ma_decoder_init_file_w(w, &dc, &dec);
#else
    r = ma_decoder_init_file(caminho, &dc, &dec);
#endif
    if (r != MA_SUCCESS) { snprintf(erro, tam_erro, "Não consegui abrir o arquivo (%s).", ma_result_description(r)); return 0; }
    float *buf = (float *)calloc((size_t)max_n, sizeof(float));
    ma_uint64 lidos = 0;
    ma_decoder_read_pcm_frames(&dec, buf, (ma_uint64)max_n, &lidos);
    ma_decoder_uninit(&dec);
    if (lidos == 0) { free(buf); snprintf(erro, tam_erro, "O arquivo está vazio."); return 0; }
    *amostras = buf; *n = (int)lidos;
    return 1;
}

/* ------------------------------------------------------------------ */
static FILE *g_wav;
static unsigned g_wav_amostras;

static void escreve32(FILE *f, unsigned v) { unsigned char b[4] = {v, v >> 8, v >> 16, v >> 24}; fwrite(b, 1, 4, f); }
static void escreve16(FILE *f, unsigned v) { unsigned char b[2] = {v, v >> 8}; fwrite(b, 1, 2, f); }

static void cabecalho_wav(FILE *f, unsigned amostras)
{
    unsigned dados = amostras * 2;
    fwrite("RIFF", 1, 4, f); escreve32(f, 36 + dados); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); escreve32(f, 16); escreve16(f, 1); escreve16(f, 1);
    escreve32(f, TAXA); escreve32(f, TAXA * 2); escreve16(f, 2); escreve16(f, 16);
    fwrite("data", 1, 4, f); escreve32(f, dados);
}

int gravador_iniciar(const char *caminho)
{
    gravador_parar();
    g_wav = abrir_arquivo(caminho, "wb");
    if (!g_wav) return 0;
    g_wav_amostras = 0;
    cabecalho_wav(g_wav, 0);
    return 1;
}

void gravador_escrever(const float *a, int n)
{
    if (!g_wav) return;
    for (int i = 0; i < n; i++) {
        float v = a[i] * 32767.0f;
        if (v > 32767.0f) v = 32767.0f; else if (v < -32768.0f) v = -32768.0f;
        escreve16(g_wav, (unsigned)(int)lrintf(v) & 0xFFFF);
    }
    g_wav_amostras += (unsigned)n;
}

void gravador_parar(void)
{
    if (!g_wav) return;
    fseek(g_wav, 0, SEEK_SET);
    cabecalho_wav(g_wav, g_wav_amostras);
    fclose(g_wav);
    g_wav = NULL;
}

/* ------------------------------------------------------------------ */
FILE *abrir_arquivo(const char *caminho, const char *modo)
{
#ifdef _WIN32
    wchar_t w[1024], wm[8];
    utf8_para_wide(caminho, w, 1024); utf8_para_wide(modo, wm, 8);
    return _wfopen(w, wm);
#else
    return fopen(caminho, modo);
#endif
}

void criar_pasta(const char *caminho)
{
#ifdef _WIN32
    wchar_t w[1024]; utf8_para_wide(caminho, w, 1024); _wmkdir(w);
#else
    mkdir(caminho, 0755);
#endif
}

void pasta_programa(char *out, int tam)
{
#ifdef _WIN32
    wchar_t w[1024];
    DWORD n = GetModuleFileNameW(NULL, w, 1024);
    while (n > 0 && w[n - 1] != L'\\' && w[n - 1] != L'/') n--;
    w[n] = 0;
    wide_para_utf8(w, out, tam);
#else
    char b[1024];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    if (n < 0) n = 0;
    b[n] = 0;
    while (n > 0 && b[n - 1] != '/') n--;
    b[n] = 0;
    snprintf(out, tam, "%s", n ? b : "./");
#endif
}

void abrir_pasta(const char *caminho)
{
#ifdef _WIN32
    wchar_t w[1024]; utf8_para_wide(caminho, w, 1024);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
#else
    char cmd[1200]; snprintf(cmd, sizeof cmd, "xdg-open \"%s\" >/dev/null 2>&1 &", caminho);
    if (system(cmd)) {}
#endif
}

int dialogo_abrir_wav(char *caminho, int tam)
{
#ifdef _WIN32
    wchar_t arq[1024] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = L"Áudio (*.wav)\0*.wav\0Todos os arquivos\0*.*\0";
    ofn.lpstrFile = arq;
    ofn.nMaxFile = 1024;
    ofn.lpstrTitle = L"Escolha o arquivo de IR da caixa";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return 0;
    wide_para_utf8(arq, caminho, tam);
    return 1;
#else
    (void)caminho; (void)tam;
    return 0;
#endif
}

void data_hora(char *out, int tam)
{
    time_t t = time(NULL);
    struct tm *lt = localtime(&t);
    strftime(out, (size_t)tam, "%Y-%m-%d_%H-%M-%S", lt);
}
