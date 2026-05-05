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
#include "dma.h"
#include "i2c.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "rc_pwm.h" /* RC PWM 輸入捕獲模組 (TIM3 CH1 / CH2) */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* --------------------------------------------------------------------------
 * 方向燈門檻 (針對 CH1 通道的脈寬，單位：微秒)
 *   - 脈寬 > 1600us：視為「右轉」  -> LED1 閃爍
 *   - 脈寬 < 1400us 且不等於 0：視為「左轉」 -> LED2 閃爍
 *   - 1400 ~ 1600us：中立死區，兩顆 LED 皆熄滅
 *   - 0us：表示尚未接收到有效訊號，也視為熄滅
 * -------------------------------------------------------------------------- */
#define TURN_SIGNAL_RIGHT_US 1600U
#define TURN_SIGNAL_LEFT_US 1400U

/* LED 切換間隔 (毫秒)。完整一次亮滅週期 = 2 * TURN_SIGNAL_TOGGLE_MS
 * 例：500 -> 每 500ms 翻轉一次，對應 1Hz 閃爍，類似汽車方向燈節奏 */
#define TURN_SIGNAL_TOGGLE_MS 500U

/* 板載 LED 為低電位點亮 (共陽)：輸出 0 = 亮、輸出 1 = 熄
 * 若你的硬體相反，將下方 SET / RESET 對調即可 */
#define LED_ON(port, pin) HAL_GPIO_WritePin((port), (pin), GPIO_PIN_RESET)
#define LED_OFF(port, pin) HAL_GPIO_WritePin((port), (pin), GPIO_PIN_SET)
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

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  MX_SPI2_Init();
  MX_TIM3_Init();
  /* USER CODE BEGIN 2 */
  /* 啟動 RC PWM 輸入捕獲 (TIM3 CH1、CH2)
   * 初始化完成後，硬體中斷會自動把脈寬量化並存入環形緩衝 */
  RC_PWM_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  /* 紀錄上一次 LED 翻轉的時間戳 (毫秒)，用於非阻塞式閃爍 */
  static uint32_t last_toggle_ms = 0;
  while (1)
  {
    /* 取得 CH1 最新一次測得的脈寬 (微秒) 與系統當前時間 */
    uint16_t ch1_us = RC_PWM_GetPulseUs(RC_PWM_CH1);
    uint32_t now = HAL_GetTick();

    if (ch1_us > TURN_SIGNAL_RIGHT_US)
    {
      /* 右轉：LED2 強制熄滅，LED1 依照設定間隔閃爍 */
      LED_OFF(LED2_GPIO_Port, LED2_Pin);
      if ((now - last_toggle_ms) >= TURN_SIGNAL_TOGGLE_MS)
      {
        last_toggle_ms = now;
        HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
      }
    }
    else if ((ch1_us != 0U) && (ch1_us < TURN_SIGNAL_LEFT_US))
    {
      /* 左轉：LED1 強制熄滅，LED2 依照設定間隔閃爍
       * 排除 ch1_us == 0 的情況，避免未接收到訊號時誤判為左轉 */
      LED_OFF(LED1_GPIO_Port, LED1_Pin);
      if ((now - last_toggle_ms) >= TURN_SIGNAL_TOGGLE_MS)
      {
        last_toggle_ms = now;
        HAL_GPIO_TogglePin(LED2_GPIO_Port, LED2_Pin);
      }
    }
    else
    {
      /* 中立死區 (1400~1600us) 或訊號遺失：
       *   - 兩顆 LED 同時熄滅
       *   - 重置時間戳，下次進入左/右轉時從「熄滅狀態」開始閃爍 */
      LED_OFF(LED1_GPIO_Port, LED1_Pin);
      LED_OFF(LED2_GPIO_Port, LED2_Pin);
      last_toggle_ms = now;
    }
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

  /** Configure the main internal regulator output voltage
   */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 12;
  RCC_OscInitStruct.PLL.PLLN = 96;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
   */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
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
