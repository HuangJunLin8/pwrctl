#ifndef PWRCTL_BSP_VOLTAGELOOP_H
#define PWRCTL_BSP_VOLTAGELOOP_H

#include <stdbool.h>

void BSP_VoltageLoop_Init(void);
void BSP_VoltageLoop_Update(float vout, float iout);
float BSP_VoltageLoop_GetSetpoint(void);
bool  BSP_VoltageLoop_IsSettled(void);

#endif //PWRCTL_BSP_VOLTAGELOOP_H
