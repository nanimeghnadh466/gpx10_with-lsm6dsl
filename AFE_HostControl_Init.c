/*
 * AFE_HostControl_Init.c
 *
 *  Created on: 27-Mar-2026
 *      Author: prade
 */
#include "AFE_HostControl_Init.h"


#define FIFO_REG_ADDR   0xFF    // Special FIFO read address (from datasheet)
GPIO gpio;   // GPIO instance
SPI pThis;
extern AFE_RegMap dev1;
volatile bool fifoReady = false;
//U32 signedSample[200];
IR_RED_Sample Buffer_IR_RED;
HR_SPo2_t hr_spo2;

// This callback is called by GPIO_Isr() on rising edge
void AFE_ADC_RDY_Callback(U32 *result, U32 param)
{
    if(*result == 1)   // Rising edge only
    {
        fifoReady = true;
    }
}
void AFE4432_PPG_SPI_Init()
{
	SPI_Init(&pThis, SPI2_HW_INDEX, SPI_DIVIDE_8);
	HWREG_DELAY(1000);
	U32 data = AFE_readReg(0x28);
	U32 designID  = (data >> 7) & 0x1FFF;   // Extract bits [19:7] = 13 bits
	                                          // 0x1FFF = 13 bits mask = 0001 1111 1111 1111
//	TRACE_Printf("Chip ID -> %X\r\n", designID);
	AFE_GPIO_Init();
	AFE_configAFE_forHRM();
//	AFE_configAFE_forSpO2();
}
void AFE_GPIO_Init(void)
{
	// Init GPIO driver
	GPIO_Init(&gpio);

	// Configure ADC_RDY pin as:
	// - Input direction
	// - Interrupt enabled
	// - Callback = AFE_ADC_RDY_Callback
	GPIO_Configure(GPIO_PIN_3,          // Replace GPIO_PIN_X with actual pin connected to ADC_RDY
			GPIO_INPUT,          // Input direction
			GPIO_INTERRUPT_EN,     // Enable interrupt
			(void *)AFE_ADC_RDY_Callback); // Callback on edge
//	GPIO_Clear(GPIO_PIN_15);
}

U8 Read_FIFO(void) {

    // Step 2a: Check how many samples are available
    uint32_t regVal = AFE_readReg(dev1.GLOBAL.REG_POINTER_DIFF.address); // address = 68
    uint8_t  numSamples = (regVal & 0xFF) + 1;  // POINTER_DIFF = REG_POINTER_DIFF + 1
//    TRACE_Printf("Available Samples -> %d\r\n", numSamples);
    if(numSamples == 0)
    {
    	return 0;
    }
    // Step 2b: Read all available samples from FIFO
    for (uint8_t i = 0; i < numSamples; i++) {
        uint32_t sample = AFE_readReg(FIFO_REG_ADDR);  // 0xFF — special FIFO address
        Buffer_IR_RED.IR[Buffer_IR_RED.Samples_Count++] = (int32_t)(sample << 8) >> 8; // Sign extend 24-bit ? 32-bit
    }
    return 1;
}

#define MIN_SIGNAL_THRESHOLD  8000  // Minimum peak-to-peak for valid PPG
#define SLIDE_AMOUNT    100   // Keep last 100, add 100 new

bool isValidPPG(int32_t *samples, uint16_t count)
{
    int32_t maxVal = samples[0];
    int32_t minVal = samples[0];

    // Find peak to peak amplitude
    for(uint16_t i = 1; i < count; i++)
    {
        if(samples[i] > maxVal) maxVal = samples[i];
        if(samples[i] < minVal) minVal = samples[i];
    }

    int32_t peakToPeak = maxVal - minVal;
    TRACE_Printf("Peak to Peak = %d\r\n", peakToPeak);

    // ✅ Real PPG with finger has large peak-to-peak
    // ❌ No finger = only noise = small peak-to-peak
    if(peakToPeak < MIN_SIGNAL_THRESHOLD)
    {
        TRACE_Printf("No finger detected!\r\n");
        return false;
    }
    return true;
}

void AFE_Read_FIFO(void)
{
	Buffer_IR_RED.Samples_Count = 0;
	hr_spo2.Heart_Rate = 0;
	hr_spo2.HR_Valid = 0;
	while(1)
	{
		if(fifoReady)
		{
			fifoReady = false;     // Clear flag before reading
			Read_FIFO();        // Read samples from FIFO
		}
#if 1
		if(Buffer_IR_RED.Samples_Count >= PPG_LEN)
		{
			NVIC_DisableIRQ(GPIO_IRQn);
#if 1
			for(uint32_t i = 0; i < PPG_LEN; i++)
			{
				TRACE_Printf("LED-> %d\r\n", Buffer_IR_RED.IR[i]);
			}
#endif
			// ✅ Check signal quality first
			if(!isValidPPG(Buffer_IR_RED.IR, PPG_LEN))
			{
				TRACE_Printf("No finger — skipping HR algorithm\r\n");
				Buffer_IR_RED.Samples_Count = 0;
//				Buffer_IR_RED.Samples_Count = BUFFER_SIZE - SLIDE_AMOUNT;
				NVIC_EnableIRQ(GPIO_IRQn);
				continue;
			}
			TRACE_Printf("LED_FINISHED\r\n");
			/* 1. Fill ppg_buffer with AFE4432 samples */
			float ppg_float_IR[PPG_LEN];
			float ppg_float_IR_1[PPG_LEN];

			// 1) Convert raw IR to float
			for(int i = 0; i < PPG_LEN; i++)
			{
				ppg_float_IR[i] = (float)Buffer_IR_RED.IR[i];
				ppg_float_IR_1[i] = (float)Buffer_IR_RED.IR[i];
			}
#if DOG_ALGORITHM_1

//			memcpy(ppg_float_IR, ppg_float_IR_1, PPG_LEN * sizeof(float));
//			PPGSignal ppg = { .v = ppg_float_IR, .len = PPG_LEN, .fs = 25.0f };
//			// 2️⃣ Preprocess signal
//			ppg_preprocess(&ppg);
//			// 3️⃣ Detect beats (tuned for dog)
//			PPGBeats beats;
//			beats.hr_bpm = 0;
//			detect_ppg_beats_tuned(ppg.v, ppg.len, ppg.fs, &beats);
//			TRACE_Printf("Detected beats: %d\n\r", beats.count);
//			TRACE_Printf("HRM -> %.1f BPM\n\r", beats.hr_bpm);
//			hr_spo2->Heart_Rate_1 = beats.hr_bpm;

#endif
#if HRM
		
			// 2. In your FIFO ISR (every 1 second, 25 samples)
			int hr = HRM_process(ppg_float_IR);
				TRACE_Printf("HR = %d BPM\r\n", hr);
#endif
			// ✅ Keep last half — slide window
//			memmove(Buffer_IR_RED.IR,
//					Buffer_IR_RED.IR + SLIDE_AMOUNT,
//					(PPG_LEN - SLIDE_AMOUNT) * sizeof(int32_t));
//
//			Buffer_IR_RED.Samples_Count = PPG_LEN - SLIDE_AMOUNT;
			// Now buffer has last 100 samples → continuity maintained

			Buffer_IR_RED.Samples_Count = 0;
			NVIC_EnableIRQ(GPIO_IRQn);
		}
#endif
	}
}

