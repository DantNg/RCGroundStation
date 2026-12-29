/* One include for the HAL of the target MCU: F401 (board v1.5) or F722 (board v1-flip, BOARD_V1F). */
#pragma once
#ifdef BOARD_V1F
#include "stm32f7xx.h"
#include "stm32f7xx_hal.h"
#else
#include "stm32f4xx.h"
#include "stm32f4xx_hal.h"
#endif
