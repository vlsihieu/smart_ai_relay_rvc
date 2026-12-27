/*******************************************************************************************************************//**
 * @file r_storage_flash.h
 * @brief Low-level internal Data Flash backend for application storage (RA6M5 FACI via FSP r_flash_hp).
 *
 * @details
 *  Hardware: RA6M5 internal Data Flash, 8 KB at 0x0800_0000, 64-byte erase blocks, 4-byte write units.
 *  Traceability: D2-STOR-001 (driver/partition), D2-STOR-005 (flash-safe WDT kicks during erase/write).
 **********************************************************************************************************************/

#ifndef R_STORAGE_FLASH_H_
#define R_STORAGE_FLASH_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define R_STORAGE_FLASH_BASE_ADDR   (0x08000000UL) /**< RA6M5 Data Flash base. */
#define R_STORAGE_FLASH_SIZE_BYTES  (0x2000UL)     /**< 8 KB internal Data Flash. */
#define R_STORAGE_FLASH_BLOCK_SIZE  (64UL)         /**< FACI Data Flash erase block. */
#define R_STORAGE_FLASH_WRITE_SIZE  (4UL)          /**< FACI Data Flash write unit. */

/** D2-STOR-001: open FSP Flash HP driver (Data Flash only), ensuring HOCO and FCLK >= 4 MHz requirements. */
bool R_STORAGE_FLASH_Open(void);

/** D2-STOR-001: close FSP Flash HP driver. */
void R_STORAGE_FLASH_Close(void);

/** D2-STOR-001: true when backend is open. */
bool R_STORAGE_FLASH_IsReady(void);

/** D2-STOR-001: memory-mapped read from Data Flash offset [0..8191]. */
bool R_STORAGE_FLASH_Read(uint32_t offset, void * p_dst, uint32_t length);

/** D2-STOR-001: erase one 64-byte block at offset (used by non-blocking storage state machine). */
bool R_STORAGE_FLASH_EraseBlock(uint32_t offset);

/** D2-STOR-001: write one 4..64-byte chunk (length multiple of 4, <=64) at offset. */
bool R_STORAGE_FLASH_WriteChunk(uint32_t offset, void const * p_src, uint32_t length);

/** D2-STOR-001: erase range (offset and length must be 64-byte block aligned). */
bool R_STORAGE_FLASH_Erase(uint32_t offset, uint32_t length);

/** D2-STOR-001: write bytes to erased Data Flash (offset 4-byte aligned, length multiple of 4). */
bool R_STORAGE_FLASH_Write(uint32_t offset, void const * p_src, uint32_t length);

#ifdef __cplusplus
}
#endif

#endif /* R_STORAGE_FLASH_H_ */
