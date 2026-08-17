#ifndef PWRCTL_BSP_VOLTAGELOOP_H
#define PWRCTL_BSP_VOLTAGELOOP_H

#include <stdbool.h>

void BSP_VoltageLoop_Init(void);
void BSP_VoltageLoop_Update(float vout, float iout);
float BSP_VoltageLoop_GetSetpoint(void);
bool  BSP_VoltageLoop_IsSettled(void);
float BSP_VoltageLoop_GetDuty(void);     // 当前反向占空比 (电压环输出, 已限幅)

#endif //PWRCTL_BSP_VOLTAGELOOP_H
