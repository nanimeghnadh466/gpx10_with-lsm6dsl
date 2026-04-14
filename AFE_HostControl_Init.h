/*
 * AFE_HostControl_Init.h
 *
 *  Created on: 27-Mar-2026
 *      Author: prade
 */

#ifndef AFE_HOSTCONTROL_INIT_H_
#define AFE_HOSTCONTROL_INIT_H_

#include "data_types.h"
#include "stdbool.h"
#include "AFE_HostControl.h"
#include "spi.h"
#include"AFE_Functions_PPG.h"
#include "hwreg.h"
#include "gpio.h"
#include "algorithm_dog.h"
#include "HRM_Calculate.h"


extern volatile bool fifoReady;
// Example buffer to store samples
typedef struct {
    int32_t IR[900];
    int32_t RED[900];
    uint32_t Samples_Count;
} IR_RED_Sample;

typedef struct{
	U32 Heart_Rate;
	U32 SPo2;
	U8 HR_Valid;
	U8 SPo2_Valid;
}HR_SPo2_t;

void AFE4432_PPG_SPI_Init(void);
void AFE_readFIFO(void);
void AFE_GPIO_Init(void);
void AFE_Read_FIFO(void);
U8 Read_FIFO(void);

#endif /* AFE_HOSTCONTROL_INIT_H_ */
