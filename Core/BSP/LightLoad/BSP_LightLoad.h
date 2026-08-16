#ifndef PWRCTL_BSP_LIGHTLOAD_H
#define PWRCTL_BSP_LIGHTLOAD_H

#include <stdbool.h>
#include <stdint.h>

// 轻载参数 (BSP 配置, 后续可由 CLI 调整)
typedef struct {
    float    current_threshold;       // 进入轻载的电流阈值 (A)
    float    voltage_window;          // 电压稳定窗口 (V), 兼作空闲保持带/跌落退出阈值
    uint16_t enter_time_ms;           // 满足条件持续多久进入轻载 (ms)
    float    exit_current_threshold;  // 退出轻载的电流阈值 (A)
} LightLoad_Config_t;

void BSP_LightLoad_Init(void);
void BSP_LightLoad_Update(float vout, float iout);   // 状态机 + PWM 门控, 每控制周期调用
bool BSP_LightLoad_IsPwmActive(void);                // true=正常闭环(应调环路); false=轻载空闲(冻结环路)

// CLI 预留: 改参数入口 (NULL 则忽略)
void BSP_LightLoad_SetConfig(const LightLoad_Config_t *cfg);
const LightLoad_Config_t* BSP_LightLoad_GetConfig(void);

#endif //PWRCTL_BSP_LIGHTLOAD_H
