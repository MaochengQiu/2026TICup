#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

/* =========================================================
 * 双独立 ADC 采样配置
 * ========================================================= */

/*
 * TIM2:
 * 240 MHz / (239 + 1) / (9 + 1)
 * = 100 kS/s
 */
#define APP_ADC_SAMPLE_RATE_HZ          (100000UL)

/*
 * 每个DMA半缓冲区1024点。
 * 完整DMA缓冲区包含A、B两个半区。
 */
#define APP_ADC_BLOCK_SAMPLES           (1024UL)

#define APP_ADC_DMA_TOTAL_SAMPLES       \
    (2UL * APP_ADC_BLOCK_SAMPLES)

/*
 * 每个ADC DMA缓冲：
 * 2048 × 2 Byte = 4096 Byte
 *
 * 两块缓冲放在D2 SRAM。
 */
#define APP_ADC1_DMA_BUFFER_ADDRESS     (0x30000000UL)
#define APP_ADC2_DMA_BUFFER_ADDRESS     (0x30001000UL)
/*
 * DAC DMA波表固定放在D2 SRAM。
 *
 * ADC1占用：
 * 0x30000000～0x30000FFF
 *
 * ADC2占用：
 * 0x30001000～0x30001FFF
 *
 * DAC从0x30002000开始。
 */
#define APP_DAC_DMA_BUFFER_ADDRESS      (0x30002000UL)

#define APP_ADC_DMA_BUFFER_BYTES        \
    (APP_ADC_DMA_TOTAL_SAMPLES * sizeof(uint16_t))

/*
 * 1024 / 100000 = 10.24 ms
 */
#define APP_ADC_BLOCK_TIME_US           \
    ((APP_ADC_BLOCK_SAMPLES * 1000000UL) / \
     APP_ADC_SAMPLE_RATE_HZ)

/*
 * 同一个半区再次被DMA覆盖的时间：
 * 2 × 10.24 ms = 20.48 ms
 */
#define APP_ADC_OVERWRITE_TIME_US       \
    (2UL * APP_ADC_BLOCK_TIME_US)

/* Cortex-M7 D-Cache Line大小 */
#define APP_CACHE_LINE_BYTES            (32UL)

/* =========================================================
 * 数据块队列
 * ========================================================= */

#define APP_ADC_PAIR_QUEUE_DEPTH        (4UL)

/* =========================================================
 * ADC数据质量阈值
 * ========================================================= */

#define APP_ADC_CLIP_LOW_CODE           (64U)
#define APP_ADC_CLIP_HIGH_CODE          (65471U)

/*
 * 峰峰值小于100码，暂时判断为信号过小。
 */
#define APP_ADC_TOO_SMALL_PP_CODE       (100U)

/* =========================================================
 * 算法默认配置
 * ========================================================= */

#define APP_FFT_SIZE                    (1024UL)
#define APP_WAVEFORM_CYCLE_POINTS       (256UL)
#define APP_MAX_HARMONIC_ORDER          (20UL)

/* =========================================================
 * UI和输出刷新周期
 * ========================================================= */

#define APP_PARAMETER_REFRESH_MS        (200UL)
#define APP_WAVEFORM_REFRESH_MS         (100UL)

/* =========================================================
 * 频率测量配置
 * ========================================================= */

/*
 * 峰峰值低于400码时，不尝试计算频率。
 *
 * 400码在3.3 V参考下约为20 mVpp。
 */
#define APP_FREQ_MIN_PP_CODE                (400U)

/*
 * 交流RMS低于200码时，认为没有足够的周期信号。
 *
 * 约对应10 mVrms，可避免把直流节点上的偶发尖峰
 * 错误识别成周期信号。
 */
#define APP_FREQ_MIN_AC_RMS_CODE            (200.0f)

/*
 * 施密特检测阈值：
 *
 * high = mean + Vpp × ratio
 * low  = mean - Vpp × ratio
 */
#define APP_FREQ_HYSTERESIS_RATIO           (0.10f)

/*
 * 阈值距离中心至少64码，避免在中心附近被噪声反复触发。
 */
#define APP_FREQ_MIN_HYSTERESIS_CODE        (64.0f)

/*
 * 一个周期至少需要4个采样点。
 *
 * 100 kS/s下对应最高约25 kHz。
 * 第一版实际建议不超过20 kHz。
 */
#define APP_FREQ_MIN_PERIOD_SAMPLES         (4.0f)

/*
 * 至少需要3个上升沿，即至少得到2个周期。
 */
#define APP_FREQ_MIN_CROSSINGS              (3U)

/*
 * 最多记录64个交点。
 */
#define APP_FREQ_MAX_CROSSINGS              (64U)

/*
 * 周期最大值和最小值的差，不能超过平均周期的8%。
 */
#define APP_FREQ_MAX_PERIOD_SPREAD_RATIO    (0.08f)


/* =========================================================
 * 跨块低频测量
 * ========================================================= */

/*
 * 每10个100 kS/s原始采样点求一次平均：
 *
 * 100000 / 10 = 10000 S/s
 */
#define APP_LOW_FREQ_DECIMATION_FACTOR     (10U)

#define APP_LOW_FREQ_SAMPLE_RATE_HZ         \
    (APP_ADC_SAMPLE_RATE_HZ /               \
     APP_LOW_FREQ_DECIMATION_FACTOR)

/*
 * 低频观察窗口：
 *
 * 4096 / 10000 = 0.4096 s
 *
 * 10 Hz时约有4.096个周期；
 * 50 Hz时约有20.48个周期；
 * 100 Hz时约有40.96个周期。
 */
#define APP_LOW_FREQ_WINDOW_SAMPLES        (4096U)

/*
 * 高低频算法切换点。
 *
 * 300 Hz及以下：
 * 优先考虑4096点跨块低频结果。
 *
 * 300 Hz以上：
 * 使用原来的1024点高速单块结果。
 *
 * 500 Hz高速算法已经测量稳定，因此不需要使用低频算法。
 */
#define APP_LOW_FREQ_SELECT_MAX_HZ         (300.0f)

/*
 * 低频窗口允许的最大周期离散度。
 *
 * 高频单块算法继续使用原来的8%；
 * 只有10 kS/s低频跨块算法使用20%。
 *
 * 这里的20%不是频率允许误差，
 * 而是窗口内“最长周期与最短周期”的差异门限。
 */
#define APP_LOW_FREQ_MAX_PERIOD_SPREAD_RATIO  (0.20f)

/*
 * 低频窗口最低质量要求。
 *
 * 低频质量将按照20%的离散度门限重新计算。
 * quality不低于20%才允许更新保存结果。
 */
#define APP_LOW_FREQ_MIN_ACCEPT_QUALITY       (0.20f)

/*
 * 连续坏窗口数量上限。
 *
 * 一个或两个偶发坏窗口出现时，继续保留上一次好结果。
 * 连续三个窗口都不合格，才清除低频有效结果。
 */
#define APP_LOW_FREQ_BAD_WINDOW_LIMIT      (3U)


/* =========================================================
 * 周期同步与占空比测量
 * ========================================================= */

/*
 * 最多保存的上升沿和下降沿数量。
 *
 * 20 kHz、100 kS/s时一个1024点块包含约204个周期，
 * 第一版只使用前64个边沿，已经足够稳定测量。
 */
#define APP_CYCLE_MAX_EDGES                    (64U)

/*
 * 至少需要两个完整周期。
 *
 * 一个完整周期必须包含：
 * 上升沿 -> 下降沿 -> 下一上升沿。
 */
#define APP_CYCLE_MIN_COMPLETE_CYCLES          (2U)

/*
 * 周期最长值与最短值之差，
 * 不得超过平均周期的10%。
 */
#define APP_CYCLE_MAX_PERIOD_SPREAD_RATIO      (0.10f)

/*
 * 不同完整周期的占空比最大差异。
 *
 * 例如各周期占空比分别为49%、50%、51%，
 * spread为2个百分点。
 */
#define APP_CYCLE_MAX_DUTY_SPREAD_PERCENT      (8.0f)

/* =========================================================
 * 双通道增益与相位测量
 * ========================================================= */

/*
 * 两路频率最大允许相对差异。
 *
 * 例如1 kHz时允许相差约10 Hz。
 */
#define APP_PHASE_MAX_FREQ_DIFFERENCE_RATIO    (0.01f)

/*
 * 低频时至少允许1 Hz频率差。
 */
#define APP_PHASE_MIN_FREQ_DIFFERENCE_HZ       (1.0f)

/*
 * 双通道增益相位结果的最低质量。
 */
#define APP_PHASE_MIN_QUALITY                  (0.70f)

/* =========================================================
 * 内部DAC波形发生器
 * ========================================================= */

/*
 * 一个正弦周期包含100个DAC采样点。
 */
#define APP_DAC_TABLE_SAMPLES              (100U)

/*
 * 第一版频率范围。
 *
 * 100点波表、10kHz输出时，
 * DAC更新率为1MHz。
 */
#define APP_DAC_MIN_FREQUENCY_HZ            (1.0f)
#define APP_DAC_MAX_FREQUENCY_HZ            (10000.0f)

/*
 * 开机默认输出：
 *
 * 1kHz正弦波
 * 1.0Vpp
 * 1.65V直流偏置
 */
#define APP_DAC_DEFAULT_FREQUENCY_HZ        (1000.0f)
#define APP_DAC_DEFAULT_AMPLITUDE_VPP       (1.0f)
#define APP_DAC_DEFAULT_OFFSET_V            (1.65f)

/* =========================================================
 * FFT分析
 * ========================================================= */

/*
 * APP_FFT_SIZE 已经在文件前面定义为1024，
 * 此处不要再次定义。
 */
#define APP_FFT_SPECTRUM_BINS           \
    (APP_FFT_SIZE / 2U + 1U)

/*
 * 每隔2个ADC数据块执行一次FFT。
 */
#define APP_FFT_BLOCK_DIVIDER           (2U)

/*
 * 忽略直流频点，从bin 1开始搜索。
 */
#define APP_FFT_SEARCH_START_BIN        (1U)

/*
 * FFT峰值小于5mV时认为信号过小。
 */
#define APP_FFT_MIN_PEAK_AMPLITUDE_V    (0.005f)

/*
 * FFT初始频率附近的精修步长：
 *
 * step = bin_width / 32
 *
 * 当前约为：
 * 97.65625 / 32 = 3.0518 Hz
 */
#define APP_FFT_REFINE_STEP_DIVIDER         (32.0f)

/* =========================================================
 * 谐波和THD分析
 * ========================================================= */

/*
 * 第一版分析基波到第10次谐波。
 *
 * 数组下标直接对应谐波次数：
 * harmonic[1]为基波，
 * harmonic[10]为第10次谐波。
 */
#define APP_HARMONIC_MAX_ORDER                 (10U)

/*
 * 基波RMS低于5mV时，
 * 不输出THD，防止除以过小数值。
 */
#define APP_HARMONIC_MIN_FUNDAMENTAL_RMS_V     (0.005f)

/* =========================================================
 * 波形分类稳定跟踪
 * ========================================================= */

/*
 * 保存最近5次分类结果。
 */
#define APP_WAVEFORM_TRACKER_WINDOW_SIZE       (5U)

/*
 * 初次从UNKNOWN进入某种波形：
 * 最近5次中至少出现3次。
 */
#define APP_WAVEFORM_TRACKER_ENTER_VOTES       (3U)

/*
 * 从一种已确定波形切换到另一种波形：
 * 最近5次中至少出现4次。
 */
#define APP_WAVEFORM_TRACKER_SWITCH_VOTES      (4U)

/*
 * 连续无效、低置信度或UNKNOWN累计到4票时，
 * 稳定结果退回UNKNOWN。
 */
#define APP_WAVEFORM_TRACKER_UNKNOWN_VOTES     (4U)

/*
 * 原始分类置信度低于60%时，
 * 本次结果按UNKNOWN处理。
 */
#define APP_WAVEFORM_TRACKER_MIN_CONFIDENCE    (0.60f)

/* =========================================================
 * 块级FLL频率跟踪
 * ========================================================= */

/*
 * 第一版FLL只接高速单块测频结果。
 *
 * 10～300Hz继续使用现有low_frequency模块。
 */
#define APP_FLL_MIN_FREQUENCY_HZ            (300.0f)
#define APP_FLL_MAX_FREQUENCY_HZ            (20000.0f)

/*
 * 测频结果质量低于60%时，
 * 本次测量不进入FLL。
 */
#define APP_FLL_MIN_MEASUREMENT_QUALITY      (0.60f)

/*
 * 未锁定时快速捕获；
 * 已锁定时降低带宽，减小显示抖动。
 */
#define APP_FLL_ACQUIRE_ALPHA                (0.65f)
#define APP_FLL_TRACK_ALPHA                  (0.20f)

/*
 * 频率变化率的低通系数。
 */
#define APP_FLL_RATE_ALPHA                   (0.10f)

/*
 * 锁定误差门限：
 *
 * max(绝对门限，相对门限×测量频率)
 */
#define APP_FLL_LOCK_ABS_ERROR_HZ            (1.0f)
#define APP_FLL_LOCK_REL_ERROR               (0.001f)

/*
 * 已锁定状态下，误差超过该范围立即重新捕获。
 */
#define APP_FLL_UNLOCK_ABS_ERROR_HZ          (5.0f)
#define APP_FLL_UNLOCK_REL_ERROR             (0.01f)

/*
 * 连续5次满足锁定误差要求才置locked。
 */
#define APP_FLL_LOCK_COUNT                   (5U)

/*
 * 连续3次没有可用测频结果后失锁。
 */
#define APP_FLL_INVALID_LIMIT                (3U)

/*
 * 更新时间间隔超过100ms时，
 * 认为时间链中断并重新初始化跟踪。
 */
#define APP_FLL_MAX_UPDATE_INTERVAL_US       (100000UL)

/*
 * 仅用于限制异常变化率输出。
 */
#define APP_FLL_MAX_RATE_HZ_PER_S            (50000.0f)

/* =========================================================
 * Digital PLL
 * ========================================================= */

#define APP_DPLL_MIN_FREQUENCY_HZ            (300.0f)
#define APP_DPLL_MAX_FREQUENCY_HZ            (20000.0f)

/*
 * 输入交流RMS过小时，不运行PLL。
 */
#define APP_DPLL_MIN_INPUT_RMS_V              (0.010f)

/*
 * 二阶PLL环路参数。
 *
 * 20Hz带宽适合当前100kS/s、低频信号测试。
 */
#define APP_DPLL_LOOP_BANDWIDTH_HZ            (20.0f)
#define APP_DPLL_DAMPING                      (0.707f)

/*
 * PLL相对于FLL参考频率的最大修正量。
 */
#define APP_DPLL_MAX_CORRECTION_HZ            (100.0f)

/*
 * FLL参考频率发生较大变化时，
 * PLL重新进入捕获状态。
 */
#define APP_DPLL_REFERENCE_JUMP_HZ            (50.0f)

/*
 * 锁定和失锁门限。
 */
#define APP_DPLL_LOCK_PHASE_ERROR_DEG         (6.0f)
#define APP_DPLL_UNLOCK_PHASE_ERROR_DEG       (25.0f)

#define APP_DPLL_LOCK_FREQUENCY_ERROR_HZ      (2.0f)
#define APP_DPLL_UNLOCK_FREQUENCY_ERROR_HZ    (15.0f)

/*
 * 连续5个块满足条件后锁定。
 * 连续3个无效块后失效。
 */
#define APP_DPLL_LOCK_COUNT                   (5U)
#define APP_DPLL_INVALID_LIMIT                (3U)

/* =========================================================
 * Goertzel target-frequency detector
 * ========================================================= */

/*
 * First verification targets:
 *
 * target 1: 1 kHz
 * target 2: 2 kHz
 */
#define APP_GOERTZEL_TARGET_1_HZ               (1000.0f)
#define APP_GOERTZEL_TARGET_2_HZ               (2000.0f)

/*
 * Input AC RMS below 5 mV is considered too small.
 */
#define APP_GOERTZEL_MIN_INPUT_RMS_V           (0.005f)

/*
 * Target component detection thresholds.
 *
 * Both amplitude and energy ratio must pass.
 */
#define APP_GOERTZEL_MIN_TARGET_RMS_V          (0.005f)
#define APP_GOERTZEL_MIN_ENERGY_PERCENT        (1.0f)

/* =========================================================
 * Basic power measurement
 * ========================================================= */

/*
 * ADC零点电压。
 *
 * 当前两路输入都偏置到1.65V。
 */
#define APP_POWER_VOLTAGE_ADC_ZERO_V             (1.650f)
#define APP_POWER_CURRENT_ADC_ZERO_V             (1.650f)

/*
 * 第一轮低压算法验收使用软件模拟标定：
 *
 * ADC1输入变化1V，视为被测电压变化1V；
 * ADC2输入变化1V，视为被测电流变化1A。
 *
 * 以后连接真实电压/电流传感器时，
 * 只修改这两个系数。
 */
#define APP_POWER_VOLTAGE_GAIN_V_PER_ADC_V        (1.0f)
#define APP_POWER_CURRENT_GAIN_A_PER_ADC_V        (1.0f)

/*
 * 有效信号最低RMS。
 */
#define APP_POWER_MIN_VOLTAGE_RMS_V               (0.005f)
#define APP_POWER_MIN_CURRENT_RMS_A               (0.005f)

/*
 * ADC码距离上下电源轨小于该值时，
 * 判断为可能削顶。
 */
#define APP_POWER_ADC_CLIP_MARGIN_CODES           (64U)


/* =========================================================
 * Non-blocking frequency sweep
 * ========================================================= */

/*
 * Wait after every DAC frequency change.
 */
#define APP_SWEEP_SETTLE_TIME_US                (250000UL)

/*
 * Maximum acquisition time for one attempt.
 */
#define APP_SWEEP_ACQUIRE_TIMEOUT_US            (500000UL)

/*
 * Average four valid phase/gain blocks
 * for every frequency point.
 */
#define APP_SWEEP_VALID_BLOCKS_PER_POINT        (4U)

/*
 * Retry a failed point at most twice.
 */
#define APP_SWEEP_MAX_RETRIES                   (2U)

/*
 * Minimum accepted PhaseGain quality.
 */
#define APP_SWEEP_MIN_QUALITY                   (0.80f)

/*
 * Measured channel frequency must be close
 * to the actual DAC frequency.
 */
#define APP_SWEEP_MAX_FREQ_ERROR_RATIO          (0.02f)
#define APP_SWEEP_MIN_FREQ_ERROR_HZ             (5.0f)

#endif
