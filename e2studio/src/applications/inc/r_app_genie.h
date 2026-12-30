/*******************************************************************************************************************//**
 * @file r_app_genie.h
 * @brief GENIE PC-LINK command dispatcher + RS485/USB transport glue (D1-PROTO-004, D3-PROTO-004).
 *
 * @details
 *  Owns both transports as the sole poller (R_APP_Rs485_* at 19200 baud and R_APP_Usb_* raw tap) and maps
 *  GENIE ASCII commands (LR/LW, FR/FW, CR/CW, BR/BW, MR/ST/RU/CL/FC/MW/PA) onto the product snapshot,
 *  engine (via the runtime command queue), storage-independent RAM images and the RTC staging API.
 *  GENIE RUN-mode writes (LW/FW/CL/FC) are rejected with error '2' while a program is running and with
 *  error '3' in secret/maintenance mode (GENIE secret flag OR product SAFE state). No driver is called
 *  directly; all I/O goes through the R_APP_Rs485_* / R_APP_Usb_* application APIs.
 *  Ladder/function-block/coil images live in RAM for the session (the product program model is
 *  programs + AI/PLC rules + schedules); the GENIE password is RAM-only by design (schema v3 unchanged).
 **********************************************************************************************************************/

#ifndef R_APP_GENIE_H_
#define R_APP_GENIE_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/

#define R_APP_GENIE_BAUDRATE        (19200U) /**< GENIE PC-LINK line rate (GENIE_COMM.doc: 19200 8N1). */
#define R_APP_GENIE_TIMEOUT_MS      (400U)   /**< GENIE host response timeout; device side is frame based. */
#define R_APP_GENIE_POINTS_10       (1U)     /**< MW/MR points code: 10 points. */
#define R_APP_GENIE_POINTS_20       (2U)     /**< MW/MR points code: 20 points (default, 8 relays + 12 inputs). */

/***********************************************************************************************************************
 * Typedef definitions
 **********************************************************************************************************************/

/** Runtime status published for diagnostics/future UI. */
typedef struct st_r_app_genie_status
{
    bool     initialized;   /**< R_APP_Genie_Init() ran (at least the state machine is up). */
    bool     rs485_up;      /**< RS485 transport opened at 19200 baud. */
    bool     usb_up;        /**< USB CDC transport opened. */
    bool     running;       /**< A product program is running (GENIE RUN mode). */
    bool     secret_mode;   /**< Effective secret/maintenance mode (GENIE flag or product SAFE). */
    bool     has_password;  /**< A GENIE password has been set this session (RAM only). */
    uint8_t  points;        /**< MW points code: 1 = 10 points, 2 = 20 points. */
    uint32_t frames_rx;     /**< Valid GENIE request frames dispatched. */
    uint32_t frames_tx;     /**< Response/error frames sent. */
    uint32_t frames_error;  /**< Error frames sent (including malformed-frame '1' replies). */
} r_app_genie_status_t;

/***********************************************************************************************************************
 * Public function declarations
 **********************************************************************************************************************/

/** D1-PROTO-004: init parsers/state and open RS485 (19200) + USB transports. Non-fatal: returns true when at
 *  least one transport is up; the runtime keeps running either way. Must be called once from runtime init. */
bool R_APP_Genie_Init(void);

/** D1-PROTO-004: poll both transports once per runtime loop iteration and dispatch complete GENIE frames.
 *  The GENIE module is the sole caller of R_APP_Rs485_Process()/R_APP_Usb_Process() in the product app. */
void R_APP_Genie_Process(uint32_t elapsed_ms);

/** D1-PROTO-004: copy the current GENIE status (NULL out is tolerated). */
void R_APP_Genie_GetStatus(r_app_genie_status_t * p_status);

/** D1-PROTO-004: set the GENIE-module secret (maintenance) flag. Effective secret mode also follows the
 *  product SAFE state (snapshot safety_active), which cannot be cleared from here. */
void R_APP_Genie_SetSecretMode(bool secret);

/** D1-PROTO-004: effective secret mode (module flag OR product SAFE state). */
bool R_APP_Genie_IsSecretMode(void);

/** D1-PROTO-004/D1-TEST-001: pure-logic self-test of encoders + dispatcher guards/mapping (fake snapshot,
 *  no relay drive, no transport, no Flash). Invoked from the Diagnostics system check. */
bool R_APP_Genie_SelfTest(void);

#define R_APP_GENIE_LADDER_ELEM_LEN (35U) /**< Bytes per GENIE ladder page element block (3 rows x (4 TYNUM + V) + 4 outputs). */

/** Analog PV last written via GENIE BW G (counts clamped 0..4000; 0 when never written). */
int32_t R_APP_Genie_GetAnalogValue(void);

/** Copy a written ladder page (1..15) into p_elem[R_APP_GENIE_LADDER_ELEM_LEN]; false when never written or bad args. */
bool R_APP_Genie_GetLadderPage(uint32_t page, uint8_t * p_elem);

/** GENIE coil/contact state (TY 0=T, 1=C, 2=R, 3=G, 4=I, 5=Q, 6=M; num 1-based) for ladder evaluation. */
bool R_APP_Genie_GetCoilState(uint32_t ty_index, uint32_t num);

#ifdef __cplusplus
}
#endif

#endif /* R_APP_GENIE_H_ */
