# 2026 TI 杯陕西省赛 G 题 · 周期信号测量分析装置

本工程使用 STM32H743VGT6 对周期信号采样，测量 10–500 kHz 范围内的单频和复合信号，在淘晶驰串口屏上显示波形、频谱、峰峰值和有效值。模拟链由输入缓冲、四阶前置低通、8 倍放大、八阶后置低通和直流偏置组成。

## 工程入口

| 内容 | 位置 |
| --- | --- |
| G 题主固件 | [Keil 工程](G_Device_Project_MC/软件/G_Device_Project/MDK-ARM/G_Device_Project.uvprojx) · [STM32CubeMX 配置](G_Device_Project_MC/软件/G_Device_Project/G_Device_Project.ioc) |
| 串口屏 | [G 题 HMI](G_Device_Project_MC/软件/8_1省赛%281%29/8_1省赛.HMI) |
| 硬件与设计过程 | [电路图与实测图片](G_Device_Project_MC/电路图/) · [设计报告](G_Device_Project_MC/2026电赛G题_设计报告.docx) |
| 赛题与参赛资料 | [G 题题面](2026电赛省赛资料包/G题_周期信号测量分析装置.pdf) · [参赛资料](2026电赛省赛资料包/) |
| 参考资料 | [H743 通用测量与扫频模板](H743_Instrument_Template/) · [独立串口屏素材](TJC/) · [往年题与移相器工程](往年题/) |

维护主线为 `G_Device_Project_MC`。早期的 `v2.1_Nonblocking_Sweep_OK(1).zip` 是 `H743_Instrument_Template` 和赛题资料的快照，模板源码保留在独立目录中。

## 编译与接线

1. 用 Keil MDK 打开上表的主工程，选择 `G_Device_Project` 目标。工程配置使用 ARM Compiler 5.06 和 STM32H7xx Device Family Pack，工程记录的 Pack 版本为 4.1.3。
2. 执行 **Rebuild All**。工程使用 [G_Device_Project_AXI.sct](G_Device_Project_MC/软件/G_Device_Project/MDK-ARM/G_Device_Project_AXI.sct) 布局 Flash 和 AXI SRAM。构建后可在 `MDK-ARM/G_Device_Project/` 查看 HEX 和 MAP，确认 DMA 缓冲区 `g_adc_dma_buf` 位于 `0x24000000–0x2407FFFF`。
3. 模拟前端接 **PA0 / ADC1_INP16**。串口屏使用 **USART2（PA2/PA3，921600，8N1）**，调试日志使用 **USART1（115200，8N1）**。触摸屏命令和引脚设置见 [app_config.h](G_Device_Project_MC/软件/G_Device_Project/Core/Inc/app_config.h) 与 [usart.c](G_Device_Project_MC/软件/G_Device_Project/Core/Src/usart.c)。

## 固件参数与验证

- 当前源码默认由 TIM3 以 **1.6 MS/s** 触发 ADC，DMA 每帧采集 **8192 点**，FFT 频点间隔为 **195.3125 Hz**。报告中的 2.0 MS/s、4096 点对应另一组采样参数。复现时以当前 `app_config.h` 为准。
- 软件用 FFT 定位谱峰，再用频率精修和联合正弦拟合估计基波及谐波，重构波形并计算峰峰值和有效值。幅值折算使用固件中记录的模拟链增益。换板后需核实实际采样率、ADC 参考电压、增益和抗混叠滤波效果。
- 主机侧测试覆盖单频、谐波组合、频带边界和干扰场景。可在装有 GCC 和 Make 的环境中运行 [tests/host](G_Device_Project_MC/软件/G_Device_Project/tests/host/) 下的 `make run`。主机测试验证测量算法，板上精度和实际干扰抑制需通过实物复测。
