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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "aes.h"
#include "aes_ctr.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
HAL_StatusTypeDef ret;
typedef struct  __attribute__((packed))
{
	uint8_t command;
	uint8_t packet_no;
	uint16_t data_len;
	uint8_t data[256];
	uint32_t crc32;
}packet_t;

packet_t pkt;

typedef struct __attribute__((packed))
{
	uint8_t ack;
	uint8_t reserved[sizeof(packet_t) - 1];
}ack_packet_t;
ack_packet_t ack_pkt;

static const uint8_t aes_key[16] =
{
    0x2B,0x7E,0x15,0x16,
    0x28,0xAE,0xD2,0xA6,
    0xAB,0xF7,0x15,0x88,
    0x09,0xCF,0x4F,0x3C
};

static const uint8_t aes_counter[16] =
{
    0,0,0,0,
    0,0,0,0,
    0,0,0,0,
    0,0,0,0
};
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
uint8_t test[256];
uint32_t total_received = 0;
char msg[100];
#define APP_START_ADDRESS  0x08004000U
#define CMD_START 	0xA1
#define CMD_DATA  	0xA2
#define CMD_END		0xA3
#define ACK_OK 	  	0x79
#define ACK_ERROR	0x1F
//uint8_t ack;

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
uint32_t calculate_crc32(uint8_t *data, uint16_t len){
    uint32_t crc = 0xFFFFFFFF;
    for(uint16_t i = 0; i < len; i++){
        crc ^= data[i];
        for(int j = 0; j < 8; j++){
            if(crc & 1){
                crc = (crc >> 1) ^ 0xEDB88320;
            }else{
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFF;
}

HAL_StatusTypeDef flash_erase(uint32_t address, uint8_t pages){
	FLASH_EraseInitTypeDef erase_init;
	uint32_t page_error;
	HAL_StatusTypeDef success = HAL_ERROR;
	if(HAL_FLASH_Unlock() == HAL_OK){
		erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
		erase_init.PageAddress = address;
		erase_init.NbPages = pages;
		success = HAL_FLASHEx_Erase(&erase_init,&page_error);
	}
	HAL_FLASH_Lock();
	return success;

}

HAL_StatusTypeDef flash_program(uint32_t address,uint8_t *data,uint16_t len){
	uint16_t halfword;
	uint32_t addr = address;
	HAL_StatusTypeDef success = HAL_ERROR;
	if(HAL_FLASH_Unlock() == HAL_OK){
		for(uint16_t i = 0; i < len; i += 2){
			halfword = ((uint16_t)data[i+1] << 8) + data[i];
			success = HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr, halfword);
			if (success != HAL_OK){
			    sprintf(msg,
			            "FLASH ERR packet=%d addr=0x%08lX err=0x%08lX\r\n",
			            pkt.packet_no,
			            addr,
			            HAL_FLASH_GetError());

			    HAL_UART_Transmit(&huart1,
			                      (uint8_t *)msg,
			                      strlen(msg),
			                      HAL_MAX_DELAY);
				HAL_FLASH_Lock();
				return success;
			}
			addr += 2;

		}
	}
	HAL_FLASH_Lock();

	return success;
}

void jump_to_app(void){
	uint32_t app_stack;
	uint32_t app_reset;
	typedef void (*pFunction)(void);
	pFunction JumptoApp;
	app_stack = *(uint32_t *)APP_START_ADDRESS;
	app_reset = *(uint32_t *)(APP_START_ADDRESS + 4);
	__set_MSP(app_stack);
	JumptoApp = (pFunction)app_reset;
	JumptoApp();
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

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */

  uint32_t current_flash_address;
  memset(&ack_pkt, 0, sizeof(ack_pkt));
  ack_pkt.ack = ACK_OK;

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	  	  HAL_SPI_TransmitReceive(&hspi1,(uint8_t *)&ack_pkt,(uint8_t *)&pkt,sizeof(pkt),HAL_MAX_DELAY);

	  	  if(pkt.command == CMD_START){

	  		  flash_erase(APP_START_ADDRESS,16);
	  		  current_flash_address = APP_START_ADDRESS;
	  		  sprintf(msg,"CMD START received = 0x%02X",pkt.command);
	  		  HAL_UART_Transmit(&huart1,(uint8_t*)msg,strlen(msg),HAL_MAX_DELAY);

	  	  }

	  	  else if (pkt.command == CMD_DATA){

	  	    AES_CTR_Process(pkt.data, pkt.data_len, aes_key, aes_counter); //Decrypt

	  		  uint32_t calculated_crc = calculate_crc32(pkt.data,pkt.data_len); //calculate crc
	  		  if (calculated_crc == pkt.crc32){
	  			sprintf(msg, "Programming packet %d at 0x%08lX len=%d\r\n", pkt.packet_no, current_flash_address, pkt.data_len);

	  			 if(flash_program(current_flash_address,pkt.data,pkt.data_len) == HAL_OK){
	  				 ack_pkt.ack = ACK_OK;
	  				 current_flash_address += pkt.data_len;
	  			 }
	  			 else{
	  				 ack_pkt.ack = ACK_ERROR;
	  			 }

//	  			HAL_SPI_Transmit(&hspi1, &ack, 1, HAL_MAX_DELAY);
	  			sprintf(msg, "sizeof(packet_t)=%d\r\n | pkt no:%d | pkt size:%d | crc = 0x%08lX | CRC OK \r\n", sizeof(packet_t),pkt.packet_no,pkt.data_len,pkt.crc32);

	  		  }

	  		  else{

	  			  sprintf(msg,"Pkt=%d CRC FAIL \r\n",pkt.packet_no);
	  			  ack_pkt.ack = ACK_ERROR;

	  		  }
//	  		  HAL_Delay(10);
	  		  HAL_UART_Transmit(&huart1,(uint8_t*)msg,strlen(msg),HAL_MAX_DELAY);

	  	  }

	  	  else if(pkt.command == CMD_END){
//	  		  ack_pkt.ack = ACK_OK;
	  		  sprintf(msg,"CMD END received = 0x%02X",pkt.command);
	  		  HAL_UART_Transmit(&huart1,(uint8_t*)msg,strlen(msg),HAL_MAX_DELAY);
	  		  HAL_DeInit();
	  		  jump_to_app();


	  	}



	  }

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */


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
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_SLAVE;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_HARD_INPUT;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);

  /*Configure GPIO pin : PC13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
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

#ifdef  USE_FULL_ASSERT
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
