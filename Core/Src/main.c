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
#include "dma.h"
#include "i2c.h"
#include "tim.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "BSP_ADC.h"
#include "BSP_PWM.h"
#include "BSP_VoltageLoop.h"
#include "BSP_LightLoad.h"
#include "SSD1315.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

// ---- 显示页面选择 (改 DISP_PAGE_SELECT 切换页面, 编译时生效) ----
#define DISP_PAGE_VAW    0   // 功率/V/A 页
#define DISP_PAGE_QUAD   1   // 四区域: 输入V / 输出V / 温度 / 电流
#define DISP_PAGE_CCR    2   // 两路 PWM 的 CCR 值
#define DISP_PAGE_SELECT  DISP_PAGE_CCR   // 当前显示的页面

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */


/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/**
 * 显示无符号整数 (0~999, 去掉前导零), 用于 PWM CCR 等计数值
 * 用当前 OLED 字体绘制
 */
static void DrawUInt(uint8_t x, uint8_t y, uint16_t val)
{
    char buf[4];

    if(val > 999) val = 999;

    buf[0] = '0' + (val / 100) % 10;
    buf[1] = '0' + (val / 10) % 10;
    buf[2] = '0' + val % 10;
    buf[3] = '\0';

    // 去掉前导零
    if(buf[0] == '0')
    {
        buf[0] = buf[1];
        buf[1] = buf[2];
        buf[2] = '\0';
        if(buf[0] == '0')
        {
            buf[0] = buf[1];
            buf[1] = '\0';
        }
    }

    OLED_DrawASCII(x, y, buf);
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
  MX_DMA_Init();
  MX_ADC_Init();
  MX_TIM3_Init();
  MX_TIM16_Init();
  MX_TIM17_Init();
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
  TIM17_Delay_Init();

  OLED_Init();

  // 电压环必须先于 ADC 启动 DMA, 防止首个 DMA 回调抢先跑
  BSP_VoltageLoop_Init();

  // 轻载状态机 (状态需在首个 DMA 回调前就绪)
  BSP_LightLoad_Init();

  BSP_ADC_Init();

  BSP_PWM_Init();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while(1)
  {
    OLED_Clear();

#if DISP_PAGE_SELECT == DISP_PAGE_VAW
    // ---------- 功率/V/A 页 ----------
    float voltage = BSP_ADC_GetVoltage();
    float current = BSP_ADC_GetCurrent();

    // 第一行：显示瓦数 —— 功率 = 显示的 V x A, 保证三者一致
    OLED_SetFont(FONT_DSDigital20B);
    Draw3Float(4,0,voltage * current);
    OLED_SetFont(FONT_DSDigital14B);
    OLED_DrawASCII(52,6,"W");

    // 第二行：显示 V、A 值
    OLED_SetFont(FONT_wqi8);
    Draw3Float(0,24,voltage);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(25,26,"V");

    OLED_SetFont(FONT_wqi8);
    Draw3Float(35,24,current);
    OLED_SetFont(FONT_misc5x8) ;
    OLED_DrawASCII(60,26,"A");

    // 分割线
    OLED_DrawHLine(0, 21, 64, 1);
    OLED_DrawVLine(32, 21, 11, 1);

#elif DISP_PAGE_SELECT == DISP_PAGE_QUAD
    // ---------- 四区域: 输入V / 输出V / 温度 / 电流 ----------
    float vin     = BSP_ADC_GetInputVoltage();   // 电源输入电压 (分压后)
    float temper  = BSP_ADC_GetTemperature();    // NTC 温度值
    float voltage = BSP_ADC_GetVoltage();        // 输出电压 (滤波后)
    float current = BSP_ADC_GetCurrent();        // 输出电流 (滤波后)

    // 分隔线: 左/右两列 + 上/下两行
    OLED_DrawVLine(33, 0, 32, 1);
    OLED_DrawHLine(0, 20, 64, 1);

    // 左上: 电源输入电压
    OLED_SetFont(FONT_wqi8);
    Draw3Float(0, 8, vin);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(26, 9, "V");

    // 右上: 输出电压
    OLED_SetFont(FONT_wqi8);
    Draw3Float(35, 8, voltage);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(60, 9, "V");

    // 左下: 温度
    OLED_SetFont(FONT_wqi8);
    Draw3Float(0, 24, temper);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(23, 25, "°C");

    // 右下: 输出电流
    OLED_SetFont(FONT_wqi8);
    Draw3Float(35, 24, current);
    OLED_SetFont(FONT_misc5x8);
    OLED_DrawASCII(60, 25, "A");

#elif DISP_PAGE_SELECT == DISP_PAGE_CCR
    // ---------- 两路 PWM 的 CCR 值 ----------
    // TIM3  = PWM2 (PB4, 升压调节下管): CCR 越小 -> 占空比越大 -> 电压越高
    // TIM16 = PWM1 (PA6, 同步上管 ~96%)
    uint16_t ccr3  = (uint16_t)__HAL_TIM_GET_COMPARE(&htim3,  TIM_CHANNEL_1);
    uint16_t ccr16 = (uint16_t)__HAL_TIM_GET_COMPARE(&htim16, TIM_CHANNEL_1);

    // 分隔线: 上/下两行
    OLED_DrawHLine(0, 16, 64, 1);

    OLED_SetFont(FONT_wqi8);

    // 上: TIM3 (PWM2) 的 CCR
    OLED_DrawASCII(1, 4, "3");
    DrawUInt(32, 4, ccr3);

    // 右上: TIM16 (PWM1) 的 CCR
    OLED_DrawASCII(1, 20, "16");
    DrawUInt(32, 20, ccr16);

#endif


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
