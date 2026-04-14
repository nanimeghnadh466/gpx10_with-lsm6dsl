#ifndef SHIN_PPG_H
#define SHIN_PPG_H

#include <stdint.h>
#define DOG_ALGORITHM_1	1
//#define DOG_ALGORITHM_2	1
//#define DOG_ALGORITHM_3	1
//#define DOG_ALGORITHM_4	1
//#define DOG_ALGORITHM_5	1
//#define DOG_ALGORITHM_6	1


#if DOG_ALGORITHM_1
#ifndef PPG_BEAT_DETECT_TUNED_H
#define PPG_BEAT_DETECT_TUNED_H

#include <stdint.h>

#define MAX_BEATS 256
#define PPG_LEN	25



typedef struct {
    uint16_t peaks[MAX_BEATS];
    uint16_t onsets[MAX_BEATS];
    uint16_t mid_amps[MAX_BEATS];
    uint16_t count;
    float hr_bpm;
} PPGBeats;

/**
 * Detects beats in a dog PPG signal.
 * Inputs:
 *   sig : pointer to preprocessed PPG array
 *   len : length of PPG array
 *   fs  : sampling frequency in Hz
 * Outputs:
 *   out : structure containing peaks, onsets, mid_amps, count, and HR
 */
void detect_ppg_beats_tuned(float *sig, uint32_t len, float fs, PPGBeats *out);

typedef struct {
    float *v;
    uint32_t len;
    float fs;
} PPGSignal;

void ppg_preprocess(PPGSignal *s);

#endif
#if DOG_ALGORITHM_2

#define MAX_BEATS_2 256
#define PPG_LEN_2   800

typedef struct {
    uint16_t peaks[MAX_BEATS_2];
    uint16_t onsets[MAX_BEATS_2];
    uint16_t mid_amps[MAX_BEATS_2];
    uint16_t count;
    float hr_bpm;
} PPGBeats_2;

typedef struct {
    float *v;
    uint32_t len;
    float fs;
} PPGSignal_2;

/* Beat detection */
void detect_ppg_beats_tuned_2(float *sig, uint32_t len, float fs, PPGBeats_2 *out);

/* Preprocessing */
void ppg_preprocess_2(PPGSignal_2 *s);
#endif

#if DOG_ALGORITHM_3

#define MAX_BEATS_3 256

typedef struct {
    uint16_t peaks[MAX_BEATS_3];
    uint16_t count;
    float hr_bpm;
} PPGBeats_3;

typedef struct {
    float *v;
    uint32_t len;
    float fs;
} PPGSignal_3;

typedef struct
{
    uint8_t HR;
    float DC;
    float LP;
    float HP;
    float REF;
    float THR;
    float AD;

}HR_Data_t;
/* ===== Reduced parameter sweep ranges (DOG optimized) ===== */

/* DC removal */
#define DC_MIN_3   0.97f
#define DC_MAX_3   0.99f
#define DC_STEP_3  0.01f     // 3 values: 0.97,0.98,0.99

/* Low pass */
#define LP_MIN_3   0.15f
#define LP_MAX_3   0.25f
#define LP_STEP_3  0.05f     // 3 values: 0.15,0.20,0.25

/* High pass */
#define HP_MIN_3   0.90f
#define HP_MAX_3   0.98f
#define HP_STEP_3  0.04f     // 3 values: 0.90,0.94,0.98

/* Refractory */
#define REFRACTORY_MIN_3  0.30f
#define REFRACTORY_MAX_3  0.45f
#define REFRACTORY_STEP_3 0.05f   // 4 values

/* Threshold ratio */
#define THRESH_MIN_3 0.30f
#define THRESH_MAX_3 0.45f
#define THRESH_STEP_3 0.05f   // 4 values

/* Adaptive window */
#define ADAPT_MIN_3  1.5f
#define ADAPT_MAX_3  2.5f
#define ADAPT_STEP_3 0.5f     // 3 values

void ppg_preprocess_param_3(PPGSignal_3 *s, float dc, float lp, float hp);

void detect_ppg_beats_param_3(float *sig, uint32_t len, float fs,
                              float refractory, float thresh, float adapt,
                              PPGBeats_3 *out);

void sweep_parameters_and_print_hr_3(float *sig, uint32_t len, float fs );

#endif

#if DOG_ALGORITHM_4

#define MAX_BEATS_4 256
#define PPG_LEN_4 800

/* DC contact detection thresholds */
#define DC_MIN_LEVEL_4        1000.0f
#define DC_MAX_LEVEL_4        1000000.0f
#define DC_STABLE_THRESHOLD_4 1500.0f
#define AC_MIN_AMPLITUDE_4    20.0f

typedef struct {
    uint16_t peaks_4[MAX_BEATS_4];
    uint16_t onsets_4[MAX_BEATS_4];
    uint16_t mid_amps_4[MAX_BEATS_4];
    uint16_t count_4;
    float hr_bpm_4;
    uint8_t signal_ok_4;
} PPGBeats_4;

typedef struct {
    float *v_4;
    uint32_t len_4;
    float fs_4;
} PPGSignal_4;

typedef struct{
	float ac_amp_4;
	float dc_change_4;
	float dc_avg_4;
}ALG_4_VAL_4;


/* preprocessing */
void ppg_preprocess_4(PPGSignal_4 *s_4);

/* beat detection */
void detect_ppg_beats_tuned_4(float *sig_4, uint32_t len_4, float fs_4, PPGBeats_4 *out_4);

/* signal quality check using DC + AC */
uint8_t ppg_check_signal_quality_4(float *raw_4, uint32_t len_4);

#endif
#if DOG_ALGORITHM_5
/* Configuration */
#define HR_MIN_BPM_5     40
#define HR_MAX_BPM_5     200

/* PPG preprocessing parameters */
#define DC_ALPHA_AC_5    0.95f
#define LP_ALPHA_AC_5    0.20f
#define HP_ALPHA_AC_5    0.95f

/* Data structure */
typedef struct
{
    float hr_bpm_5;
    uint8_t valid_5;
} HRResult_AC_5;

/* Preprocess PPG signal */
void ppg_preprocess_autocorr_5(float *sig_5, uint32_t len_5);

/* Compute HR using autocorrelation */
void detect_hr_autocorr_5(float *sig_5,
                          uint32_t len_5,
                          float fs_5,
                          HRResult_AC_5 *out_5);
#endif
#if DOG_ALGORITHM_6

#define FFT_SIZE_6 256

typedef enum
{
    DOG_SMALL_6,
    DOG_MEDIUM_6,
    DOG_LARGE_6
} DogType_6;

typedef struct
{
    float hr_bpm_6;
    uint8_t valid_6;
} HRResult_6;

void ppg_preprocess_6(float *sig_6, uint32_t len_6);

void detect_hr_fft_6(float *sig_6,
                     uint32_t len_6,
                     float fs_6,
                     DogType_6 type_6,
                     HRResult_6 *out_6);

#endif

#endif
#endif
