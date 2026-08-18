#ifndef PWRCTL_POWER_MPP_H
#define PWRCTL_POWER_MPP_H

/**
 * 动态功率限制 MPP 跟踪 (BSP_PowerMPP)
 *
 * 基于 P&O (扰动观察法) 的最大功率点跟踪, 用于 DC-DC 电源动态限制
 * 最大输出功率 (适配不同输入电源的能力, 替代原固定 DUTY_MAX=185)。
 *
 * 升压 PWM 为反向控制: duty 增大 -> TIM CCR 减小 -> 升压能力增强。
 * 电压环原固定 DUTY_MAX, 对不同输入电源能力不合理; 本模块输出动态
 * duty_limit, 电压环按 duty = MIN(环路输出, duty_limit) 限幅。
 *
 * 核心 (每个更新周期执行一次):
 *   扰动 duty_limit, 观察输出功率 Pout = vout * iout 的变化:
 *     功率上升 -> 保持当前扰动方向 (步长不变)
 *     功率下降 -> 认为越过最大功率点, 反转方向, 步长减半
 *     功率不变 -> 保持方向与步长
 *   变步长: 初始大步快速找最大功率区域, 每次反向减半, 最低 1。
 *
 * 持续运行, 不锁定: 负载/电源能力变化时自动重新跟踪 (无需 relearn 机制)。
 *
 * 保护:
 *   - 功率一阶滤波 + 变化死区, 避免 ADC 噪声导致方向频繁切换
 *   - 输出功率过低 (空载/轻载) 不搜索, 避免误判断
 *   - duty_limit 限制在 [MPP_DUTY_MIN, MPP_DUTY_MAX]
 *
 * 只输出动态限制 (BSP_PowerMPP_GetLimit), 不直接控制 PWM;
 * 由 BSP_VoltageLoop 用它替代原 DUTY_MAX 限幅。
 */

void BSP_PowerMPP_Init(void);
void BSP_PowerMPP_Update(float vout, float iout);
float BSP_PowerMPP_GetLimit(void);

#endif // PWRCTL_POWER_MPP_H
