# F411_RC_PWM — RC 接收機 PWM 擷取範例

使用 STM32F411CEU6（100 MHz）搭配 TIM3 Input Capture，量測 RC 遙控接收機 CH1 / CH2 的 PWM 脈寬，並以 CH1 的訊號模擬汽車方向燈閃爍。

---

## 目錄

- [硬體配置](#硬體配置)
- [專案結構](#專案結構)
- [TIM3 參數計算](#tim3-參數計算)
- [快速開始](#快速開始)
- [API 使用方法](#api-使用方法)
- [方向燈邏輯](#方向燈邏輯)
- [常見問題 FAQ](#常見問題-faq)

---

## 硬體配置

| 項目     | 接腳     | 說明                         |
| -------- | -------- | ---------------------------- |
| TIM3_CH1 | **PB4**  | 接收機 CH1（方向舵／橫搖）   |
| TIM3_CH2 | **PA7**  | 接收機 CH2（升降舵／俯仰）   |
| LED1     | **PC13** | 右轉指示（共陽，低電位點亮） |
| LED2     | **PB10** | 左轉指示（共陽，低電位點亮） |

> 接收機 GND 必須與 STM32 GND 共地，訊號線直接接到 PB4 / PA7。

---

## 專案結構

```
Core/
├── Inc/
│   ├── rc_pwm.h         ← RC PWM 模組 API
│   ├── main.h
│   └── tim.h
└── Src/
    ├── rc_pwm.c         ← RC PWM 擷取實作（核心）
    ├── main.c           ← 主程式 + 方向燈邏輯
    └── tim.c            ← TIM3 硬體初始化
```

---

## TIM3 參數計算

系統時脈 100 MHz，TIM3 時脈也是 100 MHz。為了能量到 1000–2000 µs 的 RC 脈寬：

| 參數                 | 數值        | 推導                                       |
| -------------------- | ----------- | ------------------------------------------ |
| Prescaler (PSC)      | **100 − 1** | 100 MHz / 100 = 1 MHz → 每 tick = **1 µs** |
| Counter Period (ARR) | **65535**   | 16-bit 上限 → 週期 ≈ **65.5 ms**           |

這樣解析度剛好 1 µs，單一 RC 框架（20 ms 或 3 ms）都不會讓計數器溢位。

> ⚠️ CubeMX 預設是 `PSC=0 / ARR=99`，**量不到** RC 脈寬，請記得改回上面的值。

---

## 快速開始

### 1. 在 CubeMX 中設定 TIM3

開啟 `F411_RC_ppm.ioc`：

- **TIM3 → Mode**：Slave Mode `Disabled`, Channel1 `Input Capture direct mode`, Channel2 `Input Capture direct mode`
- **Parameter Settings**：
  - Prescaler = `100-1`
  - Counter Period = `65535`
- **NVIC Settings**：勾選 `TIM3 global interrupt`

### 2. 編譯

用 Keil MDK-ARM 開啟 `MDK-ARM/F411_RC_ppm.uvprojx`，直接 Build。`rc_pwm.c` 已經加到專案中。

### 3. 燒錄並觀察

- CH1 搖桿打右 → LED1 閃爍
- CH1 搖桿打左 → LED2 閃爍
- CH1 中立或無訊號 → 雙滅

---

## API 使用方法

### 初始化（只需一次）

```c
#include "rc_pwm.h"

MX_TIM3_Init();   // 先初始化 TIM3 硬體
RC_PWM_Init();    // 再啟動 RC PWM 捕獲
```

### 取得最新脈寬（輪詢式，最常用）

```c
uint16_t ch1_us = RC_PWM_GetPulseUs(RC_PWM_CH1);   // 例如：1523
uint16_t ch2_us = RC_PWM_GetPulseUs(RC_PWM_CH2);
```

回傳值為微秒（1000–2000）。若尚未收到任何有效訊號，回傳 `0`。

### 取得量化值（0–255）

```c
uint8_t q = RC_PWM_GetQuantized(RC_PWM_CH1);
// 1000us -> 0, 1500us -> 127, 2000us -> 255
```

### 事件驅動（推薦給 333 Hz 以上高更新率）

```c
if (RC_PWM_HasNewData(RC_PWM_CH1)) {
    uint16_t us = RC_PWM_GetPulseUs(RC_PWM_CH1);
    RC_PWM_ClearNewData(RC_PWM_CH1);
    // 處理 us ...
}
```

### 批次讀取歷史資料

```c
uint8_t buf[128];
uint16_t n = RC_PWM_ReadBuffer(RC_PWM_CH1, buf, sizeof(buf));
// buf[0]       = 最舊樣本
// buf[n-1]     = 最新樣本
// 讀取後緩衝不會被清空

RC_PWM_ResetBuffer(RC_PWM_CH1);   // 需要時手動清空
```

### API 一覽

| 函式                            | 功能                   |
| ------------------------------- | ---------------------- |
| `RC_PWM_Init()`                 | 啟動輸入捕獲中斷       |
| `RC_PWM_GetPulseUs(ch)`         | 取得最新脈寬 (µs)      |
| `RC_PWM_GetQuantized(ch)`       | 取得最新量化值 (0–255) |
| `RC_PWM_HasNewData(ch)`         | 查詢是否有新樣本       |
| `RC_PWM_ClearNewData(ch)`       | 清除新資料旗標         |
| `RC_PWM_GetBufferCount(ch)`     | 目前緩衝累積數量       |
| `RC_PWM_ReadBuffer(ch, dst, n)` | 批次複製歷史樣本       |
| `RC_PWM_ResetBuffer(ch)`        | 清空緩衝區             |

通道索引：`RC_PWM_CH1` 或 `RC_PWM_CH2`。

---

## 方向燈邏輯

在 `main.c` 頂端有三個可調參數：

```c
#define TURN_SIGNAL_RIGHT_US   1600U   // > 此值 → 右轉
#define TURN_SIGNAL_LEFT_US    1400U   // < 此值 → 左轉
#define TURN_SIGNAL_TOGGLE_MS   500U   // LED 翻轉間隔（ms）
```

判斷流程：

```
        CH1 脈寬
           │
   < 1400us├─ ch1 != 0 ─→ LED2 閃爍（左轉）
           │
1400~1600us─────────────→ 兩顆 LED 熄滅（中立）
           │
   > 1600us─────────────→ LED1 閃爍（右轉）
           │
       == 0 ─────────────→ 兩顆 LED 熄滅（失訊保護）
```

閃爍使用 `HAL_GetTick()` 非阻塞切換，不會影響主迴圈其他工作。

---

## 常見問題 FAQ

### Q1. 為什麼量到的脈寬一直是 0？

- 確認 TIM3 的 **PSC=99 / ARR=65535** 已經生效
- 確認 `MX_TIM3_Init()` 之後有呼叫 `RC_PWM_Init()`
- 確認接收機與 STM32 **共地**
- 用示波器檢查 PB4 / PA7 上有沒有 PWM 波形

### Q2. 接收機是 333 Hz（高更新率），TIM3 還夠用嗎？

夠。目前設定的極限：

- 解析度：1 µs
- 可量最大脈寬：65.5 ms（RC 脈寬最大 2 ms，綽綽有餘）
- 中斷負載：兩通道 × 每通道 2 次中斷 × 333 Hz ≈ 1333 次/秒，CPU 負擔 < 1%

若需要更長的歷史紀錄，把 `RC_PWM_BUFFER_SIZE` 調大即可（例如改成 400 可存 ~1.2 秒）。

### Q3. 想改成記錄 1 µs 原始值而非 0–255 量化值？

把 `rc_pwm.h` 的 `RC_PWM_QUANT_MAX` 改成 `1000`，同時把緩衝型別改成 `uint16_t` 即可。

### Q4. 板上 LED 是高電位點亮怎麼辦？

把 `main.c` 裡這兩行的 `SET` / `RESET` 對調：

```c
#define LED_ON(port, pin)  HAL_GPIO_WritePin((port), (pin), GPIO_PIN_RESET)
#define LED_OFF(port, pin) HAL_GPIO_WritePin((port), (pin), GPIO_PIN_SET)
```

### Q5. 方向燈閃太快 / 太慢？

調整 `TURN_SIGNAL_TOGGLE_MS`：

- `300` → ~1.6 Hz（實車偏快）
- `500` → 1 Hz（預設）
- `800` → ~0.6 Hz（偏慢）

---

## 授權

專案由 STM32CubeMX 產生的 HAL 原始碼沿用原始授權（見 `Drivers/` 內各 LICENSE.txt）。本專案自行撰寫的 `rc_pwm.c / rc_pwm.h` 可自由使用。
