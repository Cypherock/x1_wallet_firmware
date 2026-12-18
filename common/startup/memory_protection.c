/**
 * @file    memory_protection.c
 * @author  Cypherock X1 Team
 * @brief   Stack protector canary and MPU configuration
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 *target=_blank>https://mitcc.org/</a>
 *
 ******************************************************************************
 * @attention
 *
 * (c) Copyright 2026 by HODL TECH PTE LTD
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject
 * to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR
 * ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 *
 * "Commons Clause" License Condition v1.0
 *
 * The Software is provided to you by the Licensor under the License,
 * as defined below, subject to the following condition.
 *
 * Without limiting other conditions in the License, the grant of
 * rights under the License will not include, and the License does not
 * grant to you, the right to Sell the Software.
 *
 * For purposes of the foregoing, "Sell" means practicing any or all
 * of the rights granted to you under the License to provide to third
 * parties, for a fee or other consideration (including without
 * limitation fees for hosting or consulting/ support services related
 * to the Software), a product or service whose value derives, entirely
 * or substantially, from the functionality of the Software. Any license
 * notice or attribution required by the License must also include
 * this Commons Clause License Condition notice.
 *
 * Software: All X1Wallet associated files.
 * License: MIT
 * Licensor: HODL TECH PTE LTD
 *
 ******************************************************************************
 */

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

#include "memory_protection.h"

#include <stdint.h>

#if USE_SIMULATOR == 0
#include "board.h"
#include "rand.h"
#include "stm32l4xx_hal.h"
#endif

/*****************************************************************************
 * EXTERN VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * PRIVATE MACROS AND DEFINES
 *****************************************************************************/

/// Functions that run while the canary changes, or after it was found broken,
/// must not check it themselves
#define NO_STACK_PROTECTOR __attribute__((optimize("no-stack-protector")))

/*****************************************************************************
 * PRIVATE TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * STATIC FUNCTION PROTOTYPES
 *****************************************************************************/

/*****************************************************************************
 * STATIC VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL VARIABLES
 *****************************************************************************/

#if USE_SIMULATOR == 0
/// Canary read by -fstack-protector code. Starts as a fixed value for the code
/// that runs before the TRNG is ready and is then replaced by a random one.
uintptr_t __stack_chk_guard = 0x5a3c96e1;
#endif

/*****************************************************************************
 * STATIC FUNCTIONS
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTIONS
 *****************************************************************************/

#if USE_SIMULATOR == 0
NO_STACK_PROTECTOR __attribute__((noreturn)) void __stack_chk_fail(void) {
  // the stack is corrupt: don't return or log through it, just record the
  // cause for the next boot and reset
  __disable_irq();
  WRITE_REG(RTC->BKP1R, STACK_SMASH_FAULT_MARKER);
  BSP_reset();
  while (1) {
  }
}

NO_STACK_PROTECTOR void stack_guard_init(void) {
  uint32_t guard = 0;
  // a zero byte stops string-copy overflows short of the canary, so a guard
  // with one is fine; an all-zero guard is not
  while (0 == guard) {
    guard = random32();
  }
  __stack_chk_guard = guard;
}

void mpu_init(void) {
  MPU_Region_InitTypeDef region = {0};

  HAL_MPU_Disable();

  // SRAM1 (96K) and the SRAM2 alias right after it, as one 128K region
  region.Enable = MPU_REGION_ENABLE;
  region.Number = MPU_REGION_NUMBER0;
  region.BaseAddress = SRAM1_BASE;
  region.Size = MPU_REGION_SIZE_128KB;
  region.SubRegionDisable = 0x00;
  region.TypeExtField = MPU_TEX_LEVEL0;
  region.AccessPermission = MPU_REGION_FULL_ACCESS;
  region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  region.IsCacheable = MPU_ACCESS_CACHEABLE;
  region.IsBufferable = MPU_ACCESS_BUFFERABLE;
  HAL_MPU_ConfigRegion(&region);

  // SRAM2 (32K) at its own address
  region.Number = MPU_REGION_NUMBER1;
  region.BaseAddress = SRAM2_BASE;
  region.Size = MPU_REGION_SIZE_32KB;
  HAL_MPU_ConfigRegion(&region);

  // MemManage reports violations itself instead of escalating to HardFault
  SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk;
  // every address not covered above keeps the default memory map
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}
#else
void stack_guard_init(void) {
}

void mpu_init(void) {
}
#endif /* USE_SIMULATOR == 0 */
