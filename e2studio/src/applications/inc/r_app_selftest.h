/*******************************************************************************************************************//**
 * @file r_app_selftest.h
 * @brief Lightweight on-target C self-tests for pure logic (CRC, GENIE parser, storage validation, state machine, rule compare).
 *
 * @details Invoked by the Diagnostics System Check; no Flash write/erase and no relay drive. Traceability: D1-TEST-001.
 **********************************************************************************************************************/

#ifndef R_APP_SELFTEST_H_
#define R_APP_SELFTEST_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** D1-TEST-001: run all pure-logic self-tests; logs each result and returns true when all pass. */
bool R_APP_SelfTest_Run(void);

/** D1-SM-004: state-machine transition-table self-test implemented inside r_app_state_machine.c. */
bool R_APP_SM_SelfTest(void);

/** D1-PLC-002: rule compare/AND helper self-test implemented inside r_app_engine.c. */
bool R_APP_Engine_SelfTest(void);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_SELFTEST_H_ */
