/* The whole firmware of the radio pod, compiled from the real sources against pod_hal.h. */
#define SIM_POD_IMAGE
#include "pod_hal.h"

#include <stdio.h>

#ifdef _WIN32
#define SIM_EXPORT __declspec(dllexport)
#else
#define SIM_EXPORT __attribute__((visibility("default")))
#endif

sim_pod_t* sim;
unsigned sim_spins;
USART_TypeDef sim_usart1;
IWDG_TypeDef sim_iwdg;
SysTick_Type sim_systick;
GPIO_TypeDef sim_gpioa;
I2C_HandleTypeDef hi2c2;
TIM_HandleTypeDef htim2;
USBD_HandleTypeDef hUsbDeviceFS;

#define main sim_pod_main
#include "Core/Src/main.c"
#undef main
#include "Core/Src/radio.c"

SIM_EXPORT void sim_pod_run(sim_pod_t* pod) {
    sim = pod;
    sim_pod_main();
}
SIM_EXPORT void sim_pod_uart(uint8_t byte) {
    sim_usart1.SR = USART_SR_RXNE;
    sim_usart1.DR = byte;
    USART1_IRQHandler();
}
SIM_EXPORT unsigned sim_pod_rear(void) { return rear.percent | rear.queue << 8U | rear.unread << 16U; }
SIM_EXPORT void sim_pod_dio1(void) { e22_demo_dio1_interrupt_callback(); }
