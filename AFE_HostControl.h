/** @file AFE_HostControl.h
 *  @brief Function declaration for AFE register access
 *
 *          This contains the declaration for AFE's reagister read/write functions. 
 *          User needs to update definition of these function in "AFE_HostControl.c" file 
 *          with appropriate function call for I2C/SPI Read/Write function based on their platform
 *
 *  @author Prabin Yadav (yadav@ti.com)
 */

#ifndef AFE_HOSTCONTROL_H_
#define AFE_HOSTCONTROL_H_

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
//#include "EVM_Hardware.h"

/** @brief Reads the specefied register address from the AFE. 
 *         User needs to update definition of these function in "AFE_HostControl.c" file 
 *         with appropriate function call for I2C/SPI Read/Write function based on their platform
 *         
 *  @param registerAddress Register address in uint8_t format.
 *         
 *  @return 24bit content of specified register in uint32_t format.
 */
uint32_t AFE_readReg(uint8_t registerAddress);

/** @brief Writes the specified register of AFE with the given value. 
 *         User needs to update definition of these function in "AFE_HostControl.c" file 
 *         with appropriate function call for I2C/SPI Read/Write function based on their platform
 *         
 *  @param registerAddress Register address in uint8_t format.
 *  @param value REgister content in uint32_t format.
 *         
 *  @return None.
 */
void AFE_writeReg(uint8_t registerAddress,uint32_t value);
void readFromAFE(uint8_t registerAddress, uint8_t* afeRegData);

void writeToAFE(uint8_t registerAddress, uint32_t value);

#endif /* AFE_HOSTCONTROL_H_ */
