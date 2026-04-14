#include "algorithm_dog.h"
#include <math.h>
#include <stdint.h>
#include "stdlib.h"
#include "trace.h"
#if DOG_ALGORITHM_1

// working good with average of 10 samples.......


/*
| Parameter           | Dog Setting | Human Setting    | Notes                                                    |
| ------------------- | ----------- | ---------------- | -------------------------------------------------------- |
| `fs`                | 25 Hz       | 50–100 Hz        | Humans usually use higher sampling for better resolution |
| `REFRACTORY_SEC`    | 0.45–0.5 s  | 0.25–0.35 s      | Dogs have slower HR; humans faster (~60–100 BPM resting) |
| `THRESH_SCALE`      | 0.46        | 0.35–0.45        | Threshold may need lowering if signal is weak            |
| `ADAPT_WINDOW_SEC`  | 2 s         | 1–2 s            | Adaptive threshold window can stay similar               |
| `PPG buffer length` | 300         | 500–2000 samples | Depends on sampling rate and measurement duration        |

https://github.com/peterhcharlton/ppg-beats/blob/main/source/detect_ppg_beats.m
*/
#define REFRACTORY_SEC 0.35f   // Dog HR ~ 70-90 BPM

#define THRESH_SCALE 0.40f     // Adaptive threshold scale
#define ADAPT_WINDOW_SEC 2.0f  // 2-sec moving window

void detect_ppg_beats_tuned(float *sig, uint32_t len, float fs, PPGBeats *out)
{
    out->count = 0;
    int refractory = (int)(REFRACTORY_SEC * fs);

    /* Precompute adaptive moving mean */
    float *moving_mean = (float*)malloc(len * sizeof(float));
    int win_samples = (int)(ADAPT_WINDOW_SEC * fs);
    for(uint32_t i = 0; i < len; i++)
    {
        int start = (i < win_samples) ? 0 : i - win_samples;
        int end   = (i + win_samples >= len) ? len-1 : i + win_samples;
        float sum = 0;
        for(int j=start;j<=end;j++) sum += sig[j];
        moving_mean[i] = sum / (end - start + 1);
    }

    int last_peak = -refractory;

    /* Detect peaks */
    for(uint32_t i = 1; i < len-1; i++)
    {
        float thr = moving_mean[i] * THRESH_SCALE;
        if(sig[i] > thr &&
           sig[i] > sig[i-1] &&
           sig[i] > sig[i+1] &&
           (int)i - last_peak > refractory)
        {
            out->peaks[out->count] = i;
            last_peak = i;
            out->count++;
            if(out->count >= MAX_BEATS) break;
        }
    }

    /* Detect onsets and mid-amplitude points */
    for(uint16_t k = 0; k < out->count; k++)
    {
        int pk = out->peaks[k];
        int j = pk;

        // Walk backward to find onset (first minimum before peak)
        while(j > 1 && sig[j] >= sig[j-1]) j--;
        out->onsets[k] = j;

        // Mid-amplitude
        float mid = (sig[pk] + sig[j]) * 0.5f;
        int m = j;
        float err = fabsf(sig[j]-mid);
        for(int t=j;t<=pk;t++)
        {
            float e = fabsf(sig[t]-mid);
            if(e < err)
            {
                err = e;
                m = t;
            }
        }
        out->mid_amps[k] = m;
    }

    /* Heart rate calculation */
    if(out->count > 1)
    {
        float rr_sum = 0;
        for(uint16_t i=1;i<out->count;i++)
            rr_sum += (out->peaks[i]-out->peaks[i-1]);

        float rr = rr_sum/(out->count-1);
        out->hr_bpm = 60.0f * fs / rr;
    }
    else
    {
        out->hr_bpm = 0;
    }

    free(moving_mean);
}

/* -------- Parameters -------- */
#define DC_ALPHA      0.95f // 0.995
#define LP_ALPHA      0.15f // 0.15f
#define HP_ALPHA      0.95f	// 0.99f

/* -------- DC Removal -------- */
static void remove_dc(float *x, uint32_t n)
{
#if DEBUG
	TRACE_Printf("Remove DC\n\r/---------------------------------------------------------/\n\r");
#endif
    float dc = x[0];
    for (uint32_t i = 0; i < n; i++) {
        dc = DC_ALPHA * dc + (1.0f - DC_ALPHA) * x[i];
        x[i] -= dc;
#if DEBUG
        TRACE_Printf("%f\n\r", x[i]);
#endif
    }
#if DEBUG
    TRACE_Printf("/---------------------------------------------------------/\n\r");
#endif
}

/* -------- Low Pass Filter -------- */
static void lowpass(float *x, uint32_t n)
{
#if DEBUG
	TRACE_Printf("Lopwpass\n\r/---------------------------------------------------------/\n\r");
#endif
    float y = x[0];
    for (uint32_t i = 1; i < n; i++) {
        y = y + LP_ALPHA * (x[i] - y);
        x[i] = y;
#if DEBUG
        TRACE_Printf("%f\n\r", x[i]);
#endif
    }
#if DEBUG
    TRACE_Printf("/---------------------------------------------------------/\n\r");
#endif
}

/* -------- High Pass Filter -------- */
static void highpass(float *x, uint32_t n)
{
#if DEBUG
	TRACE_Printf("Highpass\n\r/---------------------------------------------------------/\n\r");
#endif
    float y = x[0], prev = x[0];
    for (uint32_t i = 1; i < n; i++) {
        y = HP_ALPHA * (y + x[i] - prev);
        prev = x[i];
        x[i] = y;
#if DEBUG
        TRACE_Printf("%f\n\r", x[i]);
#endif
    }
#if DEBUG
    TRACE_Printf("/---------------------------------------------------------/\n\r");
#endif
}

/* -------- Full Preprocess -------- */
void ppg_preprocess(PPGSignal *s)
{
    remove_dc(s->v, s->len);
    lowpass(s->v, s->len);   // removes high freq
    highpass(s->v, s->len);  // removes baseline wander
}
#endif

#if DOG_ALGORITHM_2

/* ================= Beat detection parameters ================= */
#define REFRACTORY_SEC_2   0.25f
#define MIN_PEAK_RATIO_2   0.25f
#define THRESH_RATIO_2     0.30f

/* ================= Filter parameters ================= */
#define DC_ALPHA_2  0.98f
#define LP_ALPHA_2  0.25f
#define HP_ALPHA_2  0.90f

/* ================= Beat detection ================= */
void detect_ppg_beats_tuned_2(float *sig, uint32_t len, float fs, PPGBeats_2 *out)
{
    out->count = 0;

    int refractory = (int)(REFRACTORY_SEC_2 * fs);

    /* ---- Find signal range ---- */
    float minv = sig[0], maxv = sig[0];
    for(uint32_t i = 1; i < len; i++) {
        if(sig[i] < minv) minv = sig[i];
        if(sig[i] > maxv) maxv = sig[i];
    }

    float range = maxv - minv;
    if(range < 0.001f) {
        out->hr_bpm = 0;
        return;
    }

    float threshold = minv + THRESH_RATIO_2 * range;
    float min_peak_height = MIN_PEAK_RATIO_2 * range;

    int last_peak = -refractory;

    /* ---- Peak detection ---- */
    for(uint32_t i = 1; i < len-1; i++)
    {
        if(sig[i] > threshold &&
           sig[i] > sig[i-1] &&
           sig[i] > sig[i+1] &&
           (sig[i] - minv) > min_peak_height &&
           (int)i - last_peak > refractory)
        {
            out->peaks[out->count++] = i;
            last_peak = i;
            if(out->count >= MAX_BEATS_2) break;
        }
    }

    /* ---- Onset + mid amplitude ---- */
    for(uint16_t k = 0; k < out->count; k++)
    {
        int pk = out->peaks[k];
        int j = pk;

        while(j > 1 && sig[j] >= sig[j-1]) j--;
        out->onsets[k] = j;

        float mid = (sig[pk] + sig[j]) * 0.5f;
        int m = j;
        float err = fabsf(sig[j] - mid);

        for(int t = j; t <= pk; t++)
        {
            float e = fabsf(sig[t] - mid);
            if(e < err) {
                err = e;
                m = t;
            }
        }
        out->mid_amps[k] = m;
    }

    /* ---- HR calculation ---- */
    if(out->count > 1)
    {
        float rr_sum = 0;
        uint16_t valid = 0;

        for(uint16_t i = 1; i < out->count; i++)
        {
            int rr = out->peaks[i] - out->peaks[i-1];

            if(rr > fs * 0.3f && rr < fs * 2.0f) { // 30–200 BPM
                rr_sum += rr;
                valid++;
            }
        }

        if(valid > 0)
            out->hr_bpm = 60.0f * fs / (rr_sum / valid);
        else
            out->hr_bpm = 0;
    }
    else {
        out->hr_bpm = 0;
    }
}

/* ================= DC removal ================= */
static void remove_dc_2(float *x, uint32_t n)
{
    float dc = x[0];
    for(uint32_t i = 0; i < n; i++) {
        dc = DC_ALPHA_2 * dc + (1.0f - DC_ALPHA_2) * x[i];
        x[i] -= dc;
    }
}

/* ================= Low pass ================= */
static void lowpass_2(float *x, uint32_t n)
{
    float y = x[0];
    for(uint32_t i = 1; i < n; i++) {
        y = y + LP_ALPHA_2 * (x[i] - y);
        x[i] = y;
    }
}

/* ================= High pass ================= */
static void highpass_2(float *x, uint32_t n)
{
    float y = x[0], prev = x[0];
    for(uint32_t i = 1; i < n; i++) {
        y = HP_ALPHA_2 * (y + x[i] - prev);
        prev = x[i];
        x[i] = y;
    }
}

/* ================= Full preprocess ================= */
void ppg_preprocess_2(PPGSignal_2 *s)
{
    remove_dc_2(s->v, s->len);
    lowpass_2(s->v, s->len);
    highpass_2(s->v, s->len);
}
#endif

#if DOG_ALGORITHM_3

extern void TEST_UART_BLE_Transmit(U8 *str1, size_t size) ;

extern HR_Data_t HR[1296];
/* -------- Filters -------- */
static void remove_dc_3(float *x, uint32_t n, float DC_ALPHA_3)
{
    float dc = x[0];
    for(uint32_t i=0;i<n;i++){
        dc = DC_ALPHA_3 * dc + (1.0f - DC_ALPHA_3) * x[i];
        x[i] -= dc;
    }
}

static void lowpass_3(float *x, uint32_t n, float LP_ALPHA_3)
{
    float y = x[0];
    for(uint32_t i=1;i<n;i++){
        y = y + LP_ALPHA_3 * (x[i] - y);
        x[i] = y;
    }
}

static void highpass_3(float *x, uint32_t n, float HP_ALPHA_3)
{
    float y = x[0], prev = x[0];
    for(uint32_t i=1;i<n;i++){
        y = HP_ALPHA_3 * (y + x[i] - prev);
        prev = x[i];
        x[i] = y;
    }
}

void ppg_preprocess_param_3(PPGSignal_3 *s, float dc, float lp, float hp)
{
    remove_dc_3(s->v, s->len, dc);
    lowpass_3(s->v, s->len, lp);
    highpass_3(s->v, s->len, hp);
}

/* -------- Beat Detection -------- */
void detect_ppg_beats_param_3(float *sig, uint32_t len, float fs,
                              float refractory, float thresh, float adapt,
                              PPGBeats_3 *out)
{
    out->count = 0;
    int refractory_samples = (int)(refractory * fs);
    int win = (int)(adapt * fs);

    float *mean = (float*)malloc(len * sizeof(float));

    for(uint32_t i=0;i<len;i++){
        int s = (i<win)?0:i-win;
        int e = (i+win>=len)?len-1:i+win;
        float sum=0;
        for(int j=s;j<=e;j++) sum+=sig[j];
        mean[i] = sum/(e-s+1);
    }

    int last_peak = -refractory_samples;

    for(uint32_t i=1;i<len-1;i++){
        float thr = mean[i]*thresh;
        if(sig[i]>thr &&
           sig[i]>sig[i-1] &&
           sig[i]>sig[i+1] &&
           (int)i-last_peak > refractory_samples)
        {
            out->peaks[out->count++] = i;
            last_peak = i;
            if(out->count>=MAX_BEATS_3) break;
        }
    }

    if(out->count>1){
        float rr=0;
        for(int i=1;i<out->count;i++)
            rr += (out->peaks[i]-out->peaks[i-1]);

        rr /= (out->count-1);
        out->hr_bpm = 60.0f*fs/rr;
    } else {
        out->hr_bpm = 0;
    }

    free(mean);
}

/* -------- Parameter Sweep -------- */
void sweep_parameters_and_print_hr_3(float *sig, uint32_t len, float fs)
{
    float temp[len];
    U32 j = 0;
    U8  ble_msg[130];
    U32 size = 0;
    U8 i = 0;
    for(float dc=DC_MIN_3; dc<=DC_MAX_3; dc+=DC_STEP_3)
    for(float lp=LP_MIN_3; lp<=LP_MAX_3; lp+=LP_STEP_3)
    for(float hp=HP_MIN_3; hp<=HP_MAX_3; hp+=HP_STEP_3)
    for(float ref=REFRACTORY_MIN_3; ref<=REFRACTORY_MAX_3; ref+=REFRACTORY_STEP_3)
    for(float thr=THRESH_MIN_3; thr<=THRESH_MAX_3; thr+=THRESH_STEP_3)
    for(float ad=ADAPT_MIN_3; ad<=ADAPT_MAX_3; ad+=ADAPT_STEP_3)
    {
        for(uint32_t i=0;i<len;i++) temp[i]=sig[i];

        PPGSignal_3 s = { temp, len, fs };
        ppg_preprocess_param_3(&s, dc, lp, hp);

        PPGBeats_3 out;
        detect_ppg_beats_param_3(temp,len,fs,ref,thr,ad,&out);
        HR[size].HR = (U8)out.hr_bpm;
        HR[size].DC = dc;
        HR[size].LP = lp;
        HR[size].HP = hp;
        HR[size].REF = ref;
        HR[size].THR = thr;
        HR[size].AD = ad;
#if 0
        if(i == 1)
        {
        	i = 0;
        	sprintf(ble_msg, "DATA,%lu,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%lu,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f\n",
					HR[size-1].HR, HR[size-1].DC, HR[size-1].LP, HR[size-1].HP, HR[size-1].REF, HR[size-1].THR, HR[size-1].AD
					,HR[size].HR, HR[size].DC, HR[size].LP, HR[size].HP, HR[size].REF, HR[size].THR,HR[size].AD);
        	TEST_UART_BLE_Transmit((uint8_t*)ble_msg, strlen(ble_msg));

        }else{
        	i++;
        }
#endif
        size++;
    }
}
#endif

#if DOG_ALGORITHM_4
extern ALG_4_VAL_4 Val;
/* -------- Parameters -------- */
#define REFRACTORY_SEC_4 0.35f
#define THRESH_SCALE_4 0.40f
#define ADAPT_WINDOW_SEC_4 2.0f

#define DC_ALPHA_4 0.95f
#define LP_ALPHA_4 0.15f
#define HP_ALPHA_4 0.95f


/* -------- DC Removal -------- */

static void remove_dc_4(float *x_4, uint32_t n_4)
{
    float dc_4 = x_4[0];

    for(uint32_t i_4 = 0; i_4 < n_4; i_4++)
    {
        dc_4 = DC_ALPHA_4 * dc_4 + (1.0f - DC_ALPHA_4) * x_4[i_4];
        x_4[i_4] -= dc_4;
    }
}

/* -------- Lowpass -------- */

static void lowpass_4(float *x_4, uint32_t n_4)
{
    float y_4 = x_4[0];

    for(uint32_t i_4 = 1; i_4 < n_4; i_4++)
    {
        y_4 = y_4 + LP_ALPHA_4 * (x_4[i_4] - y_4);
        x_4[i_4] = y_4;
    }
}

/* -------- Highpass -------- */

static void highpass_4(float *x_4, uint32_t n_4)
{
    float y_4 = x_4[0];
    float prev_4 = x_4[0];

    for(uint32_t i_4 = 1; i_4 < n_4; i_4++)
    {
        y_4 = HP_ALPHA_4 * (y_4 + x_4[i_4] - prev_4);
        prev_4 = x_4[i_4];
        x_4[i_4] = y_4;
    }
}

/* -------- Preprocess Pipeline -------- */

void ppg_preprocess_4(PPGSignal_4 *s_4)
{
    remove_dc_4(s_4->v_4, s_4->len_4);
    lowpass_4(s_4->v_4, s_4->len_4);
    highpass_4(s_4->v_4, s_4->len_4);
}

/* -------- Signal Quality Detection -------- */

uint8_t ppg_check_signal_quality_4(float *raw_4, uint32_t len_4)
{
	U8  ble_msg[120];
    float dc_avg_4 = 0;
    float dc_prev_4 = raw_4[0];
    float dc_change_4 = 0;

    float max_4 = raw_4[0];
    float min_4 = raw_4[0];

    for(uint32_t i_4 = 0; i_4 < len_4; i_4++)
    {
        dc_avg_4 += raw_4[i_4];

        if(raw_4[i_4] > max_4) max_4 = raw_4[i_4];
        if(raw_4[i_4] < min_4) min_4 = raw_4[i_4];

        dc_change_4 += fabsf(raw_4[i_4] - dc_prev_4);
        dc_prev_4 = raw_4[i_4];
    }

    dc_avg_4 /= len_4;
    dc_change_4 /= len_4;

    float ac_amp_4 = max_4 - min_4;
    Val.ac_amp_4 = ac_amp_4;
    Val.dc_avg_4 = dc_avg_4;
    Val.dc_change_4 = dc_change_4;
    int len = snprintf(ble_msg, sizeof(ble_msg),
    				"DATA,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f\n",0,0,0,0,0,0,0,0,0,0,0, Val.dc_avg_4, Val.dc_change_4, Val.ac_amp_4);
    		TEST_UART_BLE_Transmit(ble_msg, len);

    if(dc_avg_4 < DC_MIN_LEVEL_4) return 0;
    if(dc_avg_4 > DC_MAX_LEVEL_4) return 0;
    if(dc_change_4 > DC_STABLE_THRESHOLD_4) return 0;
    if(ac_amp_4 < AC_MIN_AMPLITUDE_4) return 0;

    return 1;
}

/* -------- Beat Detection -------- */

void detect_ppg_beats_tuned_4(float *sig_4, uint32_t len_4, float fs_4, PPGBeats_4 *out_4)
{
    out_4->count_4 = 0;
    out_4->hr_bpm_4 = 0;
    out_4->signal_ok_4 = 1;

    int refractory_4 = (int)(REFRACTORY_SEC_4 * fs_4);

    static float moving_mean_4[PPG_LEN_4];

    int win_samples_4 = (int)(ADAPT_WINDOW_SEC_4 * fs_4);

    for(uint32_t i_4 = 0; i_4 < len_4; i_4++)
    {
        int start_4 = (i_4 < win_samples_4) ? 0 : i_4 - win_samples_4;
        int end_4 = (i_4 + win_samples_4 >= len_4) ? len_4 - 1 : i_4 + win_samples_4;

        float sum_4 = 0;

        for(int j_4 = start_4; j_4 <= end_4; j_4++)
            sum_4 += sig_4[j_4];

        moving_mean_4[i_4] = sum_4 / (end_4 - start_4 + 1);
    }

    int last_peak_4 = -refractory_4;

    for(uint32_t i_4 = 1; i_4 < len_4 - 1; i_4++)
    {
        float thr_4 = moving_mean_4[i_4] * THRESH_SCALE_4;

        if(sig_4[i_4] > thr_4 &&
           sig_4[i_4] > sig_4[i_4-1] &&
           sig_4[i_4] > sig_4[i_4+1] &&
           (int)i_4 - last_peak_4 > refractory_4)
        {
            out_4->peaks_4[out_4->count_4] = i_4;

            last_peak_4 = i_4;

            out_4->count_4++;

            if(out_4->count_4 >= MAX_BEATS_4)
                break;
        }
    }

    for(uint16_t k_4 = 0; k_4 < out_4->count_4; k_4++)
    {
        int pk_4 = out_4->peaks_4[k_4];
        int j_4 = pk_4;

        while(j_4 > 1 && sig_4[j_4] >= sig_4[j_4-1])
            j_4--;

        out_4->onsets_4[k_4] = j_4;

        float mid_4 = (sig_4[pk_4] + sig_4[j_4]) * 0.5f;

        int m_4 = j_4;
        float err_4 = fabsf(sig_4[j_4] - mid_4);

        for(int t_4 = j_4; t_4 <= pk_4; t_4++)
        {
            float e_4 = fabsf(sig_4[t_4] - mid_4);

            if(e_4 < err_4)
            {
                err_4 = e_4;
                m_4 = t_4;
            }
        }

        out_4->mid_amps_4[k_4] = m_4;
    }

    if(out_4->count_4 > 1)
    {
        float rr_sum_4 = 0;

        for(uint16_t i_4 = 1; i_4 < out_4->count_4; i_4++)
            rr_sum_4 += (out_4->peaks_4[i_4] - out_4->peaks_4[i_4-1]);

        float rr_4 = rr_sum_4 / (out_4->count_4 - 1);

        out_4->hr_bpm_4 = 60.0f * fs_4 / rr_4;
    }
}
#endif
#if DOG_ALGORITHM_5
/* ---------------- DC Removal ---------------- */

static void remove_dc_5(float *x_5, uint32_t n_5)
{
    float dc_5 = x_5[0];

    for(uint32_t i_5 = 0; i_5 < n_5; i_5++)
    {
        dc_5 = DC_ALPHA_AC_5 * dc_5 + (1.0f - DC_ALPHA_AC_5) * x_5[i_5];
        x_5[i_5] -= dc_5;
    }
}

/* ---------------- Lowpass ---------------- */

static void lowpass_5(float *x_5, uint32_t n_5)
{
    float y_5 = x_5[0];

    for(uint32_t i_5 = 1; i_5 < n_5; i_5++)
    {
        y_5 = y_5 + LP_ALPHA_AC_5 * (x_5[i_5] - y_5);
        x_5[i_5] = y_5;
    }
}

/* ---------------- Highpass ---------------- */

static void highpass_5(float *x_5, uint32_t n_5)
{
    float y_5 = x_5[0];
    float prev_5 = x_5[0];

    for(uint32_t i_5 = 1; i_5 < n_5; i_5++)
    {
        y_5 = HP_ALPHA_AC_5 * (y_5 + x_5[i_5] - prev_5);
        prev_5 = x_5[i_5];
        x_5[i_5] = y_5;
    }
}

/* ---------------- Full preprocess ---------------- */

void ppg_preprocess_autocorr_5(float *sig_5, uint32_t len_5)
{
    remove_dc_5(sig_5, len_5);
    lowpass_5(sig_5, len_5);
    highpass_5(sig_5, len_5);
}

/* ---------------- Autocorrelation HR detection ---------------- */

void detect_hr_autocorr_5(float *sig_5,
                          uint32_t len_5,
                          float fs_5,
                          HRResult_AC_5 *out_5)
{
    out_5->valid_5 = 0;
    out_5->hr_bpm_5 = 0;

    int minLag_5 = (int)(fs_5 * 60.0f / HR_MAX_BPM_5);
    int maxLag_5 = (int)(fs_5 * 60.0f / HR_MIN_BPM_5);

    if(maxLag_5 >= (int)len_5)
        maxLag_5 = len_5 - 1;

    float best_corr_5 = 0;
    int best_lag_5 = 0;

    /* Autocorrelation search */
    for(int lag_5 = minLag_5; lag_5 <= maxLag_5; lag_5++)
    {
        float sum_5 = 0;

        for(uint32_t i_5 = 0; i_5 < len_5 - lag_5; i_5++)
        {
            sum_5 += sig_5[i_5] * sig_5[i_5 + lag_5];
        }

        if(sum_5 > best_corr_5)
        {
            best_corr_5 = sum_5;
            best_lag_5 = lag_5;
        }
    }

    if(best_lag_5 == 0)
        return;

    float hr_5 = 60.0f * fs_5 / best_lag_5;

    if(hr_5 >= HR_MIN_BPM_5 && hr_5 <= HR_MAX_BPM_5)
    {
        out_5->hr_bpm_5 = hr_5;
        out_5->valid_5 = 1;
    }
}
#endif
#if DOG_ALGORITHM_6

#define DC_ALPHA_6 0.95f
#define LP_ALPHA_6 0.20f
#define HP_ALPHA_6 0.95f

static float real_6[FFT_SIZE_6];
static float imag_6[FFT_SIZE_6];

/* ---------------- DC removal ---------------- */

static void remove_dc_6(float *x_6, uint32_t n_6)
{
    float dc_6 = x_6[0];

    for(uint32_t i_6=0;i_6<n_6;i_6++)
    {
        dc_6 = DC_ALPHA_6*dc_6 + (1-DC_ALPHA_6)*x_6[i_6];
        x_6[i_6] -= dc_6;
    }
}

/* ---------------- Lowpass ---------------- */

static void lowpass_6(float *x_6,uint32_t n_6)
{
    float y_6 = x_6[0];

    for(uint32_t i_6=1;i_6<n_6;i_6++)
    {
        y_6 += LP_ALPHA_6*(x_6[i_6]-y_6);
        x_6[i_6] = y_6;
    }
}

/* ---------------- Highpass ---------------- */

static void highpass_6(float *x_6,uint32_t n_6)
{
    float y_6 = x_6[0];
    float prev_6 = x_6[0];

    for(uint32_t i_6=1;i_6<n_6;i_6++)
    {
        y_6 = HP_ALPHA_6*(y_6 + x_6[i_6] - prev_6);
        prev_6 = x_6[i_6];
        x_6[i_6] = y_6;
    }
}

/* ---------------- Preprocess ---------------- */

void ppg_preprocess_6(float *sig_6,uint32_t len_6)
{
    remove_dc_6(sig_6,len_6);
    lowpass_6(sig_6,len_6);
    highpass_6(sig_6,len_6);
}

/* ---------------- Hamming window ---------------- */

static void apply_window_6(float *sig_6,uint32_t n_6)
{
    for(uint32_t i_6=0;i_6<n_6;i_6++)
    {
        float w_6 = 0.54f - 0.46f*cosf((2*M_PI*i_6)/(n_6-1));
        sig_6[i_6] *= w_6;
    }
}

/* ---------------- Simple FFT ---------------- */

static void compute_fft_6(uint32_t n_6)
{
    for(uint32_t k_6=0;k_6<n_6;k_6++)
    {
        float sum_real_6=0;
        float sum_imag_6=0;

        for(uint32_t t_6=0;t_6<n_6;t_6++)
        {
            float angle_6 = 2*M_PI*t_6*k_6/n_6;

            sum_real_6 += real_6[t_6]*cosf(angle_6);
            sum_imag_6 -= real_6[t_6]*sinf(angle_6);
        }

        imag_6[k_6] = sum_imag_6;
        real_6[k_6] = sum_real_6;
    }
}

/* ---------------- HR detection ---------------- */

void detect_hr_fft_6(float *sig_6,
                     uint32_t len_6,
                     float fs_6,
                     DogType_6 type_6,
                     HRResult_6 *out_6)
{
    out_6->valid_6 = 0;
    out_6->hr_bpm_6 = 0;

    float hr_min_6;
    float hr_max_6;

    if(type_6==DOG_SMALL_6)
    {
        hr_min_6 = 90;
        hr_max_6 = 180;
    }
    else if(type_6==DOG_MEDIUM_6)
    {
        hr_min_6 = 70;
        hr_max_6 = 140;
    }
    else
    {
        hr_min_6 = 60;
        hr_max_6 = 120;
    }

    uint32_t n_6 = FFT_SIZE_6;

    for(uint32_t i_6=0;i_6<n_6;i_6++)
    {
        if(i_6<len_6)
            real_6[i_6] = sig_6[i_6];
        else
            real_6[i_6] = 0;

        imag_6[i_6] = 0;
    }

    apply_window_6(real_6,n_6);

    compute_fft_6(n_6);

    float best_power_6 = 0;
    float best_freq_6 = 0;

    for(uint32_t i_6=1;i_6<n_6/2;i_6++)
    {
        float freq_6 = (i_6*fs_6)/n_6;

        float hr_6 = freq_6*60;

        if(hr_6<hr_min_6 || hr_6>hr_max_6)
            continue;

        float power_6 = real_6[i_6]*real_6[i_6] + imag_6[i_6]*imag_6[i_6];

        if(power_6>best_power_6)
        {
            best_power_6 = power_6;
            best_freq_6 = freq_6;
        }
    }

    if(best_freq_6>0)
    {
        out_6->hr_bpm_6 = best_freq_6*60;
        out_6->valid_6 = 1;
    }
}
#endif
