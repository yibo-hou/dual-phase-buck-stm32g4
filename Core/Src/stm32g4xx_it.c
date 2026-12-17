#include "main.h"
#include "stm32g4xx_it.h"
/* USER CODE BEGIN Includes */
#include "power_control.h"
/* USER CODE END Includes */

void NMI_Handler(void)
{
    /* USER CODE BEGIN NonMaskableInt_IRQn 0 */
    Control_EmergencyOff();
    /* USER CODE END NonMaskableInt_IRQn 0 */
    while (1) { }
}
void HardFault_Handler(void)
{
    /* USER CODE BEGIN HardFault_IRQn 0 */
    Control_EmergencyOff();
    /* USER CODE END HardFault_IRQn 0 */
    while (1) { }
}
void MemManage_Handler(void)
{
    /* USER CODE BEGIN MemoryManagement_IRQn 0 */
    Control_EmergencyOff();
    /* USER CODE END MemoryManagement_IRQn 0 */
    while (1) { }
}
void BusFault_Handler(void)
{
    /* USER CODE BEGIN BusFault_IRQn 0 */
    Control_EmergencyOff();
    /* USER CODE END BusFault_IRQn 0 */
    while (1) { }
}
void UsageFault_Handler(void)
{
    /* USER CODE BEGIN UsageFault_IRQn 0 */
    Control_EmergencyOff();
    /* USER CODE END UsageFault_IRQn 0 */
    while (1) { }
}
void SVC_Handler(void) { }
void DebugMon_Handler(void) { }
void PendSV_Handler(void) { }
void SysTick_Handler(void) { HAL_IncTick(); }
