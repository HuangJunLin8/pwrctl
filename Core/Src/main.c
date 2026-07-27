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
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "oled_disp.h"
#include "oled_i2c.h"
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

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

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
  /* USER CODE BEGIN 2 */

  /*
   * ==================== BUTTON DEBUG SEQUENCE ====================
   */

  // ---- Step 2: Read button states without debounce ----
  {
      volatile uint32_t key1_state = HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin);
      volatile uint32_t key2_state = HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin);
      volatile uint32_t key3_state = HAL_GPIO_ReadPin(KEY3_GPIO_Port, KEY3_Pin);

      // Breakpoint here and inspect values:
      //   GPIO_PIN_SET = button pressed (1)
      //   GPIO_PIN_RESET = button released (0)

      // Variables will hold button states for inspection in debugger
      (void)key1_state;
      (void)key2_state;
      (void)key3_state;
  }


  /*
   * ==================== OLED DEBUG SEQUENCE ====================
   *
   * Set breakpoints on each numbered step. Watch these variables:
   *
   *   g_oled_i2c_status       — exact HAL return value (0=OK,1=ERROR,2=BUSY,3=TIMEOUT)
   *   g_oled_i2c_err_cnt      — error counter
   *   g_oled_i2c_state_before — hi2c1.State BEFORE last I2C call
   *   g_oled_i2c_state_after  — hi2c1.State AFTER  last I2C call
   *   g_oled_i2c_errorcode    — hi2c1.ErrorCode (BERR, ARLO, AF, OVR, etc.)
   *   g_oled_init_step        — init progress (99=done)
   *   hi2c1.State             — live I2C peripheral state
   *   hi2c1.ErrorCode         — live I2C error flags
   */

  OLED_I2C_Init();

  /*
   * Release OLED_RST (PB5) — CubeMX inits it LOW which holds SSD1306 in reset.
   */
  HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_RESET);
  HAL_Delay(20);
  HAL_GPIO_WritePin(OLED_RST_GPIO_Port, OLED_RST_Pin, GPIO_PIN_SET);
  HAL_Delay(20);

  // ---- Step A: I2C address scanner — check ALL possible addresses ----
  {
      volatile int probe_result;
      volatile uint8_t found_addr = 0;
      uint8_t addr;

      // Scan every 7-bit address: 0x02..0xFE (step 2, since bit0=R/W)
      for (addr = 0x03; addr < 0x77; addr++) {
          probe_result = OLED_I2C_Probe(addr);
          if (probe_result == 0) {  // HAL_OK = device found!
              found_addr = addr;
              break;               // BREAKPOINT HERE — inspect found_addr
          }
          HAL_Delay(5);
      }

      uint8_t ret = OLED_I2C_Probe(0x3C);

      // If no device found at all, found_addr stays 0
      (void)found_addr;
      (void)probe_result;
  }

  // ---- Step B: Try raw SSD1306 command send (bypass IsDeviceReady) ----
  {
      volatile int raw_result;
      uint8_t cmd = 0xAE;  // Display OFF (harmless, any SSD1306/SSD1315 will accept)
      raw_result = (int)OLED_I2C_Send(OLED_I2C_ADDR, OLED_CTRL_CMD, &cmd, 1);
      // BREAKPOINT HERE — check raw_result:
      //   0 = OLED responded to a REAL SSD1306 command!
      //   non-zero = still failing, check g_oled_i2c_errorcode
      // Also try alt address:
      if (raw_result != 0) {
          raw_result = (int)OLED_I2C_Send(OLED_I2C_ADDR_ALT, OLED_CTRL_CMD, &cmd, 1);
      }
      (void)raw_result;
  }

  // ---- Step C: Init OLED (check g_oled_init_step after each step-in) ----
  OLED_Init();                                            // BREAKPOINT HERE
  // After this call, g_oled_init_step should be 99.
  // If < 99, an I2C command failed; check g_oled_i2c_status.

  // ---- Step D: Fill frame buffer with all-white ----
  {
      uint8_t x, y;
      for (y = 0; y < OLED_HEIGHT; y++) {
          for (x = 0; x < OLED_WIDTH; x++) {
              OLED_SetPixel(x, y, 1);
          }
      }
  }

  // ---- Step E: Flush to OLED (single I2C burst) ----
  OLED_Flush();                                           // BREAKPOINT HERE

  // If g_oled_i2c_status != 0 here, the flush I2C send failed.

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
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
}

/* USER CODE BEGIN 4 */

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
