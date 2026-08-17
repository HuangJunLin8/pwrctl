#include "BSP_DutyLimitLearn.h"
#include "main.h"

// -------------------------------- 学习参数 --------------------------------

// 硬上限: 学习到的限制不能超过 (安全保护, 大于原 DUTY_MAX 供强电源使用)
#define DUTY_HARD_MAX           220

// 起始限制 = 电压环最小 duty + 安全裕量 (保守起点)
#define DUTY_MIN_REF            5       // 与 BSP_VoltageLoop.c 的 DUTY_MIN 保持一致
#define DUTY_START_MARGIN       170      // 启动初始限幅
#define DUTY_START_LIMIT        (DUTY_MIN_REF + DUTY_START_MARGIN)   // = 25

// 学习步进: 每个学习周期 duty_limit += DUTY_STEP
#define DUTY_STEP               1

// 学习周期: 每 LEARN_INTERVAL_MS 毫秒执行一次步进 (不跟随电压环 435Hz)
#define LEARN_INTERVAL_MS       200u

// 输出功率滤波: power_filter = 0.9*旧 + 0.1*新
#define POWER_ALPHA_OLD         0.9f
#define POWER_ALPHA_NEW         0.1f

// 功率回落判定阈值: power_filter < best_power * 0.95 认为超过最佳点
#define POWER_DROP_RATIO        0.95f

// "顶到限制"判定窗口: current_duty >= limit - window 才认为电压环在用足限制,
// 此时加大限制才有意义, 功率判断才有效
#define LIMIT_NEAR_WINDOW       3

// -------------------------------- 内部状态 --------------------------------

static float duty_limit = DUTY_START_LIMIT;         // 动态限制 (电压环限幅用)
static float best_power = 0.0f;                     // 已记录的最佳输出功率
static float best_duty_limit = DUTY_START_LIMIT;    // 最佳功率对应的限制
static float power_filter = 0.0f;                   // 输出功率滤波值
static uint8_t learn_done = 0;                      // 学习结束 (回退/到硬上限)
static uint32_t last_learn_tick = 0;                // 上次学习步进时刻


// -------------------------------- 接口实现 --------------------------------

/**
 * 初始化: 限制回到保守起点, 学习状态复位
 */
void BSP_DutyLimitLearn_Init(void)
{
    duty_limit = DUTY_START_LIMIT;
    best_power = 0.0f;
    best_duty_limit = DUTY_START_LIMIT;
    power_filter = 0.0f;
    learn_done = 0;
    last_learn_tick = HAL_GetTick();
}

/**
 * 获取当前动态限制 (供 BSP_VoltageLoop 替代 DUTY_MAX 使用)
 */
float BSP_DutyLimitLearn_GetLimit(void)
{
    return duty_limit;
}

/**
 * 学习单步 (在 ADC DMA 回调里调用, 但步进只每 LEARN_INTERVAL_MS 执行一次)
 *
 * @param vout         当前输出电压 (帧平均)
 * @param iout         当前输出电流 (帧平均)
 * @param current_duty 电压环当前反向占空比 (BSP_VoltageLoop_GetDuty)
 *
 * 流程:
 *   power_filter 每次调用都更新 (0.9/0.1 滤波)
 *   每 500ms 一次步进:
 *     电压环顶到限制附近时才判断:
 *       功率创新高 -> 更新 best, 继续放宽
 *       功率跌破峰值 95% -> 回退到 best_duty_limit 并停止
 *     否则 duty_limit += 2, 不超过 DUTY_HARD_MAX
 */
void BSP_DutyLimitLearn_Update(float vout, float iout, float current_duty)
{
    float pout = vout * iout;

    // 输出功率滤波 (每次调用都更新)
    power_filter = power_filter * POWER_ALPHA_OLD + pout * POWER_ALPHA_NEW;

    if(learn_done)
        return;

    // 学习步进不跟随 435Hz, 每 LEARN_INTERVAL_MS 一次
    if(HAL_GetTick() - last_learn_tick < LEARN_INTERVAL_MS)
        return;
    last_learn_tick = HAL_GetTick();

    // 电压环没顶到限制附近: 加大限制不改变输出, 功率判断无意义
    if(current_duty < duty_limit - LIMIT_NEAR_WINDOW)
        return;

    // 记录更优工作点: 加大 duty 有收益
    if(power_filter > best_power)
    {
        best_power = power_filter;
        best_duty_limit = duty_limit;
    }
    // 功率相对峰值回落超过 5%: 已过最佳点, 回退并停止学习
    else if(power_filter < best_power * POWER_DROP_RATIO)
    {
        duty_limit = best_duty_limit;
        learn_done = 1;
        return;
    }

    // 逐步放宽限制 (不能超过硬上限)
    duty_limit += DUTY_STEP;
    if(duty_limit > DUTY_HARD_MAX)
    {
        duty_limit = DUTY_HARD_MAX;
        learn_done = 1;
    }
}
