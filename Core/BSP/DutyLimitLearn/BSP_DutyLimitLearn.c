#include "BSP_DutyLimitLearn.h"
#include "BSP_VoltageLoop.h"
#include "main.h"

// -------------------------------- 学习参数 --------------------------------

// 硬上限: 学习到的限制不能超过 (安全保护, 大于原 DUTY_MAX 供强电源使用)
#define DUTY_HARD_MAX           220

// 起始限制 = 电压环最小 duty + 安全裕量 (保守起点)
#define DUTY_MIN_REF            5       // 与 BSP_VoltageLoop.c 的 DUTY_MIN 保持一致
#define DUTY_START_MARGIN       170     // 启动初始限幅
#define DUTY_START_LIMIT        (DUTY_MIN_REF + DUTY_START_MARGIN)   // = 175

// 学习步进: 每个学习周期 duty_limit += DUTY_STEP
#define DUTY_STEP               1

// 学习周期: 每 LEARN_INTERVAL_MS 毫秒执行一次步进 (不跟随电压环 435Hz)
#define LEARN_INTERVAL_MS       200u

// 输出功率滤波: power_filter = 0.9*旧 + 0.1*新
#define POWER_ALPHA_OLD         0.9f
#define POWER_ALPHA_NEW         0.1f

// 功率回落判定阈值: power_filter < best_power * 0.98 认为可能超过最佳点
#define POWER_DROP_RATIO        0.98f

// 峰值确认: 连续 POWER_DROP_CONFIRM_COUNT 个学习周期都回落才确认过峰,
// 避免 ADC 一次波动误判
#define POWER_DROP_CONFIRM_COUNT 3u

// 最佳功率更新死区: power_filter 必须比 best_power 高 POWER_UPDATE_THRESHOLD (W)
// 才更新最佳点, 避免小数噪声导致 best_duty 来回变化
#define POWER_UPDATE_THRESHOLD  0.1f

// 回退裕量: 锁定限制 = 最佳实际 duty - DUTY_BACKOFF
#define DUTY_BACKOFF            3

// "顶到限制"判定窗口: current_duty >= limit - window 才认为电压环在用足限制,
// 此时加大限制才有意义, 功率判断才有效
#define LIMIT_NEAR_WINDOW       3

// 低功率禁止学习: Pout < 该值 (W) 时不做任何学习判断
// (空载/轻载 Pout 无意义, 不能用于找最大功率点)
#define POWER_LEARN_MIN_POWER_DEFAULT   5.0f

// LOCK 状态重新学习条件
#define RELEARN_POWER_RATIO     1.2f    // 当前功率 > 学习功率 * 1.2 -> 负载需求增加
#define RELEARN_VOLTAGE_DROP    1.0f    // vout < v_ref_i - 1.0V  -> duty_limit 不足
#define RELEARN_COOLDOWN_MS     5000u   // 重新学习后冷却, 防 SEARCH/LOCK 快速切换

// -------------------------------- 学习状态 --------------------------------

typedef enum
{
    LEARN_STATE_SEARCH,     // 扫描: duty_limit 逐步增加, 记录最高功率点
    LEARN_STATE_BACKOFF,    // 已确认过峰: 回退到最佳实际 duty 并留裕量
    LEARN_STATE_LOCK        // 锁定 duty_limit; 检测负载变化决定是否重新学习
} learn_state_t;

// -------------------------------- 内部状态 --------------------------------

static learn_state_t learn_state = LEARN_STATE_SEARCH;
static float duty_limit = DUTY_START_LIMIT;         // 动态限制 (电压环限幅用)
static float best_power = 0.0f;                     // 已记录的最佳输出功率
static float best_duty_limit = DUTY_START_LIMIT;    // 最佳功率对应的 duty_limit
static float power_filter = 0.0f;                   // 输出功率滤波值
static uint8_t drop_counter = 0;                    // 连续回落计数 (峰值确认)
static uint32_t last_learn_tick = 0;                // 上次学习步进时刻
static uint32_t last_relearn_tick = 0;              // 上次重新学习时刻 (冷却)


// -------------------------------- 接口实现 --------------------------------

/**
 * 初始化: 限制回到保守起点, 学习状态复位
 */
void BSP_DutyLimitLearn_Init(void)
{
    learn_state = LEARN_STATE_SEARCH;
    duty_limit = DUTY_START_LIMIT;
    best_power = 0.0f;
    best_duty_limit = DUTY_START_LIMIT;
    power_filter = 0.0f;
    drop_counter = 0;
    last_learn_tick = HAL_GetTick();
    last_relearn_tick = HAL_GetTick();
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
 * 状态机:
 *   SEARCH:
 *     - 低功率 (Pout < POWER_LEARN_MIN_POWER_DEFAULT) 禁止学习:
 *       不加限/不更新 best/不做峰值判断/清空回落计数, 保持当前 duty_limit
 *     - 电压环顶到限制附近时:
 *       功率 > best+死区 -> 记最佳点 (best_duty_limit = duty_limit)
 *       功率 < best*0.98 -> 连续计数, 满 3 次确认过峰 -> 进 BACKOFF
 *     - 否则 duty_limit += DUTY_STEP, 不超过 DUTY_HARD_MAX
 *   BACKOFF:
 *     - duty_limit = best_duty - DUTY_BACKOFF (留裕量), 进 LOCK
 *   LOCK:
 *     - 冷却期内 (RELEARN_COOLDOWN_MS) 不动作
 *     - 检测负载变化: 功率 > best*1.2 或 vout < v_ref_i - 1.0V
 *       满足任一 -> 以当前 duty_limit 为新起点重新 SEARCH
 *       (不恢复 DUTY_START_LIMIT, 负载变化通常在已有工作点附近;
 *        best_duty_limit 同初始化为当前 duty_limit)
 */
void BSP_DutyLimitLearn_Update(float vout, float iout, float current_duty)
{
    float pout = vout * iout;

    // 输出功率滤波 (每次调用都更新)
    power_filter = power_filter * POWER_ALPHA_OLD + pout * POWER_ALPHA_NEW;

    // 学习步进不跟随 435Hz, 每 LEARN_INTERVAL_MS 一次
    if(HAL_GetTick() - last_learn_tick < LEARN_INTERVAL_MS)
        return;
    last_learn_tick = HAL_GetTick();

    switch(learn_state)
    {
    case LEARN_STATE_SEARCH:
        // 低功率禁止学习: 空载/轻载 Pout 太小, 不能用于找最大功率点
        if(pout < POWER_LEARN_MIN_POWER_DEFAULT)
        {
            drop_counter = 0;
            return;
        }

        // 电压环没顶到限制附近: 加大限制不改变输出, 功率判断无意义
        if(current_duty < duty_limit - LIMIT_NEAR_WINDOW)
        {
            drop_counter = 0;
            return;
        }

        // 功率创新高 (含死区): 记最佳点。
        // 最佳限制记录被优化的 duty_limit 而非电压环实际需求 current_duty:
        //   current_duty 在限幅窗口内可低于 duty_limit, 回退再减裕量会压到工作点以下
        //   (记录 duty_limit, BACKOFF 后仍 >= 工作点, 不会限制掉原本够用的输出)
        if(power_filter > best_power + POWER_UPDATE_THRESHOLD)
        {
            best_power = power_filter;
            best_duty_limit = duty_limit;
            drop_counter = 0;
        }
        // 功率相对峰值回落超过 2%: 可能过峰, 连续确认后才回退
        else if(power_filter < best_power * POWER_DROP_RATIO)
        {
            drop_counter++;
            if(drop_counter >= POWER_DROP_CONFIRM_COUNT)
            {
                learn_state = LEARN_STATE_BACKOFF;
                return;                     // 本周期不再继续加限
            }
        }
        else
        {
            // 功率持平 (峰值 98%~best 之间): 非回落, 清计数
            drop_counter = 0;
        }

        // 逐步放宽限制 (不能超过硬上限)
        duty_limit += DUTY_STEP;
        if(duty_limit > DUTY_HARD_MAX)
        {
            duty_limit = DUTY_HARD_MAX;
            learn_state = LEARN_STATE_LOCK;
            last_relearn_tick = HAL_GetTick();     // 锁定即开始冷却
        }
        break;

    case LEARN_STATE_BACKOFF:
        // 回退到最佳实际 duty 并留裕量 (临界区稳定)
        duty_limit = best_duty_limit - DUTY_BACKOFF;
        if(duty_limit < DUTY_MIN_REF)
            duty_limit = DUTY_MIN_REF;
        learn_state = LEARN_STATE_LOCK;
        last_relearn_tick = HAL_GetTick();         // 锁定即开始冷却
        break;

    case LEARN_STATE_LOCK:
        // 冷却期内禁止再次重新学习, 防 SEARCH/LOCK 快速切换
        if(HAL_GetTick() - last_relearn_tick < RELEARN_COOLDOWN_MS)
            return;

        // 条件1: 当前功率明显超过学习点 -> 负载需求增加, 之前学习点可能不是最佳
        if(power_filter > best_power * RELEARN_POWER_RATIO)
        {
            best_power = power_filter;
            best_duty_limit = duty_limit;
            drop_counter = 0;
            last_relearn_tick = HAL_GetTick();
            learn_state = LEARN_STATE_SEARCH;      // 保持当前 duty_limit 作新起点
            return;
        }
        // 条件2: 输出电压跟不上参考 -> 当前 duty_limit 可能不足
        if(vout < BSP_VoltageLoop_GetVRefI() - RELEARN_VOLTAGE_DROP)
        {
            best_power = power_filter;
            best_duty_limit = duty_limit;
            drop_counter = 0;
            last_relearn_tick = HAL_GetTick();
            learn_state = LEARN_STATE_SEARCH;
            return;
        }
        break;

    default:
        break;
    }
}
