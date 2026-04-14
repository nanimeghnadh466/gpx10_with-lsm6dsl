/** @file HRM_Calculate.h
 *  @brief Heart Rate Monitor Calculation Algorithm
 *
 *         Adaptive HRM algorithm that works for all skin types.
 *         Handles dark, medium and light skin automatically via
 *         Perfusion Index based classification and software gain.
 *
 *         Features:
 *          - Internal accumulation buffer (25 samples per call)
 *          - Minimum 150 samples before HR calculation
 *          - Sliding window buffer after each HR calc
 *          - Skin type auto-detection (Fitzpatrick I-VI)
 *          - Adaptive bandpass filter selection
 *          - Motion detection with pause/resume
 *          - Adaptive peak detection threshold
 *          - RR interval outlier rejection
 *          - Signal Quality Index (SQI) check
 *          - Moving average HR smoothing
 *
 *  Usage:
 *      HRM_calcInit();                     // once at startup
 *      int hr = HRM_process(samples);      // every call with 25 samples
 */

#ifndef HRM_CALCULATE_H_
#define HRM_CALCULATE_H_

#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <string.h>
#include "trace.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HRM		1
/*=====================================================
 * SYSTEM PARAMETERS
 *====================================================*/
#define HRM_SAMPLE_RATE             25          /* Hz - AFE sample rate      */
#define HRM_BATCH_SIZE              25          /* samples per call          */
#define HRM_BUFFER_SIZE             200         /* accumulation buffer size  */
#define HRM_MIN_SAMPLES_FOR_HR      150         /* 6 sec minimum for HR calc */
#define HRM_SLIDE_KEEP              100         /* samples kept after HR calc*/
#define HRM_SMOOTH_SIZE             8           /* HR smoothing window       */
#define HRM_CALIB_SAMPLES           75          /* 3 sec calibration period  */

/*=====================================================
 * HR VALID RANGE
 *====================================================*/
#define HRM_HR_MIN                  40.0f       /* BPM minimum               */
#define HRM_HR_MAX                  240.0f      /* BPM maximum               */
#define HRM_RR_MIN                  0.25f       /* sec  (240 BPM)            */
#define HRM_RR_MAX                  1.50f       /* sec   (40 BPM)            */
#define HRM_RR_OUTLIER_LIMIT        0.20f       /* 20% deviation allowed     */

/*=====================================================
 * PEAK DETECTION
 *====================================================*/
#define HRM_PEAK_MIN_DIST           6           /* samples (240 BPM max)     */
#define HRM_PEAK_MAX_DIST           37          /* samples  (40 BPM min)     */
#define HRM_PEAK_ADAPT_RATE         0.10f       /* faster threshold adapt    */
#define HRM_PEAK_MAX_COUNT          50          /* max peaks stored          */

/*=====================================================
 * FINGER DETECTION
 *====================================================*/
#define HRM_FINGER_ON_THRESH        80000.0f    /* DC level to detect finger */
#define HRM_FINGER_OFF_THRESH       30000.0f    /* DC level finger removed   */

/*=====================================================
 * MOTION DETECTION
 *====================================================*/
#define HRM_MOTION_VAR_THRESH       8000000.0f  /* variance threshold        */
#define HRM_MOTION_JUMP_THRESH      500000.0f   /* sample jump threshold     */
#define HRM_MOTION_STABLE_NEEDED    4           /* batches stable to resume  */

/*=====================================================
 * SIGNAL QUALITY
 *====================================================*/
#define HRM_SQI_MIN                 0.25f       /* minimum acceptable SQI    */

/*=====================================================
 * SKIN / PERFUSION INDEX THRESHOLDS
 *====================================================*/
#define HRM_PI_VERY_DARK            0.2f        /* PI < 0.2%  = very dark    */
#define HRM_PI_DARK                 0.5f        /* PI < 0.5%  = dark         */
#define HRM_PI_MEDIUM               1.0f        /* PI < 1.0%  = medium       */
#define HRM_PI_LIGHT                2.0f        /* PI < 2.0%  = light        */

/*=====================================================
 * BANDPASS FILTER COEFFICIENTS (Fs = 25Hz)
 * 2nd order Butterworth Bandpass
 *====================================================*/

/* Normal skin : 0.5 - 4.0 Hz */
#define HRM_BPF_N_B0                0.2452f
#define HRM_BPF_N_B2               -0.2452f
#define HRM_BPF_N_A1               -1.4349f
#define HRM_BPF_N_A2                0.5096f

/* Dark skin   : 0.7 - 3.5 Hz (narrower = better SNR) */
#define HRM_BPF_D_B0                0.2101f
#define HRM_BPF_D_B2               -0.2101f
#define HRM_BPF_D_A1               -1.4892f
#define HRM_BPF_D_A2                0.5798f

/*=====================================================
 * ENUMS
 *====================================================*/

/** @brief Skin type classification based on Perfusion Index */
typedef enum {
    SKIN_UNKNOWN    = 0,
    SKIN_VERY_DARK  = 1,    /* Fitzpatrick Type V-VI  */
    SKIN_DARK       = 2,    /* Fitzpatrick Type IV    */
    SKIN_MEDIUM     = 3,    /* Fitzpatrick Type III   */
    SKIN_LIGHT      = 4,    /* Fitzpatrick Type II    */
    SKIN_VERY_LIGHT = 5     /* Fitzpatrick Type I     */
} HRM_SkinType;

/** @brief Internal state machine states */
typedef enum {
    HRM_IDLE            = 0,    /* waiting for finger       */
    HRM_CALIBRATING     = 1,    /* collecting initial data  */
    HRM_RUNNING         = 2,    /* calculating HR           */
    HRM_MOTION_PAUSE    = 3,    /* motion, waiting stable   */
    HRM_NO_SIGNAL       = 4     /* poor signal quality      */
} HRM_State;

/*=====================================================
 * MAIN HANDLE STRUCTURE
 *====================================================*/
typedef struct {

    /* State machine */
    HRM_State       state;

    /* Finger */
    bool            fingerOn;

    /* Skin adaptation */
    HRM_SkinType    skinType;
    float           softGain;           /* software gain multiplier  */
    float           dcLevel;            /* current DC level          */
    float           acAmplitude;        /* measured AC amplitude     */
    float           perfusionIndex;     /* (AC/DC) * 100 %           */
    bool            calibDone;

    /* Biquad filter state */
    float           x1, x2;            /* input delay               */
    float           y1, y2;            /* output delay              */

    /* Adaptive peak detection */
    float           adaptThresh;
    int             peakIndices[HRM_PEAK_MAX_COUNT];
    int             peakCount;

    /* HR output */
    float           hrBuf[HRM_SMOOTH_SIZE];
    int             hrIdx;
    float           currentHR;
    float           sqi;

    /* Motion */
    bool            motionDetected;
    int             stableCount;

} HRM_Handle;

/*=====================================================
 * PUBLIC API
 *====================================================*/

/**
 * @brief  Initialize the HRM calculation module.
 *         Call once at startup before HRM_process().
 */
void HRM_calcInit(void);

/**
 * @brief  Process 25 new PPG samples and return HR.
 *         Call every time FIFO watermark fires (every 1 second).
 *         Internally accumulates samples until 150 collected,
 *         then calculates HR. Uses sliding window after each calc.
 *
 * @param  newSamples  Pointer to float array of 25 PPG samples
 *                     (LED - AMB values from AFE FIFO)
 *
 * @return Heart rate in BPM (integer).
 *         Returns 0 if HR not yet ready
 *         (accumulating / motion / no signal / no finger).
 */
int HRM_process(float* newSamples);

/**
 * @brief  Get current system state.
 * @return HRM_State enum value
 */
HRM_State    HRM_getState(void);

/**
 * @brief  Get detected skin type.
 * @return HRM_SkinType enum value
 */
HRM_SkinType HRM_getSkinType(void);

/**
 * @brief  Get last Signal Quality Index (0.0 to 1.0).
 *         Higher = better signal quality.
 * @return float SQI value
 */
float HRM_getSQI(void);

/**
 * @brief  Get current Perfusion Index (%).
 *         Useful for debugging signal strength.
 * @return float PI value
 */
float HRM_getPerfusionIndex(void);

/**
 * @brief  Get current accumulation sample count.
 *         Useful to show collection progress during startup.
 * @return int number of samples accumulated so far
 */
int HRM_getAccCount(void);

#ifdef __cplusplus
}
#endif

#endif /* HRM_CALCULATE_H_ */
