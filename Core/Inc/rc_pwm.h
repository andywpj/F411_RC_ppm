/**
 ******************************************************************************
 * @file    rc_pwm.h
 * @brief   RC PWM 輸入捕獲模組 (使用 TIM3 CH1 / CH2)
 *
 *          - TIM3_CH1 -> PB4
 *          - TIM3_CH2 -> PA7
 *
 *          透過 Input Capture 中斷自動量測 RC 接收機的脈寬 (1000~2000us)，
 *          將脈寬量化為 0~255 後存入每通道獨立的環形緩衝區。
 ******************************************************************************
 */
#ifndef __RC_PWM_H__
#define __RC_PWM_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "main.h"

/* --------------------------------------------------------------------------
 * 公用 API 所使用的通道索引
 * -------------------------------------------------------------------------- */
#define RC_PWM_CH1 0U           /* TIM3_CH1 (PB4) */
#define RC_PWM_CH2 1U           /* TIM3_CH2 (PA7) */
#define RC_PWM_CHANNEL_COUNT 2U /* 本模組支援的通道總數 */

/* --------------------------------------------------------------------------
 * RC PWM 標準脈寬範圍 (單位：微秒)
 *   1000us = 最小 / 1500us = 中立 / 2000us = 最大
 * -------------------------------------------------------------------------- */
#define RC_PWM_MIN_US 1000U
#define RC_PWM_MAX_US 2000U

/* --------------------------------------------------------------------------
 * 合理性檢查範圍：超出此範圍的捕獲值會被視為雜訊 (glitch) 直接丟棄
 * 留一點緩衝空間以容忍接收機輸出的微小誤差
 * -------------------------------------------------------------------------- */
#define RC_PWM_SANE_MIN_US 500U
#define RC_PWM_SANE_MAX_US 2500U

/* --------------------------------------------------------------------------
 * 量化解析度
 *   將 MIN_US(1000) ~ MAX_US(2000) 線性對應到 0 ~ RC_PWM_QUANT_MAX(255)
 *   若想要更高解析度，可自行改為 1000 (對應 1us 一階)
 * -------------------------------------------------------------------------- */
#define RC_PWM_QUANT_MAX 255U

/* 每通道環形緩衝區深度 (以量化後的 byte 為單位) */
#define RC_PWM_BUFFER_SIZE 128U

    /* --------------------------------------------------------------------------
     * 公用 API
     * -------------------------------------------------------------------------- */

    /**
     * @brief 初始化 RC PWM 模組，啟動 TIM3 CH1/CH2 的輸入捕獲中斷
     * @note  需在 MX_TIM3_Init() 之後呼叫
     */
    void RC_PWM_Init(void);

    /**
     * @brief 取得指定通道最新一次量到的脈寬 (微秒)
     * @param channel RC_PWM_CH1 或 RC_PWM_CH2
     * @retval 脈寬 (us)；若尚未收到任何有效訊號則回傳 0
     */
    uint16_t RC_PWM_GetPulseUs(uint8_t channel);

    /**
     * @brief 取得指定通道最新一次脈寬的量化值 (0 ~ RC_PWM_QUANT_MAX)
     */
    uint8_t RC_PWM_GetQuantized(uint8_t channel);

    /**
     * @brief 查詢指定通道自上次 Clear 之後是否有新的樣本
     * @retval 1 = 有新資料，0 = 沒有
     */
    uint8_t RC_PWM_HasNewData(uint8_t channel);

    /**
     * @brief 清除新資料旗標，通常在取用完資料後呼叫
     */
    void RC_PWM_ClearNewData(uint8_t channel);

    /**
     * @brief 取得環形緩衝區目前累積的樣本數
     */
    uint16_t RC_PWM_GetBufferCount(uint8_t channel);

    /**
     * @brief 從環形緩衝區中依「舊 -> 新」順序複製樣本到使用者提供的陣列
     * @param channel  RC_PWM_CH1 或 RC_PWM_CH2
     * @param dst      目的陣列
     * @param max_len  目的陣列可容納的 byte 數
     * @retval 實際複製的樣本數
     * @note  讀取後緩衝區不會被清空，如需清空請呼叫 RC_PWM_ResetBuffer()
     */
    uint16_t RC_PWM_ReadBuffer(uint8_t channel, uint8_t *dst, uint16_t max_len);

    /**
     * @brief 清空指定通道的環形緩衝區
     */
    void RC_PWM_ResetBuffer(uint8_t channel);

#ifdef __cplusplus
}
#endif

#endif /* __RC_PWM_H__ */
