#include "BSP_ADC.h"
#include "BSP_VoltageLoop.h"
#include "BSP_LightLoad.h"
#include "BSP_DutyLimitLearn.h"
#include "adc.h"
#include "main.h"

// DMA 连续采样缓冲
// 扫描序交错存放: [IN0电流, IN1电压, IN2输入分压, IN3未知分压, ...]
static uint16_t adc_dma_buf[ADC_DMA_BUF_SIZE];

// ADC采样结果 (四通道)
static uint16_t current_adc_average = 0;          // 输出电流采样平均值 (IN0)
static uint16_t voltage_adc_average = 0;          // 输出电压采样平均值 (IN1)
static uint16_t input_voltage_adc_average = 0;    // 输入分压采样平均值 (IN2)
static uint16_t temper_voltage_adc_average = 0;   // 温度分压采样平均值 (IN3)

// 输入电压
static float input_voltage = 0.0f;          // 输入电压
static float in_voltage_display = 0.0f;     // 输入电压滤波

// 输出电流
static float current_average = 0.0f;        // 输出电流
static float current_display = 0.0f;        // 输出电流滤波

// 输出电压
static float output_voltage = 0.0f;         // 输出电压
static float out_voltage_display = 0.0f;    // 输出电压滤波

// 输出上管温度
static float temper_voltage  = 0.0f;        // 测温电阻分压 ADC 引脚电压 (IN3)
static float temperature = 0.0f;            // 温度℃

uint8_t filter_init = 0;

// 扫描序列通道数 (IN0 电流 + IN1 电压 + IN2 输入分压 + IN3 未知分压)
#define ADC_NUM_CHANNELS   4



// -------------------------------- NTC 温度映射 --------------------------------
typedef struct
{
    float resistance;   // kΩ
    float temperature;  // ℃
} NTC_Table_t;


static const NTC_Table_t ntc_table[] =
{
    {10.000f, 25},
    {8.309f,  30},
    {7.727f,  32},
    {6.939f,  35},
    {5.313f,  40},
    {4.354f,  45},
    {3.588f,  50},
    {2.973f,  55},
    {2.476f,  60},
    {2.072f,  65},
    {1.742f,  70},
    {1.472f,  75},
    {1.249f,  80},
    {0.911f,  90},
    {0.675f, 100},
    {0.508f, 110},
    {0.388f, 120}
};


#define NTC_TABLE_SIZE (sizeof(ntc_table)/sizeof(ntc_table[0]))



// ADC电压转换NTC阻值
static float NTC_GetResistance(float voltage)
{
    float resistance;

    if(voltage <= 0.01f)
        return 999.0f;

    // NTC在上，10k下拉
    resistance = NTC_PULL_RESISTOR *
                 (NTC_VREF / voltage - 1.0f);

    return resistance / 1000.0f; // 转kΩ
}



// 电阻查温度（线性插值）
static float NTC_GetTemperature(float resistance)
{
    uint8_t i;


    // 太冷
    if(resistance >= ntc_table[0].resistance)
        return ntc_table[0].temperature;


    // 太热
    if(resistance <= ntc_table[NTC_TABLE_SIZE-1].resistance)
        return ntc_table[NTC_TABLE_SIZE-1].temperature;


    for(i = 0; i < NTC_TABLE_SIZE-1; i++)
    {
        float r1 = ntc_table[i].resistance;
        float r2 = ntc_table[i+1].resistance;


        if(resistance <= r1 && resistance >= r2)
        {
            float t1 = ntc_table[i].temperature;
            float t2 = ntc_table[i+1].temperature;


            return t1 +
                   (r1 - resistance) *
                   (t2 - t1) /
                   (r1 - r2);
        }
    }


    return 0;
}



// -------------------------------- 数据处理 --------------------------------


/**
 * 电流/电压一阶低通滤波 (alpha = LOWPASS_ALPHA)
 *
 * 首帧直接使用采样值, 之后:
 *   显示值 = 显示值 * (1-alpha) + 本次采样 * alpha
 *
 * 功率级未打开时:
 *   输出电压、电流归零
 *   输入电压保持显示
 */
static void LowPass_Filter(void)
{
    const float alpha = LOWPASS_ALPHA;

    // 功率级未打开:
    // 输出≈0V, 电流采样引脚悬空读到乱值
    // 输入电压仍然有效, 不清零
    if(output_voltage < POWER_OFF_VOLTAGE)
    {
        // 输入电压独立滤波
        in_voltage_display =
            in_voltage_display * (1.0f - alpha)
            + input_voltage * alpha;

        // 输出电压和电流清零
        current_display = 0.0f;
        out_voltage_display = 0.0f;

        // 复位输出相关滤波状态
        filter_init = 0;
        return;
    }


    if(!filter_init)
    {
        current_display = current_average;
        out_voltage_display = output_voltage;
        in_voltage_display = input_voltage;

        filter_init = 1;
    }
    else
    {
        // 输入电压滤波
        in_voltage_display =
            in_voltage_display * (1.0f - alpha)
            + input_voltage * alpha;

        // 输出电流滤波
        current_display =
            current_display * (1.0f - alpha)
            + current_average * alpha;

        // 输出电压滤波
        out_voltage_display =
            out_voltage_display * (1.0f - alpha)
            + output_voltage * alpha;

    }
}


/**
 * 解析 DMA 缓冲并更新采样值 (在 DMA 中断里调用)
 *
 * 缓冲按扫描序交错存放 [IN0电流, IN1电压, ...]:
 *   偶数下标 -> 电流, 奇数下标 -> 电压
 * 对整段缓冲求平均 (每通道约 ADC_DMA_BUF_SIZE/2 个采样), 再换算成物理量并低通滤波。
 */
static void ADC_ProcessDmaBuffer(void)
{
    uint32_t current_sum = 0;
    uint32_t voltage_sum = 0;
    uint32_t input_sum = 0;
    uint32_t temper_sum = 0;
    uint16_t i;

    for(i = 0; i < ADC_DMA_BUF_SIZE; i += ADC_NUM_CHANNELS)
    {
        current_sum += adc_dma_buf[i];       // IN0 电流
        voltage_sum += adc_dma_buf[i + 1];   // IN1 输出电压
        input_sum   += adc_dma_buf[i + 2];   // IN2 输入分压
        temper_sum  += adc_dma_buf[i + 3];   // IN3 温度分压
    }

    current_adc_average = (uint16_t)(current_sum / (ADC_DMA_BUF_SIZE / ADC_NUM_CHANNELS));
    voltage_adc_average = (uint16_t)(voltage_sum / (ADC_DMA_BUF_SIZE / ADC_NUM_CHANNELS));
    input_voltage_adc_average = (uint16_t)(input_sum / (ADC_DMA_BUF_SIZE / ADC_NUM_CHANNELS));
    temper_voltage_adc_average  = (uint16_t)(temper_sum / (ADC_DMA_BUF_SIZE / ADC_NUM_CHANNELS));

    // 输出电流: Vadc -> I = Vadc / (增益 * 分流电阻)
    current_average = (current_adc_average * ADC_VREF / ADC_RESOLUTION) / (INA199_GAIN * SHUNT_RESISTOR);

    // 输出电压: Vadc -> Vout = Vadc * 分压比
    output_voltage = voltage_adc_average * ADC_VREF / ADC_RESOLUTION * OUTPUT_VOLTAGE_DIVIDER;

    // 输入电压
    input_voltage = input_voltage_adc_average * ADC_VREF / ADC_RESOLUTION * INPUT_VOLTAGE_DIVIDER;

    // NTC 温度
    temper_voltage  = temper_voltage_adc_average * ADC_VREF / ADC_RESOLUTION;
    float ntc_resistance;
    ntc_resistance = NTC_GetResistance(temper_voltage);
    temperature = NTC_GetTemperature(ntc_resistance);


    LowPass_Filter();

    // 轻载状态判断 + PWM 门控; 空闲时冻结环路 (保持积分状态, 停止开关)
    BSP_LightLoad_Update(output_voltage, current_average);
    if(BSP_LightLoad_IsPwmActive())
    {
        // 电压/电流环 (用帧平均输出/电流, 不经显示低通, 避免环路延迟)
        BSP_VoltageLoop_Update(output_voltage, current_average);

        // 动态 duty 上限学习 (内部按 500ms 步进; 空闲期暂停, 避免误判功率回落)
        BSP_DutyLimitLearn_Update(output_voltage, current_average, BSP_VoltageLoop_GetDuty());
    }
}


// -------------------------------- DMA 回调 --------------------------------


/**
 * DMA 满缓冲传输完成回调 (HAL 弱函数改写)
 *
 * 在 DMA 中断里执行, 与 OLED 显示完全解耦:
 * ADC 持续采样 -> DMA 循环搬运 -> 这里每约 2.3ms 更新一次滤波值。
 */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc_arg)
{
    (void)hadc_arg;
    ADC_ProcessDmaBuffer();
}


/**
 * DMA 半缓冲传输完成回调 (HAL 弱函数改写)
 */
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc_arg)
{
    (void)hadc_arg;
    ADC_ProcessDmaBuffer();
}


// -------------------------------- 封装和外部接口 --------------------------------

/**
 *  ADC初始化：校准 + 启动 DMA 连续采样
 */
void BSP_ADC_Init(void)
{
    // ADC校准
    HAL_ADCEx_Calibration_Start(&hadc);

    // 启动连续转换 + DMA 循环搬运
    // 每通道约 ADC_DMA_BUF_SIZE/2 个采样的滑动平均窗口
    HAL_ADC_Start_DMA(&hadc, (uint32_t*)adc_dma_buf, ADC_DMA_BUF_SIZE);
}

/**
 *  获取滤波后输入电压值
 */
float BSP_ADC_GetInputVoltage(void)
{
    return in_voltage_display;
}


/**
 *  获取滤波后输出电压值
 */
float BSP_ADC_GetVoltage(void)
{
    return out_voltage_display;
}


/**
 *  获取滤波后输出电流值
 */
float BSP_ADC_GetCurrent(void)
{
    return current_display;
}


/**
 *  获取 NTC 温度值
 */
float BSP_ADC_GetTemperature(void)
{
    return temperature;
}