#ifndef PWRCTL_ADC_H
#define PWRCTL_ADC_H

// DMA 采样缓冲长度 (采样点数, 四通道交错存放; 越大噪声越低, RAM 占用越大)
// 每通道平均窗口 = ADC_DMA_BUF_SIZE / 4 个采样
#define ADC_DMA_BUF_SIZE            256

// 软件低通滤波系数 (越小越平滑, 但响应越慢)
#define LOWPASS_ALPHA               0.1f

// ADC参数
#define ADC_VREF                    3.3f
#define ADC_RESOLUTION              4095.0f

// INA199A1 电流采样参数
#define INA199_GAIN                 50.0f
#define SHUNT_RESISTOR              0.001f

// 输出电压分压比 (47k+10k)/10k 标称 5.7, 实测校准为 5.67
#define OUTPUT_VOLTAGE_DIVIDER      5.67f

// 输入电压分压比
#define INPUT_VOLTAGE_DIVIDER       2.046f

// 功率级未打开判定阈值 (输出低于该值视为无功率, 电流归零)
#define POWER_OFF_VOLTAGE           0.5f

// NTC 分压参数
#define NTC_PULL_RESISTOR           10000.0f     // 下拉10k
#define NTC_VREF                    3.3f


void BSP_ADC_Init();
float BSP_ADC_GetVoltage(void);
float BSP_ADC_GetCurrent(void);
float BSP_ADC_GetInputVoltage(void);   // IN2 电源输入分压 (ADC 引脚电压, 分压比未知)
float BSP_ADC_GetTemperature(void);    // NTC 温度值

#endif //PWRCTL_ADC_H