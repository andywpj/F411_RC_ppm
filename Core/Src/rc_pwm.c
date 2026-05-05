/**
 ******************************************************************************
 * @file    rc_pwm.c
 * @brief   RC PWM 輸入捕獲實作 (TIM3 CH1 / CH2)
 *
 *          TIM3 時脈為 100 MHz，於 MX_TIM3_Init() 中設定為：
 *            PSC = 100-1  -> 計數器時脈 1 MHz (1us / tick)
 *            ARR = 65535  -> 計數器週期約 65.5ms，對 20ms 的 RC 框架安全
 *
 *          每個通道在 Capture 中斷內輪流切換「上升沿 -> 下降沿」的擷取極性：
 *            1. 收到上升沿：記錄時戳 t_rising
 *            2. 收到下降沿：脈寬 = (falling - rising) & 0xFFFF
 *               -> 16-bit 減法自然處理計數器 wrap around
 *               -> 通過合理性檢查後量化並推入環形緩衝
 ******************************************************************************
 */

#include "rc_pwm.h"
#include "tim.h"
#include <string.h>

/* --------------------------------------------------------------------------
 * 每個通道的執行期狀態
 * -------------------------------------------------------------------------- */
typedef struct
{
    uint32_t t_rising; /* 最近一次上升沿的計數器值 (us 為單位) */
    uint16_t pulse_us; /* 最新量到的脈寬 (us) */
    uint8_t quantized; /* 最新的量化值 0 ~ RC_PWM_QUANT_MAX */
    uint8_t state;     /* 擷取狀態：0 = 等待上升沿，1 = 等待下降沿 */
    uint8_t new_data;  /* 新資料旗標，RC_PWM_HasNewData() 會讀此欄位 */
} RC_PWM_Channel_t;

static volatile RC_PWM_Channel_t s_ch[RC_PWM_CHANNEL_COUNT];

/* --------------------------------------------------------------------------
 * 每個通道的環形緩衝區 (儲存量化後的樣本)
 * -------------------------------------------------------------------------- */
static volatile uint8_t s_buf[RC_PWM_CHANNEL_COUNT][RC_PWM_BUFFER_SIZE];
static volatile uint16_t s_write_idx[RC_PWM_CHANNEL_COUNT]; /* 下一次寫入位置 */
static volatile uint16_t s_count[RC_PWM_CHANNEL_COUNT];     /* 目前累積數量 */

/* 通道索引 -> HAL 的 TIM_CHANNEL_x 常數對照表 */
static const uint32_t s_tim_channel[RC_PWM_CHANNEL_COUNT] =
    {
        TIM_CHANNEL_1,
        TIM_CHANNEL_2,
};

/*============================================================================*/
/* 內部輔助函式                                                                */
/*============================================================================*/

/**
 * @brief 將脈寬 (us) 線性映射到 0 ~ RC_PWM_QUANT_MAX
 *        超出 MIN/MAX 範圍會被 clamp 到端點值
 */
static inline uint8_t rc_pwm_quantize(uint16_t pulse_us)
{
    if (pulse_us <= RC_PWM_MIN_US)
        return 0U;
    if (pulse_us >= RC_PWM_MAX_US)
        return (uint8_t)RC_PWM_QUANT_MAX;

    uint32_t span = RC_PWM_MAX_US - RC_PWM_MIN_US; /* 分母 = 1000 */
    uint32_t num = ((uint32_t)(pulse_us - RC_PWM_MIN_US)) * RC_PWM_QUANT_MAX;
    return (uint8_t)(num / span);
}

/**
 * @brief 把一筆量化值推入指定通道的環形緩衝區
 *        緩衝區滿時會覆蓋最舊的樣本
 */
static inline void rc_pwm_buffer_push(uint8_t idx, uint8_t value)
{
    uint16_t w = s_write_idx[idx];
    s_buf[idx][w] = value;
    w = (uint16_t)((w + 1U) % RC_PWM_BUFFER_SIZE);
    s_write_idx[idx] = w;

    /* 緩衝尚未填滿時累加計數，填滿後維持上限 (新資料覆蓋舊資料) */
    if (s_count[idx] < RC_PWM_BUFFER_SIZE)
    {
        s_count[idx]++;
    }
}

/*============================================================================*/
/* 公用 API                                                                    */
/*============================================================================*/

void RC_PWM_Init(void)
{
    /* TIM3 已於 MX_TIM3_Init() 設定為：
     *   PSC = 100-1  -> 計數器時脈 1 MHz (1us / tick)
     *   ARR = 65535  -> 計數器週期 ~65.5ms */

    /* 清除所有執行期狀態與緩衝區 */
    memset((void *)s_ch, 0, sizeof(s_ch));
    memset((void *)s_buf, 0, sizeof(s_buf));
    memset((void *)s_write_idx, 0, sizeof(s_write_idx));
    memset((void *)s_count, 0, sizeof(s_count));

    /* 清除可能殘留的 capture 旗標，避免第一次誤觸中斷 */
    __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_CC1 | TIM_FLAG_CC2);

    /* 同時啟動 CH1 / CH2 的輸入捕獲中斷 */
    HAL_TIM_IC_Start_IT(&htim3, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(&htim3, TIM_CHANNEL_2);
}

uint16_t RC_PWM_GetPulseUs(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return 0U;
    return s_ch[channel].pulse_us;
}

uint8_t RC_PWM_GetQuantized(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return 0U;
    return s_ch[channel].quantized;
}

uint8_t RC_PWM_HasNewData(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return 0U;
    return s_ch[channel].new_data;
}

void RC_PWM_ClearNewData(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return;
    s_ch[channel].new_data = 0U;
}

uint16_t RC_PWM_GetBufferCount(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return 0U;
    return s_count[channel];
}

void RC_PWM_ResetBuffer(uint8_t channel)
{
    if (channel >= RC_PWM_CHANNEL_COUNT)
        return;

    /* 進入 critical section，避免與 Capture ISR 同時修改而資料錯亂 */
    __disable_irq();
    s_count[channel] = 0U;
    s_write_idx[channel] = 0U;
    __enable_irq();
}

/**
 * @brief  將緩衝區內的量化樣本依「舊 -> 新」順序複製到使用者陣列
 * @note   本函式以關中斷方式讀取，執行時間極短 (最多 N 個 byte 複製)
 */
uint16_t RC_PWM_ReadBuffer(uint8_t channel, uint8_t *dst, uint16_t max_len)
{
    if (channel >= RC_PWM_CHANNEL_COUNT || dst == NULL || max_len == 0U)
    {
        return 0U;
    }

    __disable_irq();
    uint16_t count = s_count[channel];
    uint16_t w = s_write_idx[channel];
    uint16_t n = (count < max_len) ? count : max_len;

    /* 最舊樣本位置 = (下一個寫入位置 - 已儲存數量) mod 緩衝大小 */
    uint16_t start = (uint16_t)((w + RC_PWM_BUFFER_SIZE - count) % RC_PWM_BUFFER_SIZE);
    for (uint16_t i = 0U; i < n; i++)
    {
        dst[i] = s_buf[channel][(start + i) % RC_PWM_BUFFER_SIZE];
    }
    __enable_irq();

    return n;
}

/*============================================================================*/
/* HAL 輸入捕獲回呼 (覆寫 HAL 預設的 weak symbol)                              */
/*============================================================================*/
/**
 * @brief TIM Input Capture 中斷回呼
 *        同一個回呼會被 CH1、CH2 共用，透過 htim->Channel 分辨來源
 */
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    /* 只處理 TIM3；其他 TIM 如果之後也有用到捕獲不會受影響 */
    if (htim->Instance != TIM3)
    {
        return;
    }

    /* 判斷是哪個通道觸發 */
    uint8_t idx;
    if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1)
    {
        idx = RC_PWM_CH1;
    }
    else if (htim->Channel == HAL_TIM_ACTIVE_CHANNEL_2)
    {
        idx = RC_PWM_CH2;
    }
    else
    {
        return;
    }

    uint32_t tim_ch = s_tim_channel[idx];
    uint32_t capture = HAL_TIM_ReadCapturedValue(htim, tim_ch);

    if (s_ch[idx].state == 0U)
    {
        /* 狀態 0：剛抓到上升沿
         *   - 記錄時戳
         *   - 將擷取極性切換為下降沿，等待脈衝結束 */
        s_ch[idx].t_rising = capture;
        __HAL_TIM_SET_CAPTUREPOLARITY(htim, tim_ch, TIM_INPUTCHANNELPOLARITY_FALLING);
        s_ch[idx].state = 1U;
    }
    else
    {
        /* 狀態 1：剛抓到下降沿，計算脈寬 (us)
         * 使用 16-bit 減法並 & 0xFFFF，自動處理計數器繞回 (wrap around) */
        uint32_t pulse = (capture - s_ch[idx].t_rising) & 0xFFFFU;

        /* 合理性檢查：只有落在 500~2500us 的脈寬才被視為有效樣本 */
        if ((pulse >= RC_PWM_SANE_MIN_US) && (pulse <= RC_PWM_SANE_MAX_US))
        {
            uint16_t pulse_us = (uint16_t)pulse;
            uint8_t q = rc_pwm_quantize(pulse_us);

            s_ch[idx].pulse_us = pulse_us;
            s_ch[idx].quantized = q;
            s_ch[idx].new_data = 1U;

            /* 將量化值推入環形緩衝區 */
            rc_pwm_buffer_push(idx, q);
        }

        /* 切回上升沿極性，準備量測下一個脈衝 */
        __HAL_TIM_SET_CAPTUREPOLARITY(htim, tim_ch, TIM_INPUTCHANNELPOLARITY_RISING);
        s_ch[idx].state = 0U;
    }
}
