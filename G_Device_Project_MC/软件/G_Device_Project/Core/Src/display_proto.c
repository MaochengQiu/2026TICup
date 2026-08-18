#include "display_proto.h"
#include "usart.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

#define HMI_FORMAT_MAX_LEN       (256U)
#define HMI_TX_RING_SIZE         (32768U)
#define HMI_TX_CHUNK_MAX         (1024U)
#define HMI_WAVE_BACKLOG_LIMIT   (16000U)
#define HMI_WAVE_Y_MARGIN        (18.0f)
#define HMI_WAVE_POINTS           (480U)
#define HMI_PLOT_X                (24U)
#define HMI_PLOT_Y                (326U)
#define HMI_PLOT_W                (520U)
#define HMI_PLOT_H                (122U)

static uint8_t s_tx_ring[HMI_TX_RING_SIZE];
static volatile uint32_t s_head = 0U;
static volatile uint32_t s_tail = 0U;
static volatile uint32_t s_used = 0U;
static volatile uint16_t s_tx_len = 0U;
static volatile uint8_t s_tx_busy = 0U;
static volatile uint32_t s_dropped_cmd = 0U;
static uint8_t s_frozen = 0U;

static uint32_t EnterCritical(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void ExitCritical(uint32_t primask)
{
    if (primask == 0U) __enable_irq();
}

static void HmiTryStartTx(void)
{
    uint8_t *ptr;
    uint16_t len;
    uint32_t primask = EnterCritical();

    if (s_tx_busy || (s_used == 0U))
    {
        ExitCritical(primask);
        return;
    }

    {
        uint32_t contiguous = HMI_TX_RING_SIZE - s_tail;
        if (contiguous > s_used) contiguous = s_used;
        if (contiguous > HMI_TX_CHUNK_MAX) contiguous = HMI_TX_CHUNK_MAX;
        ptr = &s_tx_ring[s_tail];
        len = (uint16_t)contiguous;
        s_tx_len = len;
        s_tx_busy = 1U;
    }
    ExitCritical(primask);

    if (HAL_UART_Transmit_IT(&huart2, ptr, len) != HAL_OK)
    {
        primask = EnterCritical();
        s_tx_busy = 0U;
        s_tx_len = 0U;
        ++s_dropped_cmd;
        ExitCritical(primask);
    }
}

static uint8_t EnqueueBytes(const uint8_t *data, uint32_t len)
{
    uint32_t first;
    uint32_t primask;

    if ((data == NULL) || (len == 0U) || (len > HMI_TX_RING_SIZE)) return 0U;

    primask = EnterCritical();
    if ((HMI_TX_RING_SIZE - s_used) < len)
    {
        ++s_dropped_cmd;
        ExitCritical(primask);
        return 0U;
    }

    first = HMI_TX_RING_SIZE - s_head;
    if (first > len) first = len;
    memcpy(&s_tx_ring[s_head], data, first);
    if (len > first) memcpy(&s_tx_ring[0], data + first, len - first);
    s_head = (s_head + len) % HMI_TX_RING_SIZE;
    s_used += len;
    ExitCritical(primask);
    HmiTryStartTx();
    return 1U;
}

void HMI_Init(void)
{
    uint32_t primask = EnterCritical();
    s_head = 0U;
    s_tail = 0U;
    s_used = 0U;
    s_tx_len = 0U;
    s_tx_busy = 0U;
    s_dropped_cmd = 0U;
    ExitCritical(primask);
}

void HMI_SendCmd(const char *fmt, ...)
{
    char text[HMI_FORMAT_MAX_LEN];
    uint8_t packet[HMI_FORMAT_MAX_LEN + 3U];
    va_list args;
    int len;

    if (fmt == NULL) return;
    va_start(args, fmt);
    len = vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    if (len < 0) return;
    if ((uint32_t)len >= sizeof(text)) len = (int)sizeof(text) - 1;

    memcpy(packet, text, (uint32_t)len);
    packet[len] = 0xFFU;
    packet[len + 1] = 0xFFU;
    packet[len + 2] = 0xFFU;
    (void)EnqueueBytes(packet, (uint32_t)len + 3U);
}

void HMI_UART_TxCpltCallback(void)
{
    uint32_t primask = EnterCritical();
    if (s_tx_busy)
    {
        const uint32_t sent = s_tx_len;
        s_tail = (s_tail + sent) % HMI_TX_RING_SIZE;
        s_used -= sent;
        s_tx_len = 0U;
        s_tx_busy = 0U;
    }
    ExitCritical(primask);
    HmiTryStartTx();
}

uint32_t HMI_GetDroppedCmdCount(void)
{
    return s_dropped_cmd;
}

uint32_t HMI_GetPendingBytes(void)
{
    return s_used;
}

void Display_SetFrozen(uint8_t frozen)
{
    s_frozen = (frozen != 0U) ? 1U : 0U;
}

static void FormatKiloHertz(float32_t freq_hz, char *buf, uint32_t buf_len)
{
    int32_t total_hz = (int32_t)lroundf(freq_hz);
    int32_t whole_khz;
    int32_t frac_hz;
    if (total_hz < 0) total_hz = 0;
    whole_khz = total_hz / 1000;
    frac_hz = total_hz % 1000;
    (void)snprintf(buf, buf_len, "%ld.%03ld kHz", (long)whole_khz, (long)frac_hz);
}

static void FormatMilliVolt(float32_t volt, char *buf, uint32_t buf_len)
{
    int32_t centi_mv = (int32_t)lroundf(volt * 100000.0f);
    int32_t whole = centi_mv / 100;
    int32_t frac = centi_mv % 100;
    if (frac < 0) frac = -frac;
    (void)snprintf(buf, buf_len, "%ld.%02ld mV", (long)whole, (long)frac);
}

static const char *GetStatus(const MeasureResult_t *result)
{
    if (s_frozen != 0U) return "FREEZE";
    if (result->mode == PROCESS_INVALID_CLIPPED) return "CLIP";
    if (result->mode == PROCESS_INTERFERENCE_CANCEL) return "INTF";
    if ((result->f0_hz <= 0.0f) || (result->n_lines == 0U)) return "UNLOCK";
    return "LOCK";
}

static void SendWaveform(const MeasureResult_t *result)
{
    uint8_t wave_packet[HMI_WAVE_POINTS + 3U];
    uint16_t p;
    float32_t vmin;
    float32_t vmax;
    float32_t center;
    float32_t half_span;

    if ((result->waveform_len == 0U) || (HMI_GetPendingBytes() > HMI_WAVE_BACKLOG_LIMIT)) return;

    vmin = result->waveform[0];
    vmax = result->waveform[0];
    for (p = 1U; p < result->waveform_len; ++p)
    {
        if (result->waveform[p] < vmin) vmin = result->waveform[p];
        if (result->waveform[p] > vmax) vmax = result->waveform[p];
    }
    center = 0.5f * (vmax + vmin);
    half_span = 0.5f * (vmax - vmin);
    if (half_span < 1.0e-9f) half_span = 1.0e-9f;

    for (p = 0U; p < HMI_WAVE_POINTS; ++p)
    {
        const uint16_t src = (uint16_t)(((uint32_t)p * (result->waveform_len - 1U)) /
                                        (HMI_WAVE_POINTS - 1U));
        int32_t value = (int32_t)lroundf(127.5f + (127.5f - HMI_WAVE_Y_MARGIN) *
                          (result->waveform[src] - center) / half_span);
        if (value < 0) value = 0;
        if (value > 255) value = 255;
        wave_packet[p] = (uint8_t)value;
    }
    wave_packet[HMI_WAVE_POINTS] = 0xFFU;
    wave_packet[HMI_WAVE_POINTS + 1U] = 0xFFU;
    wave_packet[HMI_WAVE_POINTS + 2U] = 0xFFU;

    HMI_SendCmd("cle s0,0");
    HMI_SendCmd("addt 5,0,480");
    (void)EnqueueBytes(wave_packet, sizeof(wave_packet));
}

void Display_SendPage0(const MeasureResult_t *result, AppTask_t task)
{
    char upp[24];
    char urms[24];
    char f0[24];
    (void)task;

    if (result == NULL) return;
    FormatMilliVolt(result->upp_recon_v, upp, sizeof(upp));
    FormatMilliVolt(result->urms_v, urms, sizeof(urms));
    FormatKiloHertz(result->f0_hz, f0, sizeof(f0));

    HMI_SendCmd("main.tUpp.txt=\"%s\"", upp);
    HMI_SendCmd("main.tUrms.txt=\"%s\"", urms);
    HMI_SendCmd("main.tF0.txt=\"%s\"", f0);
    HMI_SendCmd("main.tThd.txt=\"--\"");
    HMI_SendCmd("main.tStatus.txt=\"%s\"", GetStatus(result));
    SendWaveform(result);
}

void Display_SendPage1(const MeasureResult_t *result)
{
    uint8_t k;
    float32_t max_amp = 1.0e-9f;
    const int32_t baseline = (int32_t)(HMI_PLOT_Y + HMI_PLOT_H - 1U);

    if (result == NULL) return;
    for (k = 0U; k < result->n_lines; ++k)
    {
        if (result->lines[k].amp_v > max_amp) max_amp = result->lines[k].amp_v;
    }

    HMI_SendCmd("fill %u,%u,%u,%u,0", HMI_PLOT_X, HMI_PLOT_Y, HMI_PLOT_W, HMI_PLOT_H);
    HMI_SendCmd("line %u,%ld,%u,%ld,65535", HMI_PLOT_X, (long)baseline,
                HMI_PLOT_X + HMI_PLOT_W - 1U, (long)baseline);
    HMI_SendCmd("line %u,%u,%u,%ld,65535", HMI_PLOT_X, HMI_PLOT_Y,
                HMI_PLOT_X, (long)baseline);

    for (k = 0U; k < APP_MAX_SPECTRUM_LINES; ++k)
    {
        char content[48];
        if (k < result->n_lines)
        {
            char amp[24];
            char freq[24];
            int32_t x = (int32_t)HMI_PLOT_X + (int32_t)lroundf((float32_t)(HMI_PLOT_W - 1U) *
                        result->lines[k].freq_hz / 500000.0f);
            int32_t h = (int32_t)lroundf((float32_t)(HMI_PLOT_H - 12U) *
                        result->lines[k].amp_v / max_amp);
            if (x < (int32_t)HMI_PLOT_X) x = (int32_t)HMI_PLOT_X;
            if (x >= (int32_t)(HMI_PLOT_X + HMI_PLOT_W)) x = (int32_t)(HMI_PLOT_X + HMI_PLOT_W - 1U);
            if (h < 2) h = 2;
            if (h > (int32_t)(HMI_PLOT_H - 12U)) h = (int32_t)(HMI_PLOT_H - 12U);
            HMI_SendCmd("fill %ld,%ld,4,%ld,65504", (long)(x - 2),
                        (long)(baseline - h), (long)h);
            FormatMilliVolt(result->lines[k].amp_v, amp, sizeof(amp));
            FormatKiloHertz(result->lines[k].freq_hz, freq, sizeof(freq));
            (void)snprintf(content, sizeof(content), "%u: %s %s", (unsigned int)(k + 1U), freq, amp);
        }
        else
        {
            (void)snprintf(content, sizeof(content), "%u: --", (unsigned int)(k + 1U));
        }
        HMI_SendCmd("main.tC%u.txt=\"%s\"", (unsigned int)(k + 1U), content);
    }
}

void Display_SendPage2(uint32_t dropped_frames, uint32_t copy_us,
                       const MeasureResult_t *result)
{
    (void)dropped_frames;
    (void)copy_us;
    (void)result;
    /* TJC v2 has no diagnostic text control in the agreed main-page contract. */
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) HMI_UART_TxCpltCallback();
}
