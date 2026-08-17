#ifndef PWRCTL_DUTY_LIMIT_LEARN_H
#define PWRCTL_DUTY_LIMIT_LEARN_H

/**
 * 动态 PWM 最大限制学习 (BSP_DutyLimitLearn)
 *
 * 升压 PWM 为反向控制: duty 增大 -> TIM CCR 减小 -> 升压能力增强。
 * 电压环原固定 DUTY_MAX=185, 对不同输入电源能力不合理:
 *   弱电源可能撑不到那么高, 强电源又可能被过早限制。
 *
 * 本模块自动学习当前电源/功率级合适的最大 duty 限制,
 * 状态机 SEARCH -> BACKOFF -> LOCK:
 *   SEARCH  周期性逐步放宽限制, 记录实际输出功率最高的工作点
 *          (最佳限制取被优化的 duty_limit 而非电压环实际需求,
 *           避免回退后限制低于工作点; 含死区/连续回落确认)
 *          Pout < POWER_LEARN_MIN_POWER_DEFAULT 时禁止学习
 *          (空载/轻载不做判断, 保持当前限制)
 *   BACKOFF 确认过峰后回退到最佳 duty 并留裕量
 *   LOCK    锁定最终限制, 保证 CCR 不再跳变;
 *           冷却期后检测负载变化 (功率增 1.2x 或 vout 跟不上参考)
 *           -> 以当前 duty_limit 为新起点重新 SEARCH, 不恢复起点
 *
 * 只输出动态限制 (BSP_DutyLimitLearn_GetLimit), 不直接控制 PWM;
 * 由 BSP_VoltageLoop 用它替代原 DUTY_MAX 限幅。
 */

void BSP_DutyLimitLearn_Init(void);
void BSP_DutyLimitLearn_Update(float vout, float iout, float current_duty);
float BSP_DutyLimitLearn_GetLimit(void);

#endif // PWRCTL_DUTY_LIMIT_LEARN_H
