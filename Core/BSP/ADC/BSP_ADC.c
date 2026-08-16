#include "BSP_ADC.h"
#include "adc.h"
#include "main.h"



// ADC采样结果 (双通道)
static uint16_t current_adc_average = 0;    // ADC_IN0 电流采样平均值
static uint16_t voltage_adc_average = 0;    // ADC_IN1 电压采样平均值


// 电流
static float current_average = 0.0f;        // 平均电流
static float current_display = 0.0f;        // 滤波后显示电流


// 电压
static float output_voltage = 0.0f;         // 输出电压
static float voltage_display = 0.0f;        // 滤波后显示电压


uint8_t filter_init = 0;



// -------------------------------- 采样和数据处理 --------------------------------


/**
 * 双通道 ADC 采样 (Scan 连续转换)
 *
 * 扫描顺序: Rank1 = ADC_IN0 (电流), Rank2 = ADC_IN1 (电压)
 * 每次进入先 Stop + Start 重新锁定序列起点, 保证第一个读的是 IN0。
 * 每通道采样 ADC_SAMPLE_COUNT 次取平均。
 */
static void ADC_Sample(void)
{
    uint32_t current_sum = 0;
    uint32_t voltage_sum = 0;
    float adc_voltage;
    float voltage_adc;
    uint16_t i;

    // 重新启动 ADC, 使扫描序列从 Rank1 (ADC_IN0) 开始
    HAL_ADC_Stop(&hadc);
    __HAL_ADC_CLEAR_FLAG(&hadc, ADC_FLAG_EOC | ADC_FLAG_EOS);
    HAL_ADC_Start(&hadc);

    for(i = 0; i < ADC_SAMPLE_COUNT; i++)
    {
        // Rank1: ADC_IN0 电流
        if(HAL_ADC_PollForConversion(&hadc,100)==HAL_OK)
        {
            current_sum += HAL_ADC_GetValue(&hadc);
        }

        // Rank2: ADC_IN1 电压
        if(HAL_ADC_PollForConversion(&hadc,100)==HAL_OK)
        {
            voltage_sum += HAL_ADC_GetValue(&hadc);
        }
    }

    current_adc_average = (uint16_t)(current_sum / ADC_SAMPLE_COUNT);
    voltage_adc_average = (uint16_t)(voltage_sum / ADC_SAMPLE_COUNT);

    // 电流: Vadc -> I = Vadc / (增益 * 分流电阻)
    adc_voltage = current_adc_average * ADC_VREF / ADC_RESOLUTION;
    current_average = adc_voltage / (INA199_GAIN * SHUNT_RESISTOR);

    // 电压: Vadc -> Vout = Vadc * 分压比
    voltage_adc = voltage_adc_average * ADC_VREF / ADC_RESOLUTION;
    output_voltage = voltage_adc * VOLTAGE_DIVIDER;
}






/**
 * 电流/电压一阶低通滤波 (alpha = LOWPASS_ALPHA)
 *
 * 首帧直接使用采样值, 之后:
 *   显示值 = 显示值 * (1-alpha) + 本次采样 * alpha
 *
 * 功率级未打开时 (输出≈0V) 电流采样引脚悬空读到乱值, 强制归零。
 */
static void LowPass_Filter(void)
{
    const float alpha = LOWPASS_ALPHA;

    // 功率级未打开: 输出≈0V, 电流通道悬空, 直接归零并复位滤波状态
    if(output_voltage < POWER_OFF_VOLTAGE)
    {
        current_display = 0.0f;
        voltage_display = 0.0f;
        filter_init = 0;
        return;
    }

    if(!filter_init)
    {
        current_display = current_average;
        voltage_display = output_voltage;
        filter_init = 1;
    }
    else
    {
        current_display =
            current_display * (1.0f-alpha)
            + current_average * alpha;

        voltage_display =
            voltage_display * (1.0f-alpha)
            + output_voltage * alpha;
    }
}




// -------------------------------- 封装和外部接口 --------------------------------

/**
 *  ADC初始化： 校准 + 启动
 */
void BSP_ADC_Init() {
    // ADC校准
    HAL_ADCEx_Calibration_Start(&hadc);

    // 启动ADC连续转换
    HAL_ADC_Start(&hadc);
}


/**
 *  ADC采样更新
 */
void BSP_ADC_Update(void)
{
    ADC_Sample();
    LowPass_Filter();
}


/**
 *  获取滤波后电压值
 */
float BSP_ADC_GetVoltage(void)
{
    return voltage_display;
}


/**
 *  获取滤波后电流值
 */
float BSP_ADC_GetCurrent(void)
{
    return current_display;
}