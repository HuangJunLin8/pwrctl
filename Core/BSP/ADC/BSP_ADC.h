#ifndef PWRCTL_ADC_H
#define PWRCTL_ADC_H

// DMA 采样缓冲长度 (采样点数, 双通道交错存放; 越大噪声越低, RAM 占用越大)
// 每通道平均窗口 = ADC_DMA_BUF_SIZE / 2 个采样
#define ADC_DMA_BUF_SIZE    256

// 软件低通滤波系数 (越小越平滑, 但响应越慢)
#define LOWPASS_ALPHA       0.1f

// ADC参数
#define ADC_VREF            3.3f
#define ADC_RESOLUTION      4095.0f

// INA199A1 电流采样参数
#define INA199_GAIN         50.0f
#define SHUNT_RESISTOR      0.001f

// 输出电压分压比 (47k+10k)/10k 标称 5.7, 实测校准为 5.67
#define VOLTAGE_DIVIDER     5.67f

// 功率级未打开判定阈值 (输出低于该值视为无功率, 电流归零)
#define POWER_OFF_VOLTAGE   0.5f


void BSP_ADC_Init();
float BSP_ADC_GetVoltage(void);
float BSP_ADC_GetCurrent(void);

#endif //PWRCTL_ADC_H