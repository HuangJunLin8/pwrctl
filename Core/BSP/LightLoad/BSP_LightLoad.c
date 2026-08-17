#include "BSP_LightLoad.h"
#include "BSP_VoltageLoop.h"
#include "tim.h"
#include "main.h"


// -------------------------------- 默认参数 (BSP 配置) --------------------------------
// 后续由 CLI 通过 BSP_LightLoad_SetConfig() 调整
// 进入轻载模式的电流阈值
// 小于此值并满足电压稳定条件后进入跳脉冲
#define LIGHT_LOAD_CURRENT_THRESHOLD_DEFAULT   0.2f    // A


// 轻载电压迟滞范围
// 增大: 跳周期变长, 开关损耗降低, 输出纹波增加
#define LIGHT_LOAD_VOLTAGE_WINDOW_DEFAULT      3.0f    // V


// 进入轻载模式前的持续时间
// 防止负载波动导致误进入轻载
#define LIGHT_LOAD_ENTER_TIME_MS_DEFAULT       50u     // ms


// 退出轻载模式的电流阈值
// 超过此值立即恢复正常闭环
#define LIGHT_LOAD_EXIT_CURRENT_DEFAULT        0.5f    // A


// 控制周期 (DMA 回调 ~2.3ms), 用于把 enter_time(ms) 换算成控制周期数
#define CONTROL_TICK_MS       2.3f

// PWM 常数 (与 tim.c / BSP_VoltageLoop 一致)
#define TIM16_PULSE_ACTIVE    254     // 正常同步整流占空比 (~96%)
#define PWM_OFF               0       // 空闲: CCR 恒低, NMOS 不开关 (驱动仍使能, 不断 EN)


// -------------------------------- 内部状态 --------------------------------

typedef enum {
    LIGHT_NORMAL = 0,   // 正常闭环, PWM 连续输出
    LIGHT_LOAD          // 轻载空闲: 环路冻结, 两个 PWM 恒低 (跳脉冲)
} LightLoad_State_t;

static LightLoad_Config_t cfg = {
    LIGHT_LOAD_CURRENT_THRESHOLD_DEFAULT,
    LIGHT_LOAD_VOLTAGE_WINDOW_DEFAULT,
    LIGHT_LOAD_ENTER_TIME_MS_DEFAULT,
    LIGHT_LOAD_EXIT_CURRENT_DEFAULT
};

static LightLoad_State_t state = LIGHT_NORMAL;
static uint16_t enter_count = 0;   // 满足进入条件的累计控制周期数


// -------------------------------- 接口实现 --------------------------------

/**
 * 轻载状态机初始化 (在首个 DMA 回调前调用)
 */
void BSP_LightLoad_Init(void)
{
    state = LIGHT_NORMAL;
    enter_count = 0;
}


/**
 * 轻载状态机单步更新 (在 ADC DMA 回调里调用, 每 ~2.3ms 一次)
 *
 * @param vout 当前输出电压 (帧平均)
 * @param iout 当前输出电流 (帧平均)
 *
 * 策略: 跳脉冲 (burst)。
 *   - NORMAL: 由调用方照常跑电压/电流环 (本函数只计数进入条件)。
 *   - 进入轻载: 软启动完成 & |Vout-Vset|<window & Iout<threshold, 持续 enter_time。
 *     空闲期把 TIM3/TIM16 的 CCR 拉恒低 -> NMOS 停止开关, 开关损耗归零, 输出电容保持电压。
 *     环路被跳过 -> duty/v_ref_i 冻结, 不积分跌落 (避免恢复时过冲)。
 *   - 退出轻载: Iout>exit_threshold 或 Vout<Vset-window, 立即恢复。
 *     空载时电容不放电 -> 永不退出 -> 零开关; 轻载时自动跳脉冲。
 */
void BSP_LightLoad_Update(float vout, float iout)
{
    float vset = BSP_VoltageLoop_GetSetpoint();
    bool settled = BSP_VoltageLoop_IsSettled();

    if(state == LIGHT_NORMAL)
    {
        // 电压稳定 (在窗口内) 用区间比较, 避免 fabsf 引入 libm 依赖
        bool v_stable = (vout > vset - cfg.voltage_window)
                     && (vout < vset + cfg.voltage_window);
        bool cond = settled && v_stable && (iout < cfg.current_threshold);

        if(cond)
        {
            if(++enter_count >= (uint16_t)(cfg.enter_time_ms / CONTROL_TICK_MS))
            {
                // 进入轻载空闲: 环路冻结, 两个 PWM 拉恒低 (停止开关)
                enter_count = 0;
                state = LIGHT_LOAD;
                __HAL_TIM_SET_COMPARE(&htim3,  TIM_CHANNEL_1, PWM_OFF);
                __HAL_TIM_SET_COMPARE(&htim16, TIM_CHANNEL_1, PWM_OFF);
            }
        }
        else
        {
            enter_count = 0;
        }
    }
    else // LIGHT_LOAD
    {
        // 退出条件 (任一满足立即退出): 电流上跳 或 电压跌破窗口下沿
        bool exit_ll = (iout > cfg.exit_current_threshold)
                    || (vout < vset - cfg.voltage_window);
        if(exit_ll)
        {
            // 恢复: TIM16 恢复同步整流占空比; TIM3 由电压环下一 tick 写 (IsPwmActive 已为真)
            state = LIGHT_NORMAL;
            enter_count = 0;
            __HAL_TIM_SET_COMPARE(&htim16, TIM_CHANNEL_1, TIM16_PULSE_ACTIVE);
        }
        else
        {
            // 保持空闲: 重复写 CCR=0, 环路被跳过不会有别的写覆盖
            __HAL_TIM_SET_COMPARE(&htim3,  TIM_CHANNEL_1, PWM_OFF);
            __HAL_TIM_SET_COMPARE(&htim16, TIM_CHANNEL_1, PWM_OFF);
        }
    }
}


/**
 * 当前是否应跑正常闭环 (false = 轻载空闲, 调用方跳过电压/电流环)
 */
bool BSP_LightLoad_IsPwmActive(void)
{
    return state == LIGHT_NORMAL;
}


/**
 * 更新轻载参数 (CLI 预留)
 */
void BSP_LightLoad_SetConfig(const LightLoad_Config_t *new_cfg)
{
    if(new_cfg != NULL)
    {
        cfg = *new_cfg;
    }
}


/**
 * 读取当前轻载参数
 */
const LightLoad_Config_t* BSP_LightLoad_GetConfig(void)
{
    return &cfg;
}
