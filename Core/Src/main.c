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
#include "SSD1306.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

uint16_t adc_value = 0;  // ST-LINK观察
float adc_voltage = 0;   // 方便看电压

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/**
 * 无符号 16 位整数 -> 十进制字符串 (工程未启用 printf, 手动格式化)
 */
static void u16_to_str(uint16_t val, char *out)
{
    char tmp[6];
    uint8_t i = 0, j = 0;

    if (val == 0)
        tmp[i++] = '0';
    while (val > 0 && i < sizeof(tmp)) {
        tmp[i++] = (char)('0' + (val % 10));
        val /= 10;
    }
    while (i > 0)
        out[j++] = tmp[--i];
    out[j] = '\0';
}

/**
 * 毫伏数(0~9999) -> "x.xx" 小数串, 用于显示电压
 */
static void mv_to_str(uint16_t mv, char *out)
{
    out[0] = (char)('0' + ((mv / 1000) % 10));
    out[1] = '.';
    out[2] = (char)('0' + ((mv / 100) % 10));
    out[3] = (char)('0' + ((mv / 10) % 10));
    out[4] = '\0';
}


void OLED_TestFillLine(void) {
  uint8_t x;
  uint8_t y;

  OLED_Flush();

  while(1) {

    // 逐行填充白色
    for(y = 0; y < 32; y++)
    {
      for(x = 0; x < 64; x++)
      {
        OLED_SetPixel(x, y, 1);
      }
      OLED_Flush();
    }

    // 逐行填充黑色
    for(y = 0; y < 32; y++) {
      for(x = 0; x < 64; x++)
      {
        OLED_SetPixel(x, y, 0);
      }
      OLED_Flush();
    }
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


  OLED_TestFillLine();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    char buf[16];

    // 读取 ADC 最新转换值 (连续转换)
    if(HAL_ADC_PollForConversion(&hadc,100)==HAL_OK)
    {
      adc_value = HAL_ADC_GetValue(&hadc);

      adc_voltage = adc_value * 3.3f / 4095.0f;
    }

    // 第一行: 原始 ADC 值
    buf[0] = 'A'; buf[1] = 'D'; buf[2] = 'C'; buf[3] = ':'; buf[4] = '\0';
    u16_to_str(adc_value, &buf[4]);
    OLED_Clear();
    OLED_DrawASCII(0, 0, buf);

    // 第二行: 换算电压
    mv_to_str((uint16_t)((uint32_t)adc_value * 3300u / 4095u), buf);
    buf[4] = 'V'; buf[5] = '\0';
    OLED_DrawASCII(0, 16, buf);
    OLED_Flush();

    HAL_Delay(500);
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
