#include "BSP_PWM.h"
#include "main.h"
#include "tim.h"


void BSP_PWM_Init() {
    // 计数器清0
    __HAL_TIM_SET_COUNTER(&htim3,0);
    __HAL_TIM_SET_COUNTER(&htim16,0);

    // 启动 PWM 输出
    HAL_TIM_PWM_Start(&htim3,TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim16,TIM_CHANNEL_1);
}
