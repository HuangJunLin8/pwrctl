#include "BSP_DutyLimitLearn.h"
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

// -------------------------------- 学习状态 --------------------------------

typedef enum
{
    LEARN_STATE_SEARCH,     // 扫描: duty_limit 逐步增加, 记录最高功率点
    LEARN_STATE_BACKOFF,    // 已确认过峰: 回退到最佳实际 duty 并留裕量
    LEARN_STATE_LOCK        // 锁定最终 duty_limit, 不再变化
} learn_state_t;

// -------------------------------- 内部状态 --------------------------------

static learn_state_t learn_state = LEARN_STATE_SEARCH;
static float duty_limit = DUTY_START_LIMIT;         // 动态限制 (电压环限幅用)
static float best_power = 0.0f;                     // 已记录的最佳输出功率
static float best_duty_limit = DUTY_START_LIMIT;    // 最佳功率对应的实际 duty
static float power_filter = 0.0f;                   // 输出功率滤波值
static uint8_t drop_counter = 0;                    // 连续回落计数 (峰值确认)
static uint32_t last_learn_tick = 0;                // 上次学习步进时刻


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
 * 流程 (状态机):
 *   SEARCH:
 *     - power_filter 每次调用都更新 (0.9/0.1 滤波)
 *     - 电压环顶到限制附近时: 功率 > best+死区 -> 记最佳点 (best_duty = current_duty)
 *       功率 < best*0.98 -> 连续计数, 满 3 次确认过峰 -> 进 BACKOFF
 *     - 否则 duty_limit += DUTY_STEP, 不超过 DUTY_HARD_MAX
 *   BACKOFF:
 *     - duty_limit = best_duty - DUTY_BACKOFF (留裕量), 进 LOCK
 *   LOCK:
 *     - duty_limit 固定, 不再变化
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
        // 电压环没顶到限制附近: 加大限制不改变输出, 功率判断无意义
        if(current_duty < duty_limit - LIMIT_NEAR_WINDOW)
        {
            drop_counter = 0;
            return;
        }

        // 功率创新高 (含死区): 记最佳点, 最佳 duty 用实际产生功率的 current_duty
        if(power_filter > best_power + POWER_UPDATE_THRESHOLD)
        {
            best_power = power_filter;
            best_duty_limit = current_duty;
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
        }
        break;

    case LEARN_STATE_BACKOFF:
        // 回退到最佳实际 duty 并留裕量 (临界区稳定)
        duty_limit = best_duty_limit - DUTY_BACKOFF;
        if(duty_limit < DUTY_MIN_REF)
            duty_limit = DUTY_MIN_REF;
        learn_state = LEARN_STATE_LOCK;
        break;

    case LEARN_STATE_LOCK:
    default:
        // 锁定: 不做任何变化
        break;
    }
}
