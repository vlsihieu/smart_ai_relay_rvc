/*******************************************************************************************************************//**
 * @file r_app_state_machine.c
 * @brief Central application lifecycle state machine implementation (bare-metal, state-table driven).
 *
 * @details
 *  Traceability: [D1-SM-001] init, [D1-SM-002] event transition table, [D1-SM-003] runtime sync/publish,
 *  [D1-SM-004] getters/names. All transitions are explicit and logged with `[D1][SM]`.
 **********************************************************************************************************************/

#include <stddef.h>
#include "r_app_state_machine.h"
#include "r_app_selftest.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Macro definitions
 **********************************************************************************************************************/
#define R_APP_SM_INVALID   ((r_app_sm_state_t) 0xFF)

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static r_app_sm_state_t s_state      = R_APP_SM_BOOT;
static r_app_sm_state_t s_prev_state = R_APP_SM_BOOT;
static uint32_t         s_transitions;
static char const *     s_last_reason = "boot";

/* Transition table: rows = current state, columns = event. R_APP_SM_INVALID = rejected event. */
static r_app_sm_state_t const s_transition_table[R_APP_SM_STATE_COUNT][R_APP_SM_EVT_COUNT] =
{
    /* state: BOOT */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INIT,    /* INIT_START */
        R_APP_SM_INVALID, /* INIT_DONE */
        R_APP_SM_INVALID, /* SAFE_ENTER */
        R_APP_SM_INVALID, /* SAFE_EXIT */
        R_APP_SM_ERROR,   /* ERROR */
        R_APP_SM_RESET    /* RESET_REQ */
    },
    /* state: INIT */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INVALID, /* INIT_START */
        R_APP_SM_RUN,     /* INIT_DONE */
        R_APP_SM_INVALID, /* SAFE_ENTER */
        R_APP_SM_INVALID, /* SAFE_EXIT */
        R_APP_SM_ERROR,   /* ERROR */
        R_APP_SM_RESET    /* RESET_REQ */
    },
    /* state: RUN */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INVALID, /* INIT_START */
        R_APP_SM_INVALID, /* INIT_DONE */
        R_APP_SM_SAFE,    /* SAFE_ENTER */
        R_APP_SM_INVALID, /* SAFE_EXIT */
        R_APP_SM_ERROR,   /* ERROR */
        R_APP_SM_RESET    /* RESET_REQ */
    },
    /* state: SAFE */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INVALID, /* INIT_START */
        R_APP_SM_INVALID, /* INIT_DONE */
        R_APP_SM_INVALID, /* SAFE_ENTER */
        R_APP_SM_RUN,     /* SAFE_EXIT */
        R_APP_SM_ERROR,   /* ERROR */
        R_APP_SM_RESET    /* RESET_REQ */
    },
    /* state: ERROR */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INVALID, /* INIT_START */
        R_APP_SM_INVALID, /* INIT_DONE */
        R_APP_SM_INVALID, /* SAFE_ENTER */
        R_APP_SM_INVALID, /* SAFE_EXIT */
        R_APP_SM_INVALID, /* ERROR */
        R_APP_SM_RESET    /* RESET_REQ */
    },
    /* state: RESET */
    {
        R_APP_SM_INVALID, /* NONE */
        R_APP_SM_INIT,    /* INIT_START (only after fresh Init/reboot) */
        R_APP_SM_INVALID, /* INIT_DONE */
        R_APP_SM_INVALID, /* SAFE_ENTER */
        R_APP_SM_INVALID, /* SAFE_EXIT */
        R_APP_SM_INVALID, /* ERROR */
        R_APP_SM_INVALID  /* RESET_REQ */
    }
};

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/
static void r_app_sm_publish(r_app_snapshot_t * snap)
{
    if (NULL != snap)
    {
        snap->app_state            = s_state;
        snap->app_prev_state       = s_prev_state;
        snap->app_transition_count = s_transitions;
    }
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/
/*******************************************************************************************************************//**
 * @brief Initializes the application state machine in the snapshot.
 **********************************************************************************************************************/

void R_APP_SM_Init(r_app_snapshot_t * snap)
{
    s_state       = R_APP_SM_BOOT;
    s_prev_state  = R_APP_SM_BOOT;
    s_transitions = 0U;
    s_last_reason = "boot";

    r_app_sm_publish(snap);
    APP_PRINT("[D1][SM] init state=%s\r\n", R_APP_SM_StateName(s_state));
}

/*******************************************************************************************************************//**
 * @brief Attempts a state transition for the event; returns false when the transition is illegal.
 **********************************************************************************************************************/

bool R_APP_SM_Transition(r_app_sm_event_t event, char const * reason)
{
    r_app_sm_state_t next;

    if (event >= R_APP_SM_EVT_COUNT)
    {
        return false;
    }

    next = s_transition_table[s_state][event];
    if (R_APP_SM_INVALID == next)
    {
        APP_PRINT("[D1][SM] rejected %s in state=%s\r\n",
                  R_APP_SM_EventName(event), R_APP_SM_StateName(s_state));
        return false;
    }
    if (next == s_state)
    {
        return true;
    }

    s_prev_state = s_state;
    s_state      = next;
    s_transitions++;
    s_last_reason = (NULL != reason) ? reason : "-";
    APP_PRINT("[D1][SM] %s -> %s (%s) count=%lu\r\n",
              R_APP_SM_StateName(s_prev_state),
              R_APP_SM_StateName(s_state),
              s_last_reason,
              (unsigned long) s_transitions);
    return true;
}

/*******************************************************************************************************************//**
 * @brief Synchronizes snapshot state fields with the state machine (SAFE enter/exit).
 **********************************************************************************************************************/

void R_APP_SM_Sync(r_app_snapshot_t * snap)
{
    if (NULL != snap)
    {
        /* Safety mode only maps RUN <-> SAFE; INIT/ERROR/RESET stay controlled by explicit events. */
        if (s_state == R_APP_SM_RUN)
        {
            if (snap->safety_active)
            {
                (void) R_APP_SM_Transition(R_APP_SM_EVT_SAFE_ENTER, "safety_active");
            }
        }
        else if (s_state == R_APP_SM_SAFE)
        {
            if (!snap->safety_active)
            {
                (void) R_APP_SM_Transition(R_APP_SM_EVT_SAFE_EXIT, "safety_released");
            }
        }
        r_app_sm_publish(snap);
    }
}

/*******************************************************************************************************************//**
 * @brief Returns the current state-machine state.
 **********************************************************************************************************************/

r_app_sm_state_t R_APP_SM_GetState(void)
{
    return s_state;
}

/*******************************************************************************************************************//**
 * @brief Returns the previous state-machine state.
 **********************************************************************************************************************/

r_app_sm_state_t R_APP_SM_GetPrevState(void)
{
    return s_prev_state;
}

/*******************************************************************************************************************//**
 * @brief Returns the number of successful transitions since init.
 **********************************************************************************************************************/

uint32_t R_APP_SM_GetTransitionCount(void)
{
    return s_transitions;
}

/*******************************************************************************************************************//**
 * @brief Returns the name string for a state-machine state.
 **********************************************************************************************************************/

char const * R_APP_SM_StateName(r_app_sm_state_t state)
{
    switch (state)
    {
        case R_APP_SM_BOOT:  return "BOOT";
        case R_APP_SM_INIT:  return "INIT";
        case R_APP_SM_RUN:   return "RUN";
        case R_APP_SM_SAFE:  return "SAFE";
        case R_APP_SM_ERROR: return "ERROR";
        case R_APP_SM_RESET: return "RESET";
        case R_APP_SM_STATE_COUNT:
        default:             return "UNKNOWN";
    }
}

/*******************************************************************************************************************//**
 * @brief Returns the name string for a state-machine event.
 **********************************************************************************************************************/

char const * R_APP_SM_EventName(r_app_sm_event_t event)
{
    switch (event)
    {
        case R_APP_SM_EVT_NONE:       return "NONE";
        case R_APP_SM_EVT_INIT_START: return "INIT_START";
        case R_APP_SM_EVT_INIT_DONE:  return "INIT_DONE";
        case R_APP_SM_EVT_SAFE_ENTER: return "SAFE_ENTER";
        case R_APP_SM_EVT_SAFE_EXIT:  return "SAFE_EXIT";
        case R_APP_SM_EVT_ERROR:      return "ERROR";
        case R_APP_SM_EVT_RESET_REQ:  return "RESET_REQ";
        case R_APP_SM_EVT_COUNT:
        default:                      return "UNKNOWN";
    }
}

/*******************************************************************************************************************//**
 * @brief Returns true while the state machine is in the RUN state.
 **********************************************************************************************************************/

bool R_APP_SM_IsRunning(void)
{
    return (R_APP_SM_RUN == s_state) || (R_APP_SM_SAFE == s_state);
}

/*******************************************************************************************************************//**
 * @brief Runs state-machine transition self-tests.
 **********************************************************************************************************************/

bool R_APP_SM_SelfTest(void)
{
    r_app_sm_state_t const saved_state      = s_state;
    r_app_sm_state_t const saved_prev       = s_prev_state;
    uint32_t const         saved_count      = s_transitions;
    char const *           saved_reason     = s_last_reason;
    bool                   ok               = true;

    s_state       = R_APP_SM_BOOT;
    s_prev_state  = R_APP_SM_BOOT;
    s_transitions = 0U;

    ok = ok && (!R_APP_SM_Transition(R_APP_SM_EVT_INIT_DONE, "selftest-invalid"));
    ok = ok && R_APP_SM_Transition(R_APP_SM_EVT_INIT_START, "selftest");
    ok = ok && R_APP_SM_Transition(R_APP_SM_EVT_INIT_DONE, "selftest");
    ok = ok && (R_APP_SM_RUN == s_state);
    ok = ok && R_APP_SM_Transition(R_APP_SM_EVT_SAFE_ENTER, "selftest");
    ok = ok && (R_APP_SM_SAFE == s_state);
    ok = ok && R_APP_SM_Transition(R_APP_SM_EVT_SAFE_EXIT, "selftest");
    ok = ok && (R_APP_SM_RUN == s_state);
    ok = ok && R_APP_SM_Transition(R_APP_SM_EVT_RESET_REQ, "selftest");
    ok = ok && (R_APP_SM_RESET == s_state);
    ok = ok && (!R_APP_SM_Transition(R_APP_SM_EVT_INIT_DONE, "selftest-invalid"));
    ok = ok && (4U < s_transitions);

    s_state       = saved_state;
    s_prev_state  = saved_prev;
    s_transitions = saved_count;
    s_last_reason = saved_reason;
    return ok;
}
