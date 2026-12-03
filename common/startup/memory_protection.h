/**
 * @file    memory_protection.h
 * @author  Cypherock X1 Team
 * @brief   Stack protector canary
 * @copyright Copyright (c) 2026 HODL TECH PTE LTD
 * <br/> You may obtain a copy of license at <a href="https://mitcc.org/"
 * target=_blank>https://mitcc.org/</a>
 *
 */
#ifndef MEMORY_PROTECTION_H
#define MEMORY_PROTECTION_H

/*****************************************************************************
 * INCLUDES
 *****************************************************************************/

/*****************************************************************************
 * MACROS AND DEFINES
 *****************************************************************************/

/// RTC->BKP1R value that marks a stack smash detected by the canary check;
/// 0x01 to 0x06 and 0x0A are used by the assert and fault handlers
#define STACK_SMASH_FAULT_MARKER 0x0B

/*****************************************************************************
 * TYPEDEFS
 *****************************************************************************/

/*****************************************************************************
 * EXPORTED VARIABLES
 *****************************************************************************/

/*****************************************************************************
 * GLOBAL FUNCTION PROTOTYPES
 *****************************************************************************/

/**
 * @brief Replaces the build-time stack canary with a random one from the
 * TRNG. Must be called from main() once the RNG and the secure element are
 * initialised, and never from a function that returns afterwards: such a
 * function saved the old canary on entry and would fail its check on return.
 */
void stack_guard_init(void);

#endif /* MEMORY_PROTECTION_H */
