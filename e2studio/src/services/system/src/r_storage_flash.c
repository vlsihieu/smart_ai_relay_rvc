/*******************************************************************************************************************//**
 * @file r_storage_flash.c
 * @brief Internal RA6M5 Data Flash backend using FSP r_flash_hp (D2-STOR-001).
 *
 * @details
 *  - FSP Flash HP version 4 requires HOCO running/stable for P/E access; this board runs from XTAL/PLL, so HOCO is
 *    started explicitly before R_FLASH_HP_Open() when stopped.
 *  - Erase/write are split into 64-byte blocks/chunks and the external hardware watchdog is kicked between chunks
 *    so the ~200 ms BD37B34 timeout is never exceeded during a save (D2-STOR-005).
 **********************************************************************************************************************/

#include <stddef.h>
#include <string.h>
#include "r_storage_flash.h"
#include "r_wdt_ext.h"
#include "r_system_service.h"
#include "hal_data.h"
#include "common_utils.h"

/***********************************************************************************************************************
 * Private variables
 **********************************************************************************************************************/
static bool s_ready;

/***********************************************************************************************************************
 * Private functions
 **********************************************************************************************************************/
static bool r_storage_flash_hoco_start(void)
{
    uint32_t timeout = 2000000UL;

    /* HOCOCR is in the CGC protection domain (PRCR.PRC0); writes are ignored while protected. */
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_CGC);
    if (0U != R_SYSTEM->HOCOCR_b.HCSTP)
    {
        R_SYSTEM->HOCOCR_b.HCSTP = 0U;
    }
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_CGC);

    while ((0U == R_SYSTEM->OSCSF_b.HOCOSF) && (timeout > 0U))
    {
        timeout--;
    }

    return (0U != timeout);
}

/***********************************************************************************************************************
 * Public functions
 **********************************************************************************************************************/
/*******************************************************************************************************************//**
 * @brief Starts HOCO if stopped, opens the flash HP driver and marks the backend ready.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_Open(void)
{
    fsp_err_t err;

    if (s_ready)
    {
        return true;
    }

    if (!r_storage_flash_hoco_start())
    {
        APP_PRINT("[D2][STOR] flash open failed: HOCO not stable\r\n");
        return false;
    }

    err = R_FLASH_HP_Open(&g_flash0_ctrl, &g_flash0_cfg);
    if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
    {
        APP_PRINT("[D2][STOR] R_FLASH_HP_Open failed: 0x%X\r\n", (unsigned int) err);
        return false;
    }

    s_ready = true;
    return true;
}

/*******************************************************************************************************************//**
 * @brief Closes the flash HP driver (no-op when not ready).
 **********************************************************************************************************************/

void R_STORAGE_FLASH_Close(void)
{
    if (s_ready)
    {
        (void) R_FLASH_HP_Close(&g_flash0_ctrl);
        s_ready = false;
    }
}

/*******************************************************************************************************************//**
 * @brief Returns true when the Data Flash backend is open.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_IsReady(void)
{
    return s_ready;
}

/*******************************************************************************************************************//**
 * @brief Copies length bytes from a Data Flash offset into p_dst.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_Read(uint32_t offset, void * p_dst, uint32_t length)
{
    uint32_t addr;

    if ((!s_ready) || (NULL == p_dst) || (offset > R_STORAGE_FLASH_SIZE_BYTES) ||
        (length > (R_STORAGE_FLASH_SIZE_BYTES - offset)))
    {
        return false;
    }

    addr = (uint32_t) (R_STORAGE_FLASH_BASE_ADDR + offset);
    (void) memcpy(p_dst, (void const *) (uintptr_t) addr, (size_t) length);
    return true;
}

/*******************************************************************************************************************//**
 * @brief Erases one Data Flash block at offset and kicks both watchdogs.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_EraseBlock(uint32_t offset)
{
    fsp_err_t err;
    uint32_t  addr;

    if ((!s_ready) || ((offset % R_STORAGE_FLASH_BLOCK_SIZE) != 0U) ||
        (offset >= R_STORAGE_FLASH_SIZE_BYTES))
    {
        return false;
    }

    addr = (uint32_t) (R_STORAGE_FLASH_BASE_ADDR + offset);
    err  = R_FLASH_HP_Erase(&g_flash0_ctrl, addr, 1U);
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[D2][STOR] erase failed at 0x%08lX: 0x%X\r\n", (unsigned long) addr, (unsigned int) err);
        return false;
    }
    R_WDT_EXT_KickNow();
    (void) R_SYS_SVC_WdtRefreshForce();
    return true;
}

/*******************************************************************************************************************//**
 * @brief Writes one chunk (at most one block) at offset and kicks both watchdogs.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_WriteChunk(uint32_t offset, void const * p_src, uint32_t length)
{
    fsp_err_t err;
    uint32_t  src_addr;
    uint32_t  flash_addr;

    if ((!s_ready) || (NULL == p_src) || (length == 0U) ||
        (length > R_STORAGE_FLASH_BLOCK_SIZE) ||
        ((length % R_STORAGE_FLASH_WRITE_SIZE) != 0U) ||
        ((offset % R_STORAGE_FLASH_WRITE_SIZE) != 0U) ||
        (offset > R_STORAGE_FLASH_SIZE_BYTES) ||
        (length > (R_STORAGE_FLASH_SIZE_BYTES - offset)))
    {
        return false;
    }

    src_addr   = (uint32_t) (uintptr_t) p_src;
    flash_addr = (uint32_t) (R_STORAGE_FLASH_BASE_ADDR + offset);
    err        = R_FLASH_HP_Write(&g_flash0_ctrl, src_addr, flash_addr, length);
    if (FSP_SUCCESS != err)
    {
        APP_PRINT("[D2][STOR] write failed at 0x%08lX: 0x%X\r\n", (unsigned long) flash_addr, (unsigned int) err);
        return false;
    }
    R_WDT_EXT_KickNow();
    (void) R_SYS_SVC_WdtRefreshForce();
    return true;
}

/*******************************************************************************************************************//**
 * @brief Erases length bytes starting at offset, one block at a time.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_Erase(uint32_t offset, uint32_t length)
{
    if ((!s_ready) || (length == 0U) ||
        ((offset % R_STORAGE_FLASH_BLOCK_SIZE) != 0U) ||
        ((length % R_STORAGE_FLASH_BLOCK_SIZE) != 0U) ||
        (offset > R_STORAGE_FLASH_SIZE_BYTES) ||
        (length > (R_STORAGE_FLASH_SIZE_BYTES - offset)))
    {
        return false;
    }

    for (uint32_t done = 0U; done < length; done += R_STORAGE_FLASH_BLOCK_SIZE)
    {
        if (!R_STORAGE_FLASH_EraseBlock(offset + done))
        {
            return false;
        }
    }

    return true;
}

/*******************************************************************************************************************//**
 * @brief Writes length bytes at offset, one block-sized chunk at a time.
 **********************************************************************************************************************/

bool R_STORAGE_FLASH_Write(uint32_t offset, void const * p_src, uint32_t length)
{
    if ((!s_ready) || (NULL == p_src) || (length == 0U) ||
        ((offset % R_STORAGE_FLASH_WRITE_SIZE) != 0U) ||
        ((length % R_STORAGE_FLASH_WRITE_SIZE) != 0U) ||
        (offset > R_STORAGE_FLASH_SIZE_BYTES) ||
        (length > (R_STORAGE_FLASH_SIZE_BYTES - offset)))
    {
        return false;
    }

    for (uint32_t done = 0U; done < length; done += R_STORAGE_FLASH_BLOCK_SIZE)
    {
        uint32_t const chunk = ((length - done) > R_STORAGE_FLASH_BLOCK_SIZE) ?
                               R_STORAGE_FLASH_BLOCK_SIZE : (length - done);

        if (!R_STORAGE_FLASH_WriteChunk(offset + done,
                                        (uint8_t const *) p_src + done,
                                        chunk))
        {
            return false;
        }
    }

    return true;
}
