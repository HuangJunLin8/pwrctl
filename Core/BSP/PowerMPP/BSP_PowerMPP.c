#include "BSP_PowerMPP.h"
#include "main.h"

// -------------------------------- 参数 (集中定义) --------------------------------

// 更新周期: 每 MPP_UPDATE_INTERVAL_MS 毫秒执行一次 P&O 步进
#define MPP_UPDATE_INTERVAL_MS  100u

// duty_limit 安全范围
#define MPP_DUTY_MIN            5       // 与 BSP_VoltageLoop.c 的 DUTY_MIN 一致
#define MPP_DUTY_MAX            220     // 硬上限 (安全保护, 大于原 DUTY_MAX 供强电源使用)

// 启动初始限制 (可快速升到设定电压; 弱电源由 P&O 自动下调到其最大功率点)
#define MPP_DUTY_INITIAL        175

// 变步长: 初始大步快速找最大功率区域, 每次功率下降反向时减半, 最低 1
#define MPP_STEP_INITIAL        5
#define MPP_STEP_MIN            1

// 输出功率一阶滤波: power_filter += ALPHA * (Pout - power_filter)
#define MPP_POWER_FILTER_ALPHA  0.1f

// 功率变化死区 (W): |ΔP| <= 该值认为功率不变, 防 ADC 噪声导致方向频繁切换
#define MPP_POWER_DEADBAND      0.2f

// 低功率禁止搜索: 输出功率低于该值 (W) 不进行 MPP 搜索,
// 空载/轻载输出不反映电源能力, 避免误判断 (同时防止空载把限制推上去)
#define MPP_POWER_MIN           5.0f

// -------------------------------- 内部状态 --------------------------------

static int32_t duty_limit = MPP_DUTY_INITIAL;   // 当前动态限制 (电压环限幅用)
static int8_t  direction = +1;                  // 扰动方向 (+1 增大限制, -1 减小)
static uint8_t step = MPP_STEP_INITIAL;         // 当前步长 (1 ~ MPP_STEP_INITIAL)
static float   power_filter = 0.0f;             // 输出功率滤波值
static float   power_prev = 0.0f;               // 上次有效功率 (P&O 比较基准)
static uint8_t first_sample = 1;                // 需要重新建立功率基线标记
static uint32_t last_update_tick = 0;           // 上次 P&O 步进时刻


// -------------------------------- 接口实现 --------------------------------

/**
 * 初始化: 限制回到初始值, 方向/步长/滤波/基线复位
 */
void BSP_PowerMPP_Init(void)
{
    duty_limit = MPP_DUTY_INITIAL;
    direction = +1;
    step = MPP_STEP_INITIAL;
    power_filter = 0.0f;
    power_prev = 0.0f;
    first_sample = 1;
    last_update_tick = HAL_GetTick();
}


/**
 * 获取当前动态限制 (供 BSP_VoltageLoop 替代 DUTY_MAX 使用)
 */
float BSP_PowerMPP_GetLimit(void)
{
    return (float)duty_limit;
}


/**
 * P&O MPP 跟踪单步 (在 ADC DMA 回调里调用, 但步进只每 MPP_UPDATE_INTERVAL_MS 一次)
 *
 * @param vout 当前输出电压 (帧平均)
 * @param iout 当前输出电流 (帧平均)
 *
 * 每个更新周期:
 *   1. 滤波输出功率; 若过低 (空载/轻载) 则不做任何扰动, 保持当前限制
 *   2. 功率恢复后先重建基线 (首样本不扰动), 避免基于过期基准误判
 *   3. 比较滤波功率与上次有效功率:
 *        ΔP < -死区 -> 越过最大功率点: 反向 + 步长减半
 *        ΔP > +死区 -> 功率上升: 保持方向
 *        其余        -> 功率不变: 保持方向与步长
 *   4. 沿方向施加 step, 限幅 [MPP_DUTY_MIN, MPP_DUTY_MAX]
 */
void BSP_PowerMPP_Update(float vout, float iout)
{
    float pout = vout * iout;
    float dp;

    // 输出功率一阶滤波 (每次调用都更新, 不依赖步进周期)
    power_filter += MPP_POWER_FILTER_ALPHA * (pout - power_filter);

    // P&O 步进不跟随 435Hz, 每 MPP_UPDATE_INTERVAL_MS 一次
    if(HAL_GetTick() - last_update_tick < MPP_UPDATE_INTERVAL_MS)
        return;
    last_update_tick = HAL_GetTick();

    // 低功率: 不搜索 (空载/轻载输出不反映电源能力), 保持当前限制;
    // 置基线标记, 待功率恢复后重建基线再开始扰动
    if(power_filter < MPP_POWER_MIN)
    {
        first_sample = 1;
        return;
    }

    // 功率首次超过阈值: 建立基线, 本周期不扰动
    if(first_sample)
    {
        power_prev = power_filter;
        first_sample = 0;
        return;
    }

    // ---- P&O 核心: 用上次扰动的结果做判断 ----
    dp = power_filter - power_prev;
    if(dp < -MPP_POWER_DEADBAND)
    {
        // 功率下降: 越过最大功率点 -> 反向 + 减半步长
        direction = -direction;
        step = (uint8_t)(step / 2);
        if(step < MPP_STEP_MIN)
            step = MPP_STEP_MIN;
    }
    else if(dp > MPP_POWER_DEADBAND)
    {
        // 功率上升: 沿当前方向继续 (步长不变)
    }
    // |dp| <= 死区: 功率不变, 保持方向与步长

    power_prev = power_filter;

    // 施加扰动: 更新动态限制并限幅到安全范围
    duty_limit += direction * step;
    if(duty_limit > MPP_DUTY_MAX)
        duty_limit = MPP_DUTY_MAX;
    if(duty_limit < MPP_DUTY_MIN)
        duty_limit = MPP_DUTY_MIN;
}
