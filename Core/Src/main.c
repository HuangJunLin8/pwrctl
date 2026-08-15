/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "i2c.h"
#include "tim.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "SSD1315.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

// ADC采样次数 (越大每帧噪声越低, 功率小数越稳)
#define ADC_SAMPLE_COUNT    128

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
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

// ADC采样结果 (双通道)
uint16_t current_adc_average = 0;    // ADC_IN0 电流采样平均值
uint16_t voltage_adc_average = 0;    // ADC_IN1 电压采样平均值

// 电流
float current_average = 0.0f;        // 平均电流
float current_display = 0.0f;        // 滤波后显示电流

// 电压
float output_voltage = 0.0f;         // 输出电压
float voltage_display = 0.0f;        // 滤波后显示电压

uint8_t filter_init = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */


/**
 * xx.x 格式数值转换 (1 位小数, 整数转换, 不用浮点 sprintf)
 *
 * 显示规则:
 *   - ≥10      → "xx.x" (如 25.3)
 *   - 0< 值 <10 → "x.x"  (如 5.3, 十位留空由调用方右移占位)
 *   - 全零      → "0.0"
 *   - 负值      → "0.0" (防溢出)
 *
 * @param value  待转换值
 * @param out    输出缓冲 (≥6 字节)
 * @return 0.1 分辨率整数值 (0..999, 供右移判断)
 */
static uint16_t value_to_str(float value,char *out)
{
  uint16_t x10;

  if(value < 0.0f)
    value = 0.0f;

  x10 = (uint16_t)(value * 10.0f + 0.5f);    // 四舍五入到 0.1
  if(x10 >= 1000)
    x10 = 999;                               // 布局上限 99.9

  if(x10 == 0)
  {
    // 全零 "0.0"
    out[0] = '0';
    out[1] = '.';
    out[2] = '0';
    out[3] = '\0';
  }
  else if(x10 >= 100)
  {
    out[0] = '0' + (x10 / 100) % 10;         // 十位
    out[1] = '0' + (x10 / 10) % 10;          // 个位
    out[2] = '.';
    out[3] = '0' + x10 % 10;                 // 十分位
    out[4] = '\0';
  }
  else
  {
    out[0] = '0' + (x10 / 10) % 10;          // 个位
    out[1] = '.';
    out[2] = '0' + x10 % 10;                 // 十分位
    out[3] = '\0';
  }

  return x10;
}

/**
 * 在 (x,y) 绘制 xx.x 数值, 十位缺位时右对齐
 *
 * 只有个位 (0 < 值 < 10) 时整体右移一个数字位宽, 相当于十位留空;
 * 全零 "0.0" 不右移, 直接显示。
 */
static void DrawValue(uint8_t x,uint8_t y,float value)
{
  char buf[8];
  uint16_t x10;
  uint8_t shift;

  x10 = value_to_str(value,buf);

  // 十位缺位: 0 < 值 < 10 (x10 在 1..99)
  shift = 0;
  if(x10 >= 1 && x10 <= 99)
    shift = OLED_GetStrWidth("0");           // 一个数字位宽

  OLED_DrawASCII((uint8_t)(x + shift), y, buf);
}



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
 */
static void LowPass_Filter(void)
{
  const float alpha = LOWPASS_ALPHA;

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

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */
  HAL_RCC_DeInit();
  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC_Init();
  MX_TIM3_Init();
  MX_TIM16_Init();
  MX_TIM17_Init();
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
  TIM17_Delay_Init();
  OLED_Init();

  // ADC校准
  HAL_ADCEx_Calibration_Start(&hadc);

  // 启动ADC连续转换
  HAL_ADC_Start(&hadc);

  // 计数器清0
  __HAL_TIM_SET_COUNTER(&htim3,0);
  __HAL_TIM_SET_COUNTER(&htim16,0);

  // 启动 PWM 输出
  HAL_TIM_PWM_Start(&htim3,TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim16,TIM_CHANNEL_1);
  
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while(1)
  {
    // 双通道采样 + 软件滤波
    ADC_Sample();
    LowPass_Filter();

    OLED_Clear();

    // 第一行：显示瓦数 (右对齐) —— 功率 = 显示的 V x A, 保证三者一致
    OLED_SetFont(FONT_DSDigital20B);
    DrawValue(4,0,voltage_display * current_display);
    OLED_SetFont(FONT_DSDigital14B);
    OLED_DrawASCII(52,6,"W");

    // 第二行：显示 V、A 值 (右对齐)
    OLED_SetFont(FONT_wqi8);
    DrawValue(0,24,voltage_display);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(25,26,"V");

    OLED_SetFont(FONT_wqi8);
    DrawValue(35,24,current_display);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(60,26,"A");

    // 分割线
    OLED_DrawHLine(0, 21, 64, 1);
    OLED_DrawVLine(32, 21, 11, 1);

    OLED_Flush();
    HAL_Delay(50);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_HSI14;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSI14State = RCC_HSI14_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.HSI14CalibrationValue = 16;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL12;
  RCC_OscInitStruct.PLL.PREDIV = RCC_PREDIV_DIV1;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_I2C1;
  PeriphClkInit.I2c1ClockSelection = RCC_I2C1CLKSOURCE_SYSCLK;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/**
 * 启动 TIM17 作为微秒延时定时器 (计数频率 1MHz, 由 CubeMX 配 Prescaler=47)
 * 需在 OLED 等用到 delay_us/delay_ms 的外设之前调用
 */
void TIM17_Delay_Init(void)
{
  HAL_TIM_Base_Start(&htim17);
}

/**
 * 微秒延时 (TIM17 计数, 忙等), 最大约 65535us ≈ 65ms
 */
void delay_us(uint32_t us)
{
  __HAL_TIM_SET_COUNTER(&htim17, 0);
  while (__HAL_TIM_GET_COUNTER(&htim17) < us);
}

/**
 * 毫秒延时 (基于 delay_us 忙等)
 */
void delay_ms(uint32_t ms)
{
  while (ms--)
  {
    delay_us(1000);
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
