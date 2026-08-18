#include "app_main.h"
#include "signal_capture.h"
#include "fft_engine.h"
#include "measure.h"
#include "display_proto.h"
#include "debug_log.h"
#include "hmi_input.h"

static AppState_t s_state;
static AppTask_t s_task;
static uint8_t s_cycles_to_show;
static uint8_t s_frozen;
static uint32_t s_task_start_tick;
static uint32_t s_last_hmi_tick;
static uint16_t s_raw_frame[APP_N_FFT];
static MeasureResult_t s_result;

static void GetTaskBand(AppTask_t task, float32_t *lo, float32_t *hi)
{
    if (task == APP_TASK_UA)
    {
        *lo = APP_TASK1_BAND_LO_HZ;
        *hi = APP_TASK1_BAND_HI_HZ;
    }
    else if (task == APP_TASK_UB)
    {
        *lo = APP_TASK2_BAND_LO_HZ;
        *hi = APP_TASK2_BAND_HI_HZ;
    }
    else
    {
        *lo = APP_TASK3_BAND_LO_HZ;
        *hi = APP_TASK3_BAND_HI_HZ;
    }
}

static void RestartMeasurement(void)
{
    s_task_start_tick = HAL_GetTick();
    if (SignalCapture_Start() == 0U)
    {
        s_state = APP_STATE_CAPTURING;
    }
    else
    {
        s_state = APP_STATE_IDLE;
        Debug_Printf("ERROR: capture start failed count=%lu\r\n",
                     (unsigned long)SignalCapture_GetErrorCount());
    }
}

uint8_t App_Init(void)
{
    /* Build all expensive trigonometric tables before sampling starts. */
    FFT_Init();
    HMI_Init();
    DebugLog_Init();
    HmiInput_Init();

    if (SignalCapture_Init() != 0U)
    {
        return 0U;
    }

    s_task = APP_TASK_UA;
    s_cycles_to_show = 1U;
    s_frozen = 0U;
    Display_SetFrozen(0U);
    s_last_hmi_tick = 0U;
    s_state = APP_STATE_IDLE;
    RestartMeasurement();
    return (uint8_t)(s_state == APP_STATE_CAPTURING);
}

static void HandleKeyEvent(KeyId_t key)
{
    switch (key)
    {
        case KEY_1:
            s_cycles_to_show = 1U;
            if (s_frozen == 0U) RestartMeasurement();
            break;

        case KEY_2:
            s_cycles_to_show = 3U;
            if (s_frozen == 0U) RestartMeasurement();
            break;

        case KEY_3:
            s_frozen = (uint8_t)(1U - s_frozen);
            Display_SetFrozen(s_frozen);
            if (s_frozen == 0U) RestartMeasurement();
            break;

        case KEY_4:
            /* Calibration capture is not implemented in this firmware yet.
             * Preserve the current result and make the request visible in debug. */
            Debug_Printf("INFO: zero calibration requested (algorithm pending)\r\n");
            break;

        default:
            break;
    }
}

void App_Run(void)
{
    const KeyId_t key = HmiInput_GetEvent();
    if (key != KEY_NONE) HandleKeyEvent(key);

    if (s_frozen != 0U)
    {
        const uint32_t now = HAL_GetTick();
        if ((now - s_last_hmi_tick) >= APP_HMI_REFRESH_PERIOD_MS)
        {
            s_last_hmi_tick = now;
            Display_SendPage0(&s_result, s_task);
            Display_SendPage1(&s_result);
        }
        return;
    }

    switch (s_state)
    {
        case APP_STATE_CAPTURING:
            if (SignalCapture_FetchFrame(s_raw_frame, APP_N_FFT))
            {
                s_state = APP_STATE_ANALYZING;
            }
            else if ((HAL_GetTick() - s_task_start_tick) > APP_TASK_TIMEOUT_MS)
            {
                Debug_Printf("WARN: capture timeout err=%lu\r\n",
                             (unsigned long)SignalCapture_GetErrorCount());
                RestartMeasurement();
            }
            break;

        case APP_STATE_ANALYZING:
        {
            float32_t lo;
            float32_t hi;
            GetTaskBand(s_task, &lo, &hi);
            Measure_Process(s_raw_frame, APP_N_FFT, APP_FS_HZ,
                            lo, hi, s_cycles_to_show, &s_result);

#if APP_DEBUG_PRINT_URMS_COMPARE
            if (DebugLog_GetVerbose())
            {
                Debug_Printf("f0=%luHz lines=%u Upp=%lumV Urms=%lumV energy=%lumV mode=%u fft=%luus total=%luus\r\n",
                             (unsigned long)s_result.f0_hz,
                             (unsigned int)s_result.n_lines,
                             (unsigned long)(s_result.upp_recon_v * 1000.0f),
                             (unsigned long)(s_result.urms_v * 1000.0f),
                             (unsigned long)(s_result.urms_energy_v * 1000.0f),
                             (unsigned int)s_result.mode,
                             (unsigned long)s_result.fft_time_us,
                             (unsigned long)s_result.total_time_us);
            }
#endif
            s_state = APP_STATE_DISPLAY;
            break;
        }

        case APP_STATE_DISPLAY:
        {
            const uint32_t now = HAL_GetTick();
            if ((now - s_last_hmi_tick) >= APP_HMI_REFRESH_PERIOD_MS)
            {
                s_last_hmi_tick = now;
                Display_SendPage0(&s_result, s_task);
                Display_SendPage1(&s_result);
            }
            RestartMeasurement();
            break;
        }

        case APP_STATE_IDLE:
        default:
            RestartMeasurement();
            break;
    }
}
