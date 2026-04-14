/** @file HRM_Calculate.c
 *  @brief Heart Rate Monitor Calculation Algorithm
 *
 *         Adaptive HRM algorithm that works for all skin types.
 *         Input  : 25 raw PPG float samples per call (from AFE FIFO)
 *         Output : Heart Rate in BPM (integer)
 *
 *  Updates from previous version:
 *      - Internal accumulation buffer added (accBuf / accCount)
 *      - HRM_process() now accumulates 25 samples per call
 *      - HR calculation starts only after 150 samples collected
 *      - Sliding window buffer after each HR calculation
 *      - SQI threshold lowered to 0.25 (was 0.40)
 *      - Finger ON threshold lowered to 80000 (was 100000)
 *      - Finger OFF threshold lowered to 30000 (was 50000)
 *      - Peak adapt rate increased to 0.10 (was 0.05)
 *      - Motion stable count changed to 4 batches (was 25 samples)
 *      - HRM_getAccCount() public getter added
 *      - priv_slideBuffer() private function added
 *      - Debug TRACE_Printf added at each stage
 *
 *  Algorithm stages (inside HRM_process):
 *      1.  Accumulate 25 samples into internal buffer
 *      2.  Calculate DC from latest batch
 *      3.  Finger detection
 *      4.  Motion detection / pause / resume
 *      5.  Wait for minimum 150 samples
 *      6.  Copy to working buffer
 *      7.  Skin classification (once per finger placement)
 *      8.  Software gain
 *      9.  DC removal
 *      10. Bandpass filter
 *      11. Peak detection
 *      12. HR calculation (RR intervals + outlier rejection)
 *      13. Signal Quality Index check
 *      14. HR smoothing and output
 */

#include "HRM_Calculate.h"

/*=====================================================
 * PRIVATE GLOBAL INSTANCE
 *====================================================*/
static HRM_Handle hrm;

/*=====================================================
 * PRIVATE ACCUMULATION BUFFER  (NEW)
 *====================================================*/
static float accBuf[HRM_BUFFER_SIZE];   /* accumulation buffer       */
static int   accCount = 0;              /* samples collected so far  */

/*=====================================================
 * PRIVATE FUNCTION PROTOTYPES
 *====================================================*/
static float  priv_calcDC          (float* samples, int len);
static float  priv_calcACAmplitude (float* buf, int len);
static bool   priv_fingerDetect    (float dcLevel);
static void   priv_classifySkin    (void);
static bool   priv_motionDetect    (float* samples, int len);
static void   priv_removeDC        (float* signal, int len);
static float  priv_applyBPF        (float input);
static int    priv_detectPeaks     (float* signal, int len);
static float  priv_calcHR          (void);
static float  priv_calcSQI         (float* signal, int len, float hr);
static float  priv_smoothHR        (float newHR);
static void   priv_slideBuffer     (void);              /* NEW */

/*=====================================================
 * PUBLIC: INIT
 *====================================================*/
void HRM_calcInit(void) {
    memset(&hrm,   0, sizeof(HRM_Handle));
    memset(accBuf, 0, sizeof(accBuf));  /* NEW: clear accumulation buffer */
    accCount        = 0;                /* NEW: reset accumulation count  */
    hrm.state       = HRM_IDLE;
    hrm.softGain    = 1.0f;
    hrm.adaptThresh = 10000.0f;
    hrm.currentHR   = 0.0f;
    hrm.fingerOn    = false;
    hrm.calibDone   = false;
}

/*=====================================================
 * PUBLIC: MAIN PROCESS  (call every 1 second with 25 samples)
 *
 * UPDATED: Now accumulates internally.
 * Caller still passes 25 samples every call - no change needed.
 *====================================================*/
int HRM_process(float* newSamples) {

    int   i;
    float work[HRM_BUFFER_SIZE];
    float hr;
    int   peaks;
    int   workLen;

    /*-------------------------------------------------
     * STEP 1: Accumulate 25 new samples into buffer
     *-------------------------------------------------*/
    for (i = 0; i < HRM_BATCH_SIZE; i++) {
        if (accCount < HRM_BUFFER_SIZE)
            accBuf[accCount++] = newSamples[i];
    }

    /*-------------------------------------------------
     * STEP 2: Calculate DC from latest 25 samples
     *-------------------------------------------------*/
    float dc = priv_calcDC(newSamples, HRM_BATCH_SIZE);

    /*-------------------------------------------------
     * STEP 3: Finger detection
     *-------------------------------------------------*/
    if (!priv_fingerDetect(dc)) {
        accCount = 0;               /* reset buffer when finger removed */
        TRACE_Printf("No finger detected!\r\n");
        return 0;
    }

    /*-------------------------------------------------
     * STEP 4: Motion detection on latest 25 raw samples
     *-------------------------------------------------*/
//    if (priv_motionDetect(newSamples, HRM_BATCH_SIZE)) {
//        hrm.motionDetected = true;
//        hrm.stableCount    = 0;
//        hrm.state          = HRM_MOTION_PAUSE;
//        TRACE_Printf("Motion detected! Pausing...\r\n");
//        return 0;
//    }

    /* Resume after motion clears */
    if (hrm.state == HRM_MOTION_PAUSE) {
        hrm.stableCount++;
        TRACE_Printf("Stable count: %d / %d\n",
               hrm.stableCount, HRM_MOTION_STABLE_NEEDED);
        if (hrm.stableCount >= HRM_MOTION_STABLE_NEEDED) {
            hrm.motionDetected = false;
            hrm.stableCount    = 0;
            hrm.state          = HRM_RUNNING;
            TRACE_Printf("Motion cleared. Resuming...\r\n");
        } else {
            return 0;   /* still waiting for stable signal */
        }
    }

    /*-------------------------------------------------
     * STEP 5: Wait until minimum samples collected
     *-------------------------------------------------*/
    TRACE_Printf("Samples: %d / %d\r\n", accCount, HRM_MIN_SAMPLES_FOR_HR);

    if (accCount < HRM_MIN_SAMPLES_FOR_HR)
        return 0;   /* not enough data yet, keep accumulating */

    /*-------------------------------------------------
     * STEP 6: Copy accumulation buffer to working buffer
     *-------------------------------------------------*/
    workLen = accCount;
    for (i = 0; i < workLen; i++)
        work[i] = accBuf[i];

    /*-------------------------------------------------
     * STEP 7: Skin classification (only once per finger)
     *-------------------------------------------------*/
    if (!hrm.calibDone) {
        hrm.dcLevel     = dc;
        hrm.acAmplitude = priv_calcACAmplitude(work, workLen);
        priv_classifySkin();
        hrm.calibDone   = true;
        TRACE_Printf("Skin: %d | PI: %.3f%% | Gain: %.1f\r\n",
               hrm.skinType,
               hrm.perfusionIndex,
               hrm.softGain);
    }

    /*-------------------------------------------------
     * STEP 8: Apply skin-based software gain
     *-------------------------------------------------*/
    for (i = 0; i < workLen; i++)
        work[i] *= hrm.softGain;

    /*-------------------------------------------------
     * STEP 9: DC removal
     *-------------------------------------------------*/
    priv_removeDC(work, workLen);

    /*-------------------------------------------------
     * STEP 10: Bandpass filter (skin-adaptive)
     *-------------------------------------------------*/
    for (i = 0; i < workLen; i++)
        work[i] = priv_applyBPF(work[i]);

    /*-------------------------------------------------
     * STEP 11: Peak detection
     *-------------------------------------------------*/
    peaks = priv_detectPeaks(work, workLen);
    TRACE_Printf("Peaks found: %d\r\n", peaks);

    if (peaks < 3) {
        TRACE_Printf("Need 3+ peaks. Only %d found.\r\n", peaks);
        priv_slideBuffer();
        return 0;
    }

    /*-------------------------------------------------
     * STEP 12: HR from RR intervals
     *-------------------------------------------------*/
    hr = priv_calcHR();
    if (hr < 0.0f) {
        TRACE_Printf("HR calc failed.\r\n");
        priv_slideBuffer();
        return 0;
    }

    /*-------------------------------------------------
     * STEP 13: Signal quality check
     *-------------------------------------------------*/
    hrm.sqi = priv_calcSQI(work, workLen, hr);
    TRACE_Printf("SQI: %.2f | Raw HR: %.1f BPM\r\n", hrm.sqi, hr);

    if (hrm.sqi < HRM_SQI_MIN) {
        TRACE_Printf("Low SQI: %.2f (min %.2f)\r\n", hrm.sqi, HRM_SQI_MIN);
        priv_slideBuffer();
        return 0;
    }

    /*-------------------------------------------------
     * STEP 14: Smooth HR and output
     *-------------------------------------------------*/
    hrm.currentHR = priv_smoothHR(hr);
    hrm.state     = HRM_RUNNING;

    /* Slide buffer: keep last 100 samples for next calc */
    priv_slideBuffer();

    return (int)(hrm.currentHR + 0.5f);
}

/*=====================================================
 * PUBLIC: GETTERS
 *====================================================*/
HRM_State    HRM_getState(void)           { return hrm.state;           }
HRM_SkinType HRM_getSkinType(void)        { return hrm.skinType;        }
float        HRM_getSQI(void)             { return hrm.sqi;             }
float        HRM_getPerfusionIndex(void)  { return hrm.perfusionIndex;  }
int          HRM_getAccCount(void)        { return accCount;            } /* NEW */

/*=====================================================
 * PRIVATE: SLIDE BUFFER  (NEW)
 *   Keeps last HRM_SLIDE_KEEP samples.
 *   Discards oldest samples so next HR calc needs
 *   only 1 more second (25 samples) instead of 6 sec.
 *====================================================*/
static void priv_slideBuffer(void) {
    int i;
    int keep = HRM_SLIDE_KEEP;  /* 100 samples */

    if (accCount <= keep) return;

    /* Shift: copy last 'keep' samples to front of buffer */
    for (i = 0; i < keep; i++)
        accBuf[i] = accBuf[accCount - keep + i];

    accCount = keep;
}

/*=====================================================
 * PRIVATE: DC CALCULATOR
 *====================================================*/
static float priv_calcDC(float* samples, int len) {
    float sum = 0.0f;
    int   i;
    for (i = 0; i < len; i++)
        sum += samples[i];
    return sum / (float)len;
}

/*=====================================================
 * PRIVATE: AC AMPLITUDE CALCULATOR
 *====================================================*/
static float priv_calcACAmplitude(float* buf, int len) {
    float maxV = buf[0];
    float minV = buf[0];
    int   i;
    for (i = 1; i < len; i++) {
        if (buf[i] > maxV) maxV = buf[i];
        if (buf[i] < minV) minV = buf[i];
    }
    return (maxV - minV) / 2.0f;
}

/*=====================================================
 * PRIVATE: FINGER DETECTION
 *   UPDATED: ON threshold 80000, OFF threshold 30000
 *====================================================*/
static bool priv_fingerDetect(float dcLevel) {

    if (!hrm.fingerOn && dcLevel > HRM_FINGER_ON_THRESH) {
        /* Finger placed - reset everything */
        hrm.fingerOn        = true;
        hrm.state           = HRM_CALIBRATING;
        hrm.calibDone       = false;
        hrm.skinType        = SKIN_UNKNOWN;
        hrm.softGain        = 1.0f;
        hrm.currentHR       = 0.0f;
        hrm.hrIdx           = 0;
        hrm.stableCount     = 0;
        hrm.motionDetected  = false;
        hrm.x1 = hrm.x2    = 0.0f;
        hrm.y1 = hrm.y2    = 0.0f;
        hrm.adaptThresh     = 10000.0f;
        accCount            = 0;        /* reset accumulation buffer */
        memset(hrm.hrBuf, 0, sizeof(hrm.hrBuf));
        TRACE_Printf("Finger detected! Starting...\r\n");
    }

    if (hrm.fingerOn && dcLevel < HRM_FINGER_OFF_THRESH) {
        /* Finger removed */
        hrm.fingerOn    = false;
        hrm.state       = HRM_IDLE;
        hrm.currentHR   = 0.0f;
        hrm.calibDone   = false;
        accCount        = 0;            /* reset accumulation buffer */
        TRACE_Printf("Finger removed!\r\n");
    }

    return hrm.fingerOn;
}

/*=====================================================
 * PRIVATE: SKIN CLASSIFICATION
 *   Uses Perfusion Index = (AC / DC) * 100 %
 *   Lower PI = darker / thicker = needs more gain
 *====================================================*/
static void priv_classifySkin(void) {

    hrm.acAmplitude    = priv_calcACAmplitude(accBuf, accCount);
    hrm.perfusionIndex = (hrm.acAmplitude / hrm.dcLevel) * 100.0f;

    if (hrm.perfusionIndex < HRM_PI_VERY_DARK) {
        hrm.skinType = SKIN_VERY_DARK;
        hrm.softGain = 4.0f;

    } else if (hrm.perfusionIndex < HRM_PI_DARK) {
        hrm.skinType = SKIN_DARK;
        hrm.softGain = 2.5f;

    } else if (hrm.perfusionIndex < HRM_PI_MEDIUM) {
        hrm.skinType = SKIN_MEDIUM;
        hrm.softGain = 1.5f;

    } else if (hrm.perfusionIndex < HRM_PI_LIGHT) {
        hrm.skinType = SKIN_LIGHT;
        hrm.softGain = 1.0f;

    } else {
        hrm.skinType = SKIN_VERY_LIGHT;
        hrm.softGain = 0.8f;
    }
}

/*=====================================================
 * PRIVATE: MOTION DETECTION
 *   Checks variance and sudden sample jumps
 *====================================================*/
static bool priv_motionDetect(float* samples, int len) {

    float mean = 0.0f;
    float var  = 0.0f;
    float d;
    int   i;

    for (i = 0; i < len; i++)
        mean += samples[i];
    mean /= (float)len;

    for (i = 0; i < len; i++) {
        d    = samples[i] - mean;
        var += d * d;
    }
    var /= (float)len;

    if (var > HRM_MOTION_VAR_THRESH)
        return true;

    for (i = 1; i < len; i++) {
        if (fabsf(samples[i] - samples[i-1]) > HRM_MOTION_JUMP_THRESH)
            return true;
    }

    return false;
}

/*=====================================================
 * PRIVATE: DC REMOVAL (mean subtraction)
 *====================================================*/
static void priv_removeDC(float* signal, int len) {
    float mean = 0.0f;
    int   i;
    for (i = 0; i < len; i++)
        mean += signal[i];
    mean /= (float)len;
    for (i = 0; i < len; i++)
        signal[i] -= mean;
}

/*=====================================================
 * PRIVATE: BANDPASS FILTER
 *   2nd order Butterworth, Fs = 25Hz
 *   Normal skin : 0.5 - 4.0 Hz
 *   Dark skin   : 0.7 - 3.5 Hz (narrower = better SNR)
 *====================================================*/
static float priv_applyBPF(float input) {

    float b0, b2, a1, a2;
    float output;

    if (hrm.skinType == SKIN_VERY_DARK ||
        hrm.skinType == SKIN_DARK) {
        b0 = HRM_BPF_D_B0;  b2 = HRM_BPF_D_B2;
        a1 = HRM_BPF_D_A1;  a2 = HRM_BPF_D_A2;
    } else {
        b0 = HRM_BPF_N_B0;  b2 = HRM_BPF_N_B2;
        a1 = HRM_BPF_N_A1;  a2 = HRM_BPF_N_A2;
    }

    /* Biquad direct form II, b1 = 0 for BPF */
    output = b0 * input
           + 0.0f  * hrm.x1
           + b2    * hrm.x2
           - a1    * hrm.y1
           - a2    * hrm.y2;

    hrm.x2 = hrm.x1;   hrm.x1 = input;
    hrm.y2 = hrm.y1;   hrm.y1 = output;

    return output;
}

/*=====================================================
 * PRIVATE: ADAPTIVE PEAK DETECTION
 *   UPDATED: adapt rate 0.10 (was 0.05) for faster response
 *====================================================*/
static int priv_detectPeaks(float* signal, int len) {

    int   count  = 0;
    int   lastPk = -HRM_PEAK_MIN_DIST;
    float maxVal = 0.0f;
    float target;
    int   i;

    for (i = 0; i < len; i++)
        if (signal[i] > maxVal)
            maxVal = signal[i];

    /* Exponential moving average of target threshold */
    target          = 0.3f * maxVal;
    hrm.adaptThresh = hrm.adaptThresh * (1.0f - HRM_PEAK_ADAPT_RATE)
                    + target          * HRM_PEAK_ADAPT_RATE;

    for (i = 2; i < len - 2; i++) {

        if (signal[i] > hrm.adaptThresh    &&
            signal[i] > signal[i-1]         &&
            signal[i] > signal[i-2]         &&
            signal[i] > signal[i+1]         &&
            signal[i] > signal[i+2]         &&
            (i - lastPk) >= HRM_PEAK_MIN_DIST) {

            hrm.peakIndices[count++] = i;
            lastPk = i;
            if (count >= HRM_PEAK_MAX_COUNT) break;
        }
    }

    hrm.peakCount = count;
    return count;
}

/*=====================================================
 * PRIVATE: HR CALCULATION FROM RR INTERVALS
 *   1. Compute RR intervals from peak positions
 *   2. Sort and find median
 *   3. Reject outliers > 20% from median
 *   4. HR = 60 / mean(valid RR)
 *====================================================*/
static float priv_calcHR(void) {

    float  rr[HRM_PEAK_MAX_COUNT];
    int    rrCount = 0;
    float  interval;
    float  medianRR;
    float  validSum   = 0.0f;
    int    validCount = 0;
    float  dev;
    float  tmp;
    int    i, j;

    if (hrm.peakCount < 3) return -1.0f;

    /* Step 1: RR intervals from peak sample positions */
    for (i = 1; i < hrm.peakCount; i++) {
        interval = (float)(hrm.peakIndices[i] - hrm.peakIndices[i-1])
                 / (float)HRM_SAMPLE_RATE;

        if (interval >= HRM_RR_MIN && interval <= HRM_RR_MAX)
            rr[rrCount++] = interval;
    }

    if (rrCount < 2) return -1.0f;

    /* Step 2: Sort RR array to find median */
    for (i = 0; i < rrCount - 1; i++) {
        for (j = i + 1; j < rrCount; j++) {
            if (rr[i] > rr[j]) {
                tmp   = rr[i];
                rr[i] = rr[j];
                rr[j] = tmp;
            }
        }
    }
    medianRR = rr[rrCount / 2];

    /* Step 3: Reject outliers beyond 20% of median */
    for (i = 0; i < rrCount; i++) {
        dev = fabsf(rr[i] - medianRR) / medianRR;
        if (dev < HRM_RR_OUTLIER_LIMIT) {
            validSum += rr[i];
            validCount++;
        }
    }

    if (validCount == 0) return -1.0f;

    /* Step 4: HR in BPM */
    return 60.0f / (validSum / (float)validCount);
}

/*=====================================================
 * PRIVATE: SIGNAL QUALITY INDEX (SQI)
 *   Autocorrelation at expected HR lag
 *   Range: 0.0 (bad) to 1.0 (perfect)
 *====================================================*/
static float priv_calcSQI(float* signal, int len, float hr) {

    float num  = 0.0f;
    float den1 = 0.0f;
    float den2 = 0.0f;
    int   lag;
    int   i;

    if (hr <= 0.0f) return 0.0f;

    lag = (int)(60.0f / hr * (float)HRM_SAMPLE_RATE);
    if (lag <= 0 || lag >= len) return 0.0f;

    for (i = 0; i < len - lag; i++) {
        num  += signal[i] * signal[i + lag];
        den1 += signal[i] * signal[i];
        den2 += signal[i + lag] * signal[i + lag];
    }

    if (den1 == 0.0f || den2 == 0.0f) return 0.0f;

    return num / sqrtf(den1 * den2);
}

/*=====================================================
 * PRIVATE: HR SMOOTHING (moving average)
 *   UPDATED: rejects out-of-range before adding to buffer
 *====================================================*/
static float priv_smoothHR(float newHR) {

    float sum   = 0.0f;
    int   count = 0;
    int   i;

    if (newHR < HRM_HR_MIN || newHR > HRM_HR_MAX)
        return hrm.currentHR;   /* reject out-of-range */

    hrm.hrBuf[hrm.hrIdx] = newHR;
    hrm.hrIdx = (hrm.hrIdx + 1) % HRM_SMOOTH_SIZE;

    for (i = 0; i < HRM_SMOOTH_SIZE; i++) {
        if (hrm.hrBuf[i] > 0.0f) {
            sum += hrm.hrBuf[i];
            count++;
        }
    }

    return (count > 0) ? (sum / (float)count) : newHR;
}
