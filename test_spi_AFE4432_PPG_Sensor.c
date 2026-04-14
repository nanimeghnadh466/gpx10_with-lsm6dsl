/*******************************************************************************
* (C) Copyright 2021;  Ambient Scientific India Pvt Ltd, Bangalore
* The attached material and the information contained therein is proprietary
* to Ambient Scientifi India Pvt Ltd and is issued only under strict confidentiality
* arrangements.It shall not be used, reproduced, copied in whole or in part,
* adapted,modified, or disseminated without a written license of Ambient Scientifi
* India Pvt Ltd.It must be returned to Ambient Scientifi India Pvt Ltd upon its first
* request.
*
*  File Name           : test_uart.c
*
*  Description         : It contains flash firmware download module  test cases
*
*  Change history      :
*
*     Author        Date           Ver                 Description
*  ------------    --------        ---   --------------------------------------
*   Ambient     28th April 2022     1.1               Initial Creation
*
*******************************************************************************/

/*******************************************************************************
*                          Include Files
*******************************************************************************/

#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "stdlib.h"
#include "trace.h"
#include "sys_clk.h"
#include "gpio.h"
#include "AFE_HostControl_Init.h"
#include "spi.h"
/*******************************************************************************
*                          Extern Data Declarations
*******************************************************************************/

/*******************************************************************************
*                          Extern Function Declarations
*******************************************************************************/

/*******************************************************************************
*                          Type & Macro Definitions
*******************************************************************************/

/*******************************************************************************
*                          Static Function Prototypes
*******************************************************************************/

/*******************************************************************************
*                          Static Data Definitions
*******************************************************************************/

/*******************************************************************************
*                          Extern Data Definitions
*******************************************************************************/
UART uart;
static SYS_CLK SysClk;

static SYS_CLK_SOURCE  clock_source;

static U32 master_clk;
SPI pThis;
#define DELAY_SEC		363600	// ~1 second delay at 8 MHz
#define DELAY_900MS		327300	// ~900 ms delay at 8 MHz
#define DELAY_275MS		100000	// 275ms delay for 8MHz clock

/*******************************************************************************
*                          Extern Function Definitions
*******************************************************************************/
uint32_t AFE4432_Test_OneShot(void)
{
	uint8_t txBuf[8];
	uint8_t rxBuf[8];
	uint8_t i;
	uint32_t reg_val;

	//-------------------------------
	// 1. SOFTWARE RESET (0x00 = 0x08)
	//-------------------------------
	txBuf[0] = 0x00;
	txBuf[1] = 0x00;
	txBuf[2] = 0x00;
	txBuf[3] = 0x08;   // SW_RESET
	SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

	//-------------------------------
	// 2. ENABLE READBACK (0x00 = 0x01)
	//-------------------------------
	txBuf[0] = 0x00;
	txBuf[1] = 0x00;
	txBuf[2] = 0x00;
	txBuf[3] = 0x01;   // SPI_REG_READ
	SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

	//-------------------------------
	// 4. READ REGISTER 0x28
	//-------------------------------
	txBuf[0] = 0x28;
	txBuf[1] = 0x00;
	txBuf[2] = 0x00;
	txBuf[3] = 0x00;

	SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

	uint32_t combined = (rxBuf[1] << 16) | (rxBuf[2] << 8) | rxBuf[3];
	combined = ((combined >> 7) & 0x1FFF);

	TRACE_Printf("0x%X\r\n", combined);

	txBuf[0] = 0x8A;
	txBuf[1] = 0x00;
	txBuf[2] = 0x00;
	txBuf[3] = 0x00;
	SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

	combined = (rxBuf[1] << 16) | (rxBuf[2] << 8) | rxBuf[3];
	//    	combined = ((combined >> 7) & 0x1FFF);
	TRACE_Printf("0x%X\r\n", combined);

	txBuf[0] = 0x00;
	txBuf[1] = 0x00;
	txBuf[2] = 0x00;
	txBuf[3] = 0x00;   // SPI_REG_READ
	SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

	//-------------------------------
	// 5. EXTRACT DATA
	//-------------------------------
	reg_val = ((uint32_t)rxBuf[1] << 16) |
			((uint32_t)rxBuf[2] << 8)  |
			((uint32_t)rxBuf[3]);

	return reg_val;   // should be 0x123456
}
/*******************************************************************************
* Name       : main
* Description: It checks firmware upgrade
* Remarks    :
*******************************************************************************/
void main()
{

#if 1

	U32 ref_clk = 1024000;
	U32 hclk_div1;
	SYS_CLK_SelectClockSource(HCLK , EXTERNAL_CLK);
	HWREG_DELAY(100);
	clock_source = PLL;
	master_clk = 40000000;       /* source clock is set to this value */
	SystemCoreClock = 40000000;   /* desired value of HCLK */
	hclk_div1 = master_clk/(2*SystemCoreClock);
	/* Set desired Clock  sources & frequencies as per the board specifics */
	SYS_CLK_Init(&SysClk, clock_source, ref_clk, master_clk);
	SYS_CLK_SelectClockSource(HCLK , clock_source);
	SYS_CLK_SetClockDivider(HCLK, hclk_div1, 0);

	/* Initialize Interrupts  */
	NVIC_SetPriority(GPIO_IRQn, 2);
	NVIC_EnableIRQ(GPIO_IRQn);

#endif
	TRACE_Init(SystemCoreClock);
	TRACE_Printf("Application started\n\r");

	AFE4432_PPG_SPI_Init();
	//	AFE4432_Test_OneShot();
	// 1. Once at startup
	HRM_calcInit();
	while(1)
	{
		AFE_Read_FIFO();
		HWREG_DELAY(100000000);
	}
}
/*******************************************************************************
*                         Static Function Definitions
*******************************************************************************/


/*******************************************************************************
*                          End of File
*******************************************************************************/
