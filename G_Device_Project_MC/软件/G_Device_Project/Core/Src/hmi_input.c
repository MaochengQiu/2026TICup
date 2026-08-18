/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    hmi_input.c
  * @brief   TJC virtual-button frame receiver on USART2 RX.
  ******************************************************************************
  */
/* USER CODE END Header */
#include "hmi_input.h"
#include "usart.h"

#define HMI_KEY_EVT_QUEUE_LEN  (4U)

typedef enum
{
    RX_WAIT_HEAD0 = 0,
    RX_WAIT_HEAD1,
    RX_WAIT_CMD,
    RX_WAIT_ARG,
    RX_WAIT_TAIL0,
    RX_WAIT_TAIL1
} HmiRxState_t;

static KeyId_t s_evt_queue[HMI_KEY_EVT_QUEUE_LEN];
static volatile uint8_t s_evt_head = 0U;
static volatile uint8_t s_evt_tail = 0U;
static volatile uint8_t s_evt_count = 0U;
static volatile uint32_t s_last_evt_tick[5] = {0U};
static uint8_t s_rx_byte;
static uint8_t s_cmd;
static uint8_t s_arg;
static HmiRxState_t s_rx_state;

static void PushEvent(KeyId_t id)
{
    if (s_evt_count >= HMI_KEY_EVT_QUEUE_LEN) return;
    s_evt_queue[s_evt_tail] = id;
    s_evt_tail = (uint8_t)((s_evt_tail + 1U) % HMI_KEY_EVT_QUEUE_LEN);
    s_evt_count++;
}

static KeyId_t FrameToKeyId(uint8_t cmd, uint8_t arg)
{
    if ((cmd == APP_HMI_CMD_CYCLES) && (arg == APP_HMI_ARG_1_CYCLE)) return KEY_1;
    if ((cmd == APP_HMI_CMD_CYCLES) && (arg == APP_HMI_ARG_3_CYCLES)) return KEY_2;
    if ((cmd == APP_HMI_CMD_FREEZE) && (arg == APP_HMI_ARG_TRIGGER)) return KEY_3;
    if ((cmd == APP_HMI_CMD_ZERO_CAL) && (arg == APP_HMI_ARG_TRIGGER)) return KEY_4;
    return KEY_NONE;
}

static void HandleFrame(uint8_t cmd, uint8_t arg)
{
    const KeyId_t id = FrameToKeyId(cmd, arg);
    if (id != KEY_NONE)
    {
        const uint32_t now = HAL_GetTick();
        const uint8_t idx = (uint8_t)id;
        if ((now - s_last_evt_tick[idx]) >= APP_HMI_KEY_MIN_INTERVAL_MS)
        {
            s_last_evt_tick[idx] = now;
            PushEvent(id);
        }
    }
}

static void ParseByte(uint8_t byte)
{
    switch (s_rx_state)
    {
        case RX_WAIT_HEAD0:
            if (byte == APP_HMI_FRAME_HEAD0) s_rx_state = RX_WAIT_HEAD1;
            break;
        case RX_WAIT_HEAD1:
            s_rx_state = (byte == APP_HMI_FRAME_HEAD1) ? RX_WAIT_CMD : RX_WAIT_HEAD0;
            break;
        case RX_WAIT_CMD:
            s_cmd = byte;
            s_rx_state = RX_WAIT_ARG;
            break;
        case RX_WAIT_ARG:
            s_arg = byte;
            s_rx_state = RX_WAIT_TAIL0;
            break;
        case RX_WAIT_TAIL0:
            s_rx_state = (byte == APP_HMI_FRAME_TAIL0) ? RX_WAIT_TAIL1 : RX_WAIT_HEAD0;
            break;
        case RX_WAIT_TAIL1:
            if (byte == APP_HMI_FRAME_TAIL1) HandleFrame(s_cmd, s_arg);
            s_rx_state = RX_WAIT_HEAD0;
            break;
        default:
            s_rx_state = RX_WAIT_HEAD0;
            break;
    }
}

KeyId_t HmiInput_GetEvent(void)
{
    KeyId_t id = KEY_NONE;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (s_evt_count != 0U)
    {
        id = s_evt_queue[s_evt_head];
        s_evt_head = (uint8_t)((s_evt_head + 1U) % HMI_KEY_EVT_QUEUE_LEN);
        s_evt_count--;
    }
    if (primask == 0U) __enable_irq();
    return id;
}

void HmiInput_Init(void)
{
    uint8_t i;
    s_evt_head = 0U;
    s_evt_tail = 0U;
    s_evt_count = 0U;
    s_rx_state = RX_WAIT_HEAD0;
    for (i = 0U; i < 5U; ++i) s_last_evt_tick[i] = 0U;
    (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U);
}

void HmiInput_Scan(void)
{
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        ParseByte(s_rx_byte);
        (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U);
    }
}
