#include "BSP_VoltageLoop.h"
#include "BSP_DutyLimitLearn.h"
#include "tim.h"
#include "main.h"

// -------------------------------- 环路参数 --------------------------------

// 目标电压 (V), 第一步固定 9V; 改电压只需改这里
#define VOLTAGE_SETPOINT        14.0f

// 增量式 PI 增益 (单位: 占空比计数 / V, 每步), 控制频率 ~435Hz (DMA回调)
// 值越大响应越快, 过大会震荡; 由实测调优
#define VOLTAGE_LOOP_KP         6.0f
#define VOLTAGE_LOOP_KI         2.0f

// 恒流设定 (A), 硬编码; 电流过限时电压参考被压低 (CC), 电流不足时恢复设定电压 (CV)
#define CURRENT_SETPOINT        6.0f

// 电流环增量式 PI 增益 (单位: V/A/步), 控制频率 ~435Hz
// 输出是"电压参考修正量" (V), 经钳位后作为电压环目标; 值由实测调优
#define CURRENT_LOOP_KP         0.5f
#define CURRENT_LOOP_KI         0.3f

// TIM3 周期 (ARR), 与 CubeMX 配置一致
#define TIM3_PERIOD             265

// 反向占空比限幅: duty = TIM3_PERIOD - pulse
//   duty 越小 -> pulse 越大 -> 输出越接近输入 (安全下限)
//   duty 越大 -> pulse 越小 -> 输出电压越高
#define DUTY_MIN                5       // pulse≈260, 输出≈输入 (软启动起点)

// 原固定上限, 现由 BSP_DutyLimitLearn 动态学习替代 (学习模块硬上限 220);
// 保留作参考 (强电源 + 重载时动态限制可越过此值, 弱电源会自动更低)
#define DUTY_MAX                185

// 软启动: 参考电压从 0 斜坡到设定值, 每步增量 (200 步 ≈ 0.46s 爬满)
#define SOFT_START_STEP         (VOLTAGE_SETPOINT / 200.0f)


// -------------------------------- 内部状态 --------------------------------

static float v_setpoint = VOLTAGE_SETPOINT;  // 目标电压
static float v_ref = 0.0f;                    // 斜坡参考电压 (软启动)
static float v_err_prev = 0.0f;               // 上次电压误差

// 电流环状态
static float current_setpoint = CURRENT_SETPOINT;  // 目标电流
static float v_ref_i = 0.0f;                       // 电流环输出的电压参考 (限幅 [0, v_ref])
static float i_err_prev = 0.0f;                    // 上次电流误差
static float duty = DUTY_MIN;                 // 反向占空比 (float 累加器, 兼做积分)
                                              // 必须用 float: int16 会把 |KI*e|<1 的增量截成0,
                                              // 留下 ~0.5V 稳态误差 (KI=2 时误差<0.5V 即停摆)
static uint8_t soft_start_done = 0;           // 软启动是否完成


// -------------------------------- 接口实现 --------------------------------

/**
 * 电压环初始化
 *
 * 必须在 BSP_ADC_Init() (启动 DMA) 之前调用, 防止首个 DMA 回调抢先跑。
 * 上电立即写入安全低占空比 (pulse 大), 再随软启动斜坡升压。
 */
void BSP_VoltageLoop_Init(void)
{
    v_ref = 0.0f;
    v_err_prev = 0.0f;
    v_ref_i = 0.0f;
    i_err_prev = 0.0f;
    duty = DUTY_MIN;
    soft_start_done = 0;

    // PWM 启动前先落到低输出 (duty 最小 -> pulse 最大)
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (uint32_t)(TIM3_PERIOD - duty));
}


/**
 * 电压/电流环单步更新 (在 ADC DMA 回调里调用, 每 ~2.3ms 一次)
 *
 * @param vout 当前输出电压 (帧平均, 未做显示低通, 避免环路延迟)
 * @param iout 当前输出电流 (帧平均, 同上)
 *
 * CC/CV 恒流优先 (参考项目 PID.c 的"参考调制法"):
 *   电流环输出 = 电压参考修正量 v_ref_i (增量式 PI, float 累加),
 *   限幅 [0, v_ref] 即自动切换模式:
 *     电流不足 -> v_ref_i 顶到设定电压 -> CV 恒压
 *     电流过限 -> v_ref_i 被拉低     -> CC 恒流
 *   电压环再稳压到 v_ref_i; 限幅即抗积分饱和。
 */
void BSP_VoltageLoop_Update(float vout, float iout)
{
    float i_err, v_err;

    // 软启动: 参考电压斜坡爬升 (兼作电流环参考上限)
    if(!soft_start_done)
    {
        v_ref += SOFT_START_STEP;
        if(v_ref >= v_setpoint)
        {
            v_ref = v_setpoint;
            soft_start_done = 1;
        }
    }

    // ---- 电流环 (内环, 恒流优先) ----
    i_err = current_setpoint - iout;
    v_ref_i += CURRENT_LOOP_KP * (i_err - i_err_prev) + CURRENT_LOOP_KI * i_err;
    // 限幅 [0, v_ref] = 抗积分饱和 + CC/CV 自动切换
    if(v_ref_i > v_ref) v_ref_i = v_ref;
    if(v_ref_i < 0.0f)  v_ref_i = 0.0f;
    i_err_prev = i_err;

    // ---- 电压环 (外环): 稳压到电流限幅后的参考 ----
    v_err = v_ref_i - vout;

    // 增量式 PI (float 累加, 消除积分截断死区)
    duty += VOLTAGE_LOOP_KP * (v_err - v_err_prev) + VOLTAGE_LOOP_KI * v_err;

    // 限幅 (兼做抗积分饱和)
    // 下限固定 DUTY_MIN; 上限改用动态学习限制 (替代原固定 DUTY_MAX)
    if(duty < DUTY_MIN) duty = DUTY_MIN;
    if(duty > BSP_DutyLimitLearn_GetLimit()) duty = BSP_DutyLimitLearn_GetLimit();

    v_err_prev = v_err;

    // 写回 TIM3: pulse = PERIOD - duty (duty 越大 -> pulse 越小 -> 电压越高)
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (uint32_t)(TIM3_PERIOD - duty));
}


/**
 * 获取目标电压
 */
float BSP_VoltageLoop_GetSetpoint(void)
{
    return v_setpoint;
}


/**
 * 获取当前反向占空比 (电压环输出, 已限幅)
 * 供 BSP_DutyLimitLearn 判断电压环是否顶到限制
 */
float BSP_VoltageLoop_GetDuty(void)
{
    return duty;
}


/**
 * 获取电流环电压参考 v_ref_i (CC/CV 切换后的实际电压目标)
 * 供 BSP_DutyLimitLearn 判断输出电压是否跟不上参考 (LOCK 重新学习条件 2)
 * 只读, 不影响环路
 */
float BSP_VoltageLoop_GetVRefI(void)
{
    return v_ref_i;
}


/**
 * 软启动是否完成 (参考电压是否已爬满到目标)
 */
bool BSP_VoltageLoop_IsSettled(void)
{
    return soft_start_done != 0;
}
