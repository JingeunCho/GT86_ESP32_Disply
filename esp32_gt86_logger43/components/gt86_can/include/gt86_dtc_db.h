/**
 * @file gt86_dtc_db.h
 * @brief SPIFFS DTC Dictionary (3-Tier Lookup) & DTC Scan History Logger
 *
 * Lookup order:
 *   Tier 1: /sdcard/dtc_db.txt  (TSV: CODE\tKO\tEN, future TF card support)
 *   Tier 2: /storage/dtc_db.txt (TSV: CODE\tKO\tEN, SPIFFS partition)
 *   Tier 3: Built-in sorted SAE J2012 + GT86/FA20 table (binary search)
 *   Fallback: Automatic prefix/range subsystem classification (KO + EN)
 */

#ifndef GT86_DTC_DB_H
#define GT86_DTC_DB_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include "esp_err.h"
#include "gt86_can.h"

/**
 * @brief Mount the SPIFFS "storage" partition at /storage.
 *        Safe to call once at boot or lazily; idempotent if already mounted.
 * @return ESP_OK on success, or ESP-IDF error code.
 */
esp_err_t gt86_dtc_db_init(void);

/**
 * @brief Look up Korean and English descriptions for a 5-character OBD-II/UDS DTC code.
 * @param code   5-char DTC string (e.g. "P0300", "C1201", "B1801", "U0073")
 * @param ko_out Output buffer for Korean description (may be NULL)
 * @param ko_sz  Size of ko_out buffer in bytes
 * @param en_out Output buffer for English description (may be NULL)
 * @param en_sz  Size of en_out buffer in bytes
 */
void gt86_dtc_db_lookup(const char *code, char *ko_out, size_t ko_sz,
                        char *en_out, size_t en_sz);

/**
 * @brief Append a compact DTC scan result (codes + freeze frame) to /storage/dtc_hist.txt.
 *        Caps file size at 16 KB (truncates if exceeded). No-op if unmounted or count == 0.
 * @param res Pointer to completed DTC scan result.
 */
void gt86_dtc_history_append(const gt86_dtc_result_t *res);

#ifdef __cplusplus
}
#endif

#endif /* GT86_DTC_DB_H */
