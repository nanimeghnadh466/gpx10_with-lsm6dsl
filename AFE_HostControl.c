/** @file AFE_HostControl.c
 *  @brief Function definition for AFE register access
 *          This contains the definition for AFE's reagister read/write functions. 
 *          User needs to update definition of these function in this file 
 *          with appropriate function call for I2C/SPI Read/Write function based on their platform
 *
 *  @author Prabin Yadav (yadav@ti.com)
 */

#include "AFE_HostControl.h"
#include "spi.h"
#include"AFE_Functions_PPG.h"
#include "hwreg.h"
#include "gpio.h"

extern SPI pThis;

uint32_t AFE_readReg(uint8_t registerAddress){
    uint32_t afeRegData;

    AFE_writeReg(0x00,0x000001);
    readFromAFE(registerAddress, (uint8_t*)&afeRegData );   // To be updated by user based on their MCU
    AFE_writeReg(0x00,0x000000);
    return afeRegData;
}
void AFE_writeReg(uint8_t registerAddress,uint32_t value){

    writeToAFE(registerAddress, value);   // To be updated by user based on their MCU

}

void readFromAFE(uint8_t registerAddress, uint8_t* afeRegData)
{
    uint8_t txBuf[4];
    uint8_t rxBuf[4] = {0};

    txBuf[0] = registerAddress; // | 0x80;  // MSB = 1 for read
    txBuf[1] = 0x00;
    txBuf[2] = 0x00;
    txBuf[3] = 0x00;

    SPI_TxRx(&pThis, txBuf, rxBuf, 4, NULL, NULL, POLLING);

    afeRegData[2] = rxBuf[1];
    afeRegData[1] = rxBuf[2];
    afeRegData[0] = rxBuf[3];
}

void writeToAFE(uint8_t registerAddress, uint32_t value)
{
	uint8_t txBuf[4];

	txBuf[0] = registerAddress; // & 0x7F;   // MSB = 0 for write
	txBuf[1] = (value >> 16) & 0xFF;
	txBuf[2] = (value >> 8)  & 0xFF;
	txBuf[3] = value & 0xFF;
	SPI_TxRx(&pThis, txBuf, NULL, 4, NULL, NULL, POLLING);
}

