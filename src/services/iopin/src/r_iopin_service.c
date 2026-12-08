/*******************************************************************************************************************//**
 * @file r_iopin_service.c
 * @brief Implementation of the non-blocking R_IOPIN_SVC 12-channel digital input service.
 *
 * @req RIOPIN-CR-019, RIOPIN-CR-020, RIOPIN-CR-021, RIOPIN-CR-022, RIOPIN-CR-023, RIOPIN-CR-024, RIOPIN-CR-025
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Includes
 **********************************************************************************************************************/
#include <stddef.h>
#include "r_iopin_service.h"

/***********************************************************************************************************************
 * Private function declarations
 **********************************************************************************************************************/
static uint16_t r_iopin_svc_apply_invert(uint16_t physical_mask, uint16_t invert_mask);

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/

/** [RIOPIN-CR-021] Persistent Smart Relay v2 pin configuration table for PC847 optocouplers X1..X12. */
static const r_iopin_pin_cfg_t g_r_iopin_svc_pin_cfg[R_IOPIN_ID_MAX] =
{
    [R_IOPIN_ID_X1]  = { .pin = R_IOPIN_SVC_X1_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X2]  = { .pin = R_IOPIN_SVC_X2_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X3]  = { .pin = R_IOPIN_SVC_X3_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X4]  = { .pin = R_IOPIN_SVC_X4_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X5]  = { .pin = R_IOPIN_SVC_X5_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X6]  = { .pin = R_IOPIN_SVC_X6_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X7]  = { .pin = R_IOPIN_SVC_X7_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X8]  = { .pin = R_IOPIN_SVC_X8_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X9]  = { .pin = R_IOPIN_SVC_X9_PIN,  .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X10] = { .pin = R_IOPIN_SVC_X10_PIN, .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X11] = { .pin = R_IOPIN_SVC_X11_PIN, .active_level = R_IOPIN_SVC_ACTIVE_LEVEL },
    [R_IOPIN_ID_X12] = { .pin = R_IOPIN_SVC_X12_PIN, .active_level = R_IOPIN_SVC_ACTIVE_LEVEL }
};

/** [RIOPIN-CR-021] Persistent static driver configuration owned by R_IOPIN_SVC. */
static const r_iopin_cfg_t g_r_iopin_svc_cfg =
{
    .p_pins           = g_r_iopin_svc_pin_cfg,
    .channel_count    = (uint32_t) R_IOPIN_ID_MAX,
    .debounce_time_ms = R_IOPIN_SVC_DEBOUNCE_TIME_MS
};

static bool     g_r_iopin_svc_opened      = false;
static uint16_t g_r_iopin_svc_invert_mask = R_IOPIN_SVC_DEFAULT_INVERT_MASK;

/*******************************************************************************************************************//**
 * @addtogroup R_IOPIN_SVC
 * @{
 **********************************************************************************************************************/

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Initializes R_IOPIN_SVC and opens the underlying R_IOPIN driver with Smart Relay v2 board config.
 * @req RIOPIN-CR-021
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_Init(void)
{
    fsp_err_t err;

    if (g_r_iopin_svc_opened)
    {
        return FSP_ERR_ALREADY_OPEN;
    }

    err = R_IOPIN_Open(&g_r_iopin_svc_cfg);

    if (FSP_SUCCESS != err)
    {
        return err;
    }

    g_r_iopin_svc_invert_mask = (uint16_t) (R_IOPIN_SVC_DEFAULT_INVERT_MASK & R_IOPIN_ALL_CHANNELS_MASK);
    g_r_iopin_svc_opened      = true;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Closes R_IOPIN_SVC and resets the underlying R_IOPIN driver.
 * @req RIOPIN-CR-021
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_Close(void)
{
    fsp_err_t err;

    if (!g_r_iopin_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    err                       = R_IOPIN_Close();
    g_r_iopin_svc_opened      = false;
    g_r_iopin_svc_invert_mask = (uint16_t) (R_IOPIN_SVC_DEFAULT_INVERT_MASK & R_IOPIN_ALL_CHANNELS_MASK);

    return err;
}

/*******************************************************************************************************************//**
 * @brief Returns true if R_IOPIN_SVC is initialized.
 * @req RIOPIN-CR-021
 **********************************************************************************************************************/
bool R_IOPIN_SVC_IsReady(void)
{
    return g_r_iopin_svc_opened;
}

/*******************************************************************************************************************//**
 * @brief Polls all 12 inputs non-blockingly and produces logical active/rising/falling/changed 12-bit masks.
 *
 * @req RIOPIN-CR-022, RIOPIN-CR-023, RIOPIN-CR-025
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_Process(uint32_t elapsed_ms, r_iopin_svc_output_t * const p_output)
{
    fsp_err_t err;
    uint32_t  index;
    uint32_t  events;
    uint16_t  phys_mask = 0U;

    if (!g_r_iopin_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if ((0U == elapsed_ms) || (NULL == p_output))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    *p_output = (r_iopin_svc_output_t) {0U};

    err = R_IOPIN_Process(elapsed_ms);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = R_IOPIN_ReadMask(&phys_mask);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    p_output->active_mask = r_iopin_svc_apply_invert(phys_mask, g_r_iopin_svc_invert_mask);

    for (index = 0U; index < (uint32_t) R_IOPIN_ID_MAX; index++)
    {
        uint16_t const ch_bit   = R_IOPIN_CHANNEL_MASK(index);
        bool const     inverted = (0U != (g_r_iopin_svc_invert_mask & ch_bit));

        err = R_IOPIN_EventsGet((r_iopin_id_t) index, &events);
        if (FSP_SUCCESS != err)
        {
            return err;
        }

        if (0U != (events & (uint32_t) R_IOPIN_EVENT_RISING))
        {
            if (inverted)
            {
                p_output->falling_mask = (uint16_t) (p_output->falling_mask | ch_bit);
            }
            else
            {
                p_output->rising_mask = (uint16_t) (p_output->rising_mask | ch_bit);
            }
        }

        if (0U != (events & (uint32_t) R_IOPIN_EVENT_FALLING))
        {
            if (inverted)
            {
                p_output->rising_mask = (uint16_t) (p_output->rising_mask | ch_bit);
            }
            else
            {
                p_output->falling_mask = (uint16_t) (p_output->falling_mask | ch_bit);
            }
        }
    }

    p_output->changed_mask = (uint16_t) (p_output->rising_mask | p_output->falling_mask);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Reads current debounced 12-bit active mask with software polarity inversion applied.
 * @req RIOPIN-CR-023, RIOPIN-CR-025
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_GetStateMask(uint16_t * const p_active_mask)
{
    fsp_err_t err;
    uint16_t  phys_mask = 0U;

    if (!g_r_iopin_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (NULL == p_active_mask)
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    err = R_IOPIN_ReadMask(&phys_mask);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    *p_active_mask = r_iopin_svc_apply_invert(phys_mask, g_r_iopin_svc_invert_mask);

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Configures per-channel logical inversion mask (1 = Normally-Closed / inverted) for bits [0..11].
 * @req RIOPIN-CR-023, RIOPIN-CR-025
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_SetInvertMask(uint16_t invert_mask)
{
    if (!g_r_iopin_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    if (0U != (invert_mask & (uint16_t) (~R_IOPIN_ALL_CHANNELS_MASK)))
    {
        return FSP_ERR_INVALID_ARGUMENT;
    }

    g_r_iopin_svc_invert_mask = invert_mask;

    return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief Queries (and optionally resets) the rising-edge pulse counter for one channel via the service boundary.
 * @req RIOPIN-CR-024, RIOPIN-CR-025
 **********************************************************************************************************************/
fsp_err_t R_IOPIN_SVC_GetPulseCount(r_iopin_id_t channel_id, uint32_t * const p_count, bool reset_after_read)
{
    if (!g_r_iopin_svc_opened)
    {
        return FSP_ERR_NOT_OPEN;
    }

    return R_IOPIN_PulseCountGet(channel_id, p_count, reset_after_read);
}

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/

/*******************************************************************************************************************//**
 * @brief Applies 12-bit logical inversion mask cleanly bounded to R_IOPIN_ALL_CHANNELS_MASK.
 * @req RIOPIN-CR-023
 **********************************************************************************************************************/
static uint16_t r_iopin_svc_apply_invert(uint16_t physical_mask, uint16_t invert_mask)
{
    return (uint16_t) ((physical_mask ^ invert_mask) & R_IOPIN_ALL_CHANNELS_MASK);
}

/*******************************************************************************************************************//**
 * @} (end addtogroup R_IOPIN_SVC)
 **********************************************************************************************************************/
