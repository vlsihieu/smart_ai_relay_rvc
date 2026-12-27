/*******************************************************************************************************************//**
 * @file r_app_selftest.c
 * @brief On-target pure-logic self-tests (D1-TEST-001).
 **********************************************************************************************************************/

#include <stddef.h>
#include <string.h>
#include "r_app_selftest.h"
#include "r_app_storage.h"
#include "r_app_genie.h"
#include "r_genie_protocol.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static uint8_t  s_genie_buf[16];
static uint16_t s_genie_len;
static uint32_t s_genie_frames;

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/
static void selftest_genie_cb(uint8_t const * payload, uint16_t length, void * p_context)
{
    (void) p_context;
    s_genie_len = (length <= sizeof(s_genie_buf)) ? length : (uint16_t) sizeof(s_genie_buf);
    if (s_genie_len > 0U)
    {
        (void) memcpy(s_genie_buf, payload, (size_t) s_genie_len);
    }
    s_genie_frames++;
}

static bool selftest_crc(void)
{
    static char const vector[] = "123456789";
    return (0xCBF43926UL == R_APP_Storage_Crc32((uint8_t const *) vector, 9U));
}

static bool selftest_genie(void)
{
    r_genie_parser_t parser;
    uint8_t const    good[] = { R_GENIE_PROTO_STX, 'A', 'B', '8', '3', R_GENIE_PROTO_ETX };
    uint8_t const    bad[]  = { R_GENIE_PROTO_STX, 'A', 'B', '0', '0', R_GENIE_PROTO_ETX };
    bool             ok = true;
    uint32_t         i;

    s_genie_len    = 0U;
    s_genie_frames = 0U;
    R_GENIE_Proto_Init(&parser);
    for (i = 0U; i < (uint32_t) sizeof(good); i++)
    {
        bool const done = R_GENIE_Proto_FeedByte(&parser, good[i], selftest_genie_cb, NULL);
        if ((i + 1U) == (uint32_t) sizeof(good))
        {
            ok = ok && done && (2U == s_genie_len) && (1U == s_genie_frames) &&
                 ('A' == s_genie_buf[0]) && ('B' == s_genie_buf[1]);
        }
    }
    R_GENIE_Proto_Init(&parser);
    for (i = 0U; i < (uint32_t) sizeof(bad); i++)
    {
        (void) R_GENIE_Proto_FeedByte(&parser, bad[i], selftest_genie_cb, NULL);
    }
    ok = ok && (1U == s_genie_frames); /* bad frame dropped */
    return ok;
}

static bool selftest_storage_validate(void)
{
    static r_app_storage_program_blob_t  prog;
    static r_app_storage_settings_blob_t set;
    bool ok = true;
    uint32_t i;

    (void) memset(&prog, 0, sizeof(prog));
    (void) memset(&set, 0, sizeof(set));
    for (i = 0U; i < R_APP_MAX_AI_RULES; i++)
    {
        prog.ai_rule[i].min_count     = 1U;
        prog.ai_rule[i].pulse_ms      = 500U;
        prog.ai_rule[i].action        = R_AI_RULE_ACTION_FOLLOW;
        prog.ai_rule[i].compare_op    = (uint8_t) R_RULE_CMP_NONE;
        prog.ai_rule[i].and_mask      = 0U;
    }
    (void) snprintf(set.device_name, sizeof(set.device_name), "TEST");
    for (i = 0U; i < R_APP_RELAY_COUNT; i++)
    {
        (void) snprintf(set.relay_name[i], sizeof(set.relay_name[i]), "R%u", (unsigned int) (i + 1U));
        set.relay_pulse_ms[i] = 500U;
    }

    ok = ok && R_APP_Storage_ValidateProgramBlob(&prog);
    ok = ok && R_APP_Storage_ValidateSettingsBlob(&set);
    prog.ai_rule[0].relay = R_APP_RELAY_COUNT;
    ok = ok && (!R_APP_Storage_ValidateProgramBlob(&prog));
    prog.ai_rule[0].relay = 0U;
    prog.ai_rule[0].compare_op = (uint8_t) R_RULE_CMP_COUNT;
    ok = ok && (!R_APP_Storage_ValidateProgramBlob(&prog));
    prog.ai_rule[0].compare_op = (uint8_t) R_RULE_CMP_NONE;
    set.device_name[0] = '\0';
    ok = ok && (!R_APP_Storage_ValidateSettingsBlob(&set));
    set.device_name[0] = 'T';
    return ok;
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/
/*******************************************************************************************************************//**
 * @brief Runs the on-target pure-logic self-tests and logs PASS/FAIL per section.
 **********************************************************************************************************************/

bool R_APP_SelfTest_Run(void)
{
    bool ok = true;
    bool r;

    r  = selftest_crc();
    ok = ok && r;
    APP_PRINT("[D1][TEST] CRC32 known vector: %s\r\n", r ? "PASS" : "FAIL");

    r  = selftest_genie();
    ok = ok && r;
    APP_PRINT("[D1][TEST] GENIE parser framing/checksum: %s\r\n", r ? "PASS" : "FAIL");

    r  = selftest_storage_validate();
    ok = ok && r;
    APP_PRINT("[D1][TEST] Storage blob validation: %s\r\n", r ? "PASS" : "FAIL");

    r  = R_APP_SM_SelfTest();
    ok = ok && r;
    APP_PRINT("[D1][TEST] State machine transitions: %s\r\n", r ? "PASS" : "FAIL");

    r  = R_APP_Engine_SelfTest();
    ok = ok && r;
    APP_PRINT("[D1][TEST] PLC compare/AND helpers: %s\r\n", r ? "PASS" : "FAIL");

    r  = R_APP_Genie_SelfTest();
    ok = ok && r;
    APP_PRINT("[D1][TEST] GENIE dispatcher/encoders (D1-PROTO-004): %s\r\n", r ? "PASS" : "FAIL");

    return ok;
}
