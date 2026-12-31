/**
 * @file gt86_can.c
 * @brief ESP-IDF TWAI (CAN) Driver & Telemetry Decoder for Toyota 86
 *
 * Implements TWAI driver lifecycle management, FreeRTOS RX processing task,
 * CAN bus-off error detection and auto-recovery, telemetry state management,
 * and 3-stage threshold alert evaluations.
 */

#include "gt86_can.h"
#include "gt86_dtc_db.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "gt86_can";

/* ============================================================================
 * Internal State & Mutexes
 * ============================================================================ */
static gt86_can_config_t s_config;
static gt86_telemetry_t  s_telemetry;
static gt86_can_stats_t  s_stats;

static SemaphoreHandle_t s_telemetry_mutex = NULL;
static SemaphoreHandle_t s_stats_mutex     = NULL;
static SemaphoreHandle_t s_mode_mutex      = NULL;
static SemaphoreHandle_t s_log_flush_mutex = NULL;
static TaskHandle_t      s_rx_task_handle  = NULL;

static bool              s_is_initialized  = false;
static bool              s_is_running      = false;
static volatile bool     s_twai_installed  = false;
static volatile uint32_t s_tx_inflight     = 0;

/* Deferred SPIFFS log staging (flushed by low-priority Core 0 task, never prio-9 CAN RX) */
typedef struct {
    int64_t now_ms;
    char    summary[64];
    uint8_t raw[4][8];
    uint8_t dlc[4];
} fan_probe_log_stage_t;

static gt86_dtc_result_t     s_dtc_hist_stage   = {0};
static volatile bool         s_dtc_hist_pending = false;
static fan_probe_log_stage_t s_fan_log_stage    = {0};
static volatile bool         s_fan_log_pending  = false;

static gt86_can_rx_cb_t     s_user_rx_cb   = NULL;
static void                *s_user_rx_ctx  = NULL;
static gt86_can_raw_rx_cb_t s_raw_rx_cb    = NULL;

/* Passive Listen-Only Sniffer & RX Task Handshake State */
static volatile bool     s_listen_only     = false;
static volatile bool     s_rx_pause_req    = false;
static volatile bool     s_rx_paused_ack   = false;

/* External Diagnostic Tool Auto-Yield State (10 s holdoff) */
#define GT86_EXT_DIAG_HOLDOFF_MS  10000LL
static int64_t           s_last_ext_diag_ms = 0;
static bool              s_ext_diag_yielded = false;

/* External Oil Pressure ADC EMA Filter State */
static float             s_adc_filtered_bar = -1.0f;
static bool              s_adc_filter_init  = false;

/* OBD-II Mode 01 AFR Polling State */
static volatile bool     s_obd_poll_enabled = false;
static volatile bool     s_wot_mode         = false;
static volatile bool     s_wot_resp_rx      = false;
static volatile int64_t  s_last_hw_rx_ms    = 0;
static volatile int64_t  s_last_obd_resp_ms = 0;
static volatile uint8_t  s_obd_wr_pid       = 0; /* 0 = probing 0x24/0x34, else locked PID */
static volatile bool     s_meter_fuel_seen  = false; /* true once 0x7C8 (21 29) responds */

/* Active Vehicle CAN Parser Profile (atomic, default GT86 ZN6) */
static uint8_t             s_vehicle_profile = (uint8_t)GT86_VEHICLE_GT86_ZN6;

/* Vehicle Control (Trac-Box CAN Utilities) & OBD-II DTC State */
static gt86_vehicle_ctrl_t s_vctrl = {0};
static gt86_dtc_result_t   s_dtc_res = {0};
static bool                s_auto_locked_once = false;

/* ============================================================================
 * ISO-TP Multi-Frame Reassembly & Universal + Extended DTC Scan State Machine
 * ============================================================================ */
#define GT86_CAN_ID_OBD_BCAST   0x7DFU
#define GT86_CAN_ID_ABS_REQ     0x7B0U
#define GT86_CAN_ID_ABS_RESP    0x7B8U
#define GT86_CAN_ID_SRS_REQ     0x780U
#define GT86_CAN_ID_SRS_RESP    0x788U
#define GT86_CAN_ID_EPS_REQ     0x7A1U
#define GT86_CAN_ID_EPS_RESP    0x7A9U

#define DTC_ISOTP_MAX_PAYLOAD   128U
#define DTC_ISOTP_SLOTS         4U

typedef struct {
    bool     active;
    uint32_t resp_id;
    uint32_t fc_tx_id;
    uint16_t expected_len;
    uint16_t received_len;
    uint8_t  next_sn;
    uint8_t  buf[DTC_ISOTP_MAX_PAYLOAD];
} dtc_isotp_slot_t;

typedef enum {
    DTC_SCAN_IDLE = 0,
    DTC_SCAN_MODE03,       /* Broadcast 0x7DF: Mode 03 Confirmed DTCs */
    DTC_SCAN_MODE07,       /* Broadcast 0x7DF: Mode 07 Pending DTCs */
    DTC_SCAN_MODE0A,       /* Broadcast 0x7DF: Mode 0A Permanent DTCs */
    DTC_SCAN_FF_DTC,       /* Physical 0x7E0: Mode 02 PID 02 Frame 00 */
    DTC_SCAN_FF_ECT,       /* Physical 0x7E0: Mode 02 PID 05 Frame 00 */
    DTC_SCAN_FF_RPM,       /* Physical 0x7E0: Mode 02 PID 0C Frame 00 */
    DTC_SCAN_FF_SPD,       /* Physical 0x7E0: Mode 02 PID 0D Frame 00 */
    DTC_SCAN_FF_THR,       /* Physical 0x7E0: Mode 02 PID 11 Frame 00 */
    DTC_SCAN_UDS_ABS,      /* Physical 0x7B0: UDS 19 02 8F (ABS/VSC) */
    DTC_SCAN_UDS_SRS,      /* Physical 0x780: UDS 19 02 8F (SRS Airbag) */
    DTC_SCAN_UDS_EPS,      /* Physical 0x7A1: UDS 19 02 8F (EPS) */
    DTC_SCAN_UDS_METER,    /* Physical 0x7C0: UDS 19 02 8F (Meter) */
    DTC_SCAN_CLEAR_WAIT,   /* Broadcast 0x7DF: Mode 04 Clear DTCs */
} dtc_scan_state_t;

static volatile dtc_scan_state_t s_dtc_scan_state = DTC_SCAN_IDLE;
static volatile bool             s_dtc_req_scan   = false;
static volatile bool             s_dtc_req_clear  = false;
static int64_t                   s_dtc_step_start_ms = 0;
static bool                      s_dtc_step_got_resp = false;
static bool                      s_dtc_ff_has_dtc    = false;
static bool                      s_dtc_clear_acked   = false;
static gt86_dtc_result_t         s_dtc_work          = {0};
static dtc_isotp_slot_t          s_isotp_slots[DTC_ISOTP_SLOTS];

static void dtc_isotp_reset(void) {
    memset(s_isotp_slots, 0, sizeof(s_isotp_slots));
}

static bool dtc_isotp_any_active(void) {
    for (size_t i = 0; i < DTC_ISOTP_SLOTS; i++) {
        if (s_isotp_slots[i].active) return true;
    }
    return false;
}

static void dtc_format_2byte(uint8_t hi, uint8_t lo, char out[6]) {
    static const char prefix[4] = { 'P', 'C', 'B', 'U' };
    snprintf(out, 6, "%c%X%X%X%X",
             prefix[(hi >> 6) & 0x03U],
             (unsigned)((hi >> 4) & 0x03U),
             (unsigned)(hi & 0x0FU),
             (unsigned)((lo >> 4) & 0x0FU),
             (unsigned)(lo & 0x0FU));
}

static void dtc_work_add_code(const char *code, gt86_dtc_source_t src) {
    if (!code || code[0] == '\0') return;
    for (uint8_t i = 0; i < s_dtc_work.count; i++) {
        if (strcmp(s_dtc_work.codes[i], code) == 0) {
            return; /* Deduplicate, preserving earlier/higher-priority source */
        }
    }
    if (s_dtc_work.count >= GT86_DTC_MAX_CODES) return;
    memcpy(s_dtc_work.codes[s_dtc_work.count], code, 6);
    s_dtc_work.sources[s_dtc_work.count] = (uint8_t)src;
    s_dtc_work.count++;
}

static void dtc_parse_obd_list(const uint8_t *payload, uint16_t len, gt86_dtc_source_t src) {
    if (len < 2) return;
    uint16_t pos;
    uint8_t num = payload[1];
    if (len == (uint16_t)(2U + (uint16_t)num * 2U) || (len & 1U) == 0U) {
        pos = 2;
    } else {
        pos = 1;
    }
    while ((uint32_t)pos + 1U < (uint32_t)len) {
        uint8_t hi = payload[pos];
        uint8_t lo = payload[pos + 1U];
        pos += 2;
        if (hi == 0x00 && lo == 0x00) continue;
        char code[6];
        dtc_format_2byte(hi, lo, code);
        dtc_work_add_code(code, src);
    }
}

static void dtc_parse_uds_19_02(const uint8_t *payload, uint16_t len, gt86_dtc_source_t src) {
    /* 59 02 <avail_mask> [<hi> <mid> <lo> <status>]... */
    if (len < 3 || payload[0] != 0x59 || payload[1] != 0x02) return;
    for (uint16_t pos = 3; (uint32_t)pos + 3U < (uint32_t)len; pos += 4) {
        uint8_t hi  = payload[pos];
        uint8_t mid = payload[pos + 1U];
        if (hi == 0x00 && mid == 0x00) continue;
        char code[6];
        dtc_format_2byte(hi, mid, code);
        dtc_work_add_code(code, src);
    }
}

static void dtc_handle_payload(uint32_t can_id, const uint8_t *payload, uint16_t len) {
    if (len < 1) return;
    dtc_scan_state_t st = s_dtc_scan_state;
    uint8_t sid = payload[0];

    if (can_id >= 0x7E8U && can_id <= 0x7EFU) {
        if (st == DTC_SCAN_MODE03 && sid == 0x43) {
            dtc_parse_obd_list(payload, len, GT86_DTC_SRC_ECU_CONFIRMED);
        } else if (st == DTC_SCAN_MODE07 && sid == 0x47) {
            dtc_parse_obd_list(payload, len, GT86_DTC_SRC_ECU_PENDING);
        } else if (st == DTC_SCAN_MODE0A && sid == 0x4A) {
            dtc_parse_obd_list(payload, len, GT86_DTC_SRC_ECU_PERMANENT);
        } else if (st == DTC_SCAN_CLEAR_WAIT && sid == 0x44) {
            s_dtc_clear_acked = true;
            s_dtc_step_got_resp = true;
        } else if (sid == 0x42 && len >= 3 && payload[2] == 0x00) {
            uint8_t pid = payload[1];
            if (st == DTC_SCAN_FF_DTC && pid == 0x02 && len >= 5) {
                uint8_t hi = payload[3];
                uint8_t lo = payload[4];
                if (hi != 0x00 || lo != 0x00) {
                    dtc_format_2byte(hi, lo, s_dtc_work.freeze.dtc_code);
                    s_dtc_work.freeze.valid = true;
                    s_dtc_ff_has_dtc = true;
                } else {
                    s_dtc_ff_has_dtc = false;
                }
                s_dtc_step_got_resp = true;
            } else if (st == DTC_SCAN_FF_ECT && pid == 0x05 && len >= 4) {
                s_dtc_work.freeze.water_temp_c = (float)payload[3] - 40.0f;
                s_dtc_step_got_resp = true;
            } else if (st == DTC_SCAN_FF_RPM && pid == 0x0C && len >= 5) {
                uint16_t raw = ((uint16_t)payload[3] << 8) | payload[4];
                s_dtc_work.freeze.rpm = (uint16_t)(raw / 4U);
                s_dtc_step_got_resp = true;
            } else if (st == DTC_SCAN_FF_SPD && pid == 0x0D && len >= 4) {
                s_dtc_work.freeze.speed_kmh = (float)payload[3];
                s_dtc_step_got_resp = true;
            } else if (st == DTC_SCAN_FF_THR && pid == 0x11 && len >= 4) {
                s_dtc_work.freeze.throttle_pct = ((float)payload[3] * 100.0f) / 255.0f;
                s_dtc_step_got_resp = true;
            }
        } else if (sid == 0x7F && len >= 3 && payload[1] == 0x02 &&
                   (st >= DTC_SCAN_FF_DTC && st <= DTC_SCAN_FF_THR)) {
            s_dtc_step_got_resp = true;
        }
        return;
    }

    /* Extended UDS Module Responses (ABS / SRS / EPS / Meter) */
    if ((st == DTC_SCAN_UDS_ABS   && can_id == GT86_CAN_ID_ABS_RESP) ||
        (st == DTC_SCAN_UDS_SRS   && can_id == GT86_CAN_ID_SRS_RESP) ||
        (st == DTC_SCAN_UDS_EPS   && can_id == GT86_CAN_ID_EPS_RESP) ||
        (st == DTC_SCAN_UDS_METER && can_id == GT86_CAN_ID_METER_RESP)) {
        if (sid == 0x59 && len >= 3 && payload[1] == 0x02) {
            gt86_dtc_source_t src = GT86_DTC_SRC_ABS;
            if (st == DTC_SCAN_UDS_SRS)        src = GT86_DTC_SRC_SRS;
            else if (st == DTC_SCAN_UDS_EPS)   src = GT86_DTC_SRC_EPS;
            else if (st == DTC_SCAN_UDS_METER) src = GT86_DTC_SRC_METER;
            dtc_parse_uds_19_02(payload, len, src);
            s_dtc_step_got_resp = true;
        } else if (sid == 0x7F && len >= 3 && payload[1] == 0x19) {
            /* UDS Negative Response (e.g. Service Not Supported) -> advance early */
            s_dtc_step_got_resp = true;
        }
    }
}

static bool dtc_is_diag_resp_id(uint32_t can_id) {
    return (can_id >= 0x7E8U && can_id <= 0x7EFU) ||
           can_id == GT86_CAN_ID_ABS_RESP ||
           can_id == GT86_CAN_ID_SRS_RESP ||
           can_id == GT86_CAN_ID_EPS_RESP ||
           can_id == GT86_CAN_ID_METER_RESP;
}

static void dtc_isotp_on_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc) {
    if (s_dtc_scan_state == DTC_SCAN_IDLE || data == NULL || dlc < 2) return;
    if (!dtc_is_diag_resp_id(can_id)) return;

    uint8_t pci_type = data[0] & 0xF0U;

    if (pci_type == 0x00U) {
        /* ISO-TP Single Frame */
        uint8_t sf_len = data[0] & 0x0FU;
        if (sf_len >= 1U && sf_len <= 7U && (uint8_t)(1U + sf_len) <= dlc) {
            dtc_handle_payload(can_id, &data[1], sf_len);
        }
    } else if (pci_type == 0x10U) {
        /* ISO-TP First Frame */
        if (dlc < 8U) return;
        uint16_t total_len = ((uint16_t)(data[0] & 0x0FU) << 8) | data[1];
        if (total_len < 8U) return;

        /* Find existing slot for this resp_id or allocate a free slot */
        dtc_isotp_slot_t *slot = NULL;
        for (size_t i = 0; i < DTC_ISOTP_SLOTS; i++) {
            if (s_isotp_slots[i].active && s_isotp_slots[i].resp_id == can_id) {
                slot = &s_isotp_slots[i];
                break;
            }
        }
        if (!slot) {
            for (size_t i = 0; i < DTC_ISOTP_SLOTS; i++) {
                if (!s_isotp_slots[i].active) {
                    slot = &s_isotp_slots[i];
                    break;
                }
            }
        }
        if (!slot) slot = &s_isotp_slots[0];

        slot->active       = true;
        slot->resp_id      = can_id;
        slot->fc_tx_id     = can_id - 8U;
        slot->expected_len = total_len;
        slot->received_len = 6U;
        slot->next_sn      = 1U;
        memcpy(slot->buf, &data[2], 6U);

        /* Immediately transmit ISO-TP Flow Control (CTS, BS=0, STmin=0) */
        twai_message_t fc = {
            .identifier       = slot->fc_tx_id,
            .data_length_code = 8,
            .data             = { 0x30, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, 0x55 },
        };
        gt86_can_transmit(&fc, 0);
    } else if (pci_type == 0x20U) {
        /* ISO-TP Consecutive Frame */
        uint8_t sn = data[0] & 0x0FU;
        for (size_t i = 0; i < DTC_ISOTP_SLOTS; i++) {
            dtc_isotp_slot_t *slot = &s_isotp_slots[i];
            if (!slot->active || slot->resp_id != can_id) continue;
            if (sn != slot->next_sn) {
                slot->active = false;
                return;
            }
            uint16_t rem = (slot->expected_len > slot->received_len)
                         ? (uint16_t)(slot->expected_len - slot->received_len) : 0U;
            uint16_t take = (uint16_t)(dlc - 1U);
            if (take > rem) take = rem;

            for (uint16_t b = 0; b < take; b++) {
                uint16_t idx = (uint16_t)(slot->received_len + b);
                if (idx < DTC_ISOTP_MAX_PAYLOAD) {
                    slot->buf[idx] = data[1U + b];
                }
            }
            slot->received_len = (uint16_t)(slot->received_len + take);
            slot->next_sn = (uint8_t)((slot->next_sn + 1U) & 0x0FU);

            if (slot->received_len >= slot->expected_len) {
                slot->active = false;
                uint16_t valid_len = (slot->received_len <= DTC_ISOTP_MAX_PAYLOAD)
                                   ? slot->received_len : DTC_ISOTP_MAX_PAYLOAD;
                dtc_handle_payload(can_id, slot->buf, valid_len);
            }
            return;
        }
    }
}

static void dtc_send_frame(uint32_t tx_id, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3) {
    twai_message_t req = {
        .identifier       = tx_id,
        .data_length_code = 8,
        .data             = { b0, b1, b2, b3, 0x55, 0x55, 0x55, 0x55 },
    };
    gt86_can_transmit(&req, 0);
}

static void dtc_enter_state(dtc_scan_state_t next, int64_t now_ms) {
    dtc_isotp_reset();
    s_dtc_scan_state    = next;
    s_dtc_step_start_ms = now_ms;
    s_dtc_step_got_resp = false;

    switch (next) {
        case DTC_SCAN_MODE03:
            dtc_send_frame(GT86_CAN_ID_OBD_BCAST, 0x01, 0x03, 0x55, 0x55);
            break;
        case DTC_SCAN_MODE07:
            dtc_send_frame(GT86_CAN_ID_OBD_BCAST, 0x01, 0x07, 0x55, 0x55);
            break;
        case DTC_SCAN_MODE0A:
            dtc_send_frame(GT86_CAN_ID_OBD_BCAST, 0x01, 0x0A, 0x55, 0x55);
            break;
        case DTC_SCAN_FF_DTC:
            s_dtc_ff_has_dtc = false;
            dtc_send_frame(GT86_CAN_ID_OBD_REQ, 0x03, 0x02, 0x02, 0x00);
            break;
        case DTC_SCAN_FF_ECT:
            dtc_send_frame(GT86_CAN_ID_OBD_REQ, 0x03, 0x02, 0x05, 0x00);
            break;
        case DTC_SCAN_FF_RPM:
            dtc_send_frame(GT86_CAN_ID_OBD_REQ, 0x03, 0x02, 0x0C, 0x00);
            break;
        case DTC_SCAN_FF_SPD:
            dtc_send_frame(GT86_CAN_ID_OBD_REQ, 0x03, 0x02, 0x0D, 0x00);
            break;
        case DTC_SCAN_FF_THR:
            dtc_send_frame(GT86_CAN_ID_OBD_REQ, 0x03, 0x02, 0x11, 0x00);
            break;
        case DTC_SCAN_UDS_ABS:
            dtc_send_frame(GT86_CAN_ID_ABS_REQ, 0x03, 0x19, 0x02, 0x8F);
            break;
        case DTC_SCAN_UDS_SRS:
            dtc_send_frame(GT86_CAN_ID_SRS_REQ, 0x03, 0x19, 0x02, 0x8F);
            break;
        case DTC_SCAN_UDS_EPS:
            dtc_send_frame(GT86_CAN_ID_EPS_REQ, 0x03, 0x19, 0x02, 0x8F);
            break;
        case DTC_SCAN_UDS_METER:
            dtc_send_frame(GT86_CAN_ID_METER_REQ, 0x03, 0x19, 0x02, 0x8F);
            break;
        case DTC_SCAN_CLEAR_WAIT:
            s_dtc_clear_acked = false;
            dtc_send_frame(GT86_CAN_ID_OBD_BCAST, 0x01, 0x04, 0x55, 0x55);
            break;
        default:
            break;
    }
}

static void dtc_scan_tick(int64_t now_ms) {
    /* Priority 1: Clear DTCs request */
    if (__atomic_exchange_n(&s_dtc_req_clear, false, __ATOMIC_ACQ_REL)) {
        ESP_LOGW(TAG, "Starting OBD-II Mode 04 Clear DTCs sequence");
        dtc_enter_state(DTC_SCAN_CLEAR_WAIT, now_ms);
        return;
    }

    /* Priority 2: Start new multi-module DTC scan if idle */
    if (s_dtc_scan_state == DTC_SCAN_IDLE) {
        if (__atomic_exchange_n(&s_dtc_req_scan, false, __ATOMIC_ACQ_REL)) {
            memset(&s_dtc_work, 0, sizeof(s_dtc_work));
            s_dtc_work.scan_in_progress = true;
            ESP_LOGI(TAG, "Starting Universal + Extended multi-module DTC scan");
            dtc_enter_state(DTC_SCAN_MODE03, now_ms);
        }
        return;
    }

    int64_t elapsed = now_ms - s_dtc_step_start_ms;
    dtc_scan_state_t st = s_dtc_scan_state;

    if (st == DTC_SCAN_CLEAR_WAIT) {
        if (s_dtc_clear_acked || elapsed >= 250) {
            if (!s_dtc_clear_acked) {
                ESP_LOGW(TAG, "Mode 04 Clear DTCs timed out without 0x44 ACK");
            }
            if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                memset(&s_dtc_res, 0, sizeof(s_dtc_res));
                s_dtc_res.valid            = true;
                s_dtc_res.cleared          = true;
                s_dtc_res.scan_in_progress = false;
                s_dtc_res.count            = 0;
                s_dtc_res.freeze.valid     = false;
                s_dtc_res.updated_ms       = (uint32_t)now_ms;
                xSemaphoreGive(s_telemetry_mutex);
            }
            dtc_isotp_reset();
            s_dtc_scan_state = DTC_SCAN_IDLE;
        }
        return;
    }

    /* Broadcast OBD-II Mode 03 / 07 / 0A: wait 180ms (extend up to 330ms if ISO-TP CF active) */
    if (st == DTC_SCAN_MODE03 || st == DTC_SCAN_MODE07 || st == DTC_SCAN_MODE0A) {
        int64_t limit = dtc_isotp_any_active() ? 330 : 180;
        if (elapsed >= limit) {
            if (st == DTC_SCAN_MODE03)      dtc_enter_state(DTC_SCAN_MODE07, now_ms);
            else if (st == DTC_SCAN_MODE07) dtc_enter_state(DTC_SCAN_MODE0A, now_ms);
            else                            dtc_enter_state(DTC_SCAN_FF_DTC, now_ms);
        }
        return;
    }

    /* Mode 02 Freeze Frame PIDs: 80ms timeout each, advance early on response */
    if (st >= DTC_SCAN_FF_DTC && st <= DTC_SCAN_FF_THR) {
        if (s_dtc_step_got_resp || elapsed >= 80) {
            if (st == DTC_SCAN_FF_DTC) {
                if (s_dtc_ff_has_dtc) dtc_enter_state(DTC_SCAN_FF_ECT, now_ms);
                else                  dtc_enter_state(DTC_SCAN_UDS_ABS, now_ms);
            } else if (st == DTC_SCAN_FF_ECT) {
                dtc_enter_state(DTC_SCAN_FF_RPM, now_ms);
            } else if (st == DTC_SCAN_FF_RPM) {
                dtc_enter_state(DTC_SCAN_FF_SPD, now_ms);
            } else if (st == DTC_SCAN_FF_SPD) {
                dtc_enter_state(DTC_SCAN_FF_THR, now_ms);
            } else {
                dtc_enter_state(DTC_SCAN_UDS_ABS, now_ms);
            }
        }
        return;
    }

    /* Extended UDS 19 02 8F: 120ms timeout each (extend to 250ms if multi-frame active) */
    if (st >= DTC_SCAN_UDS_ABS && st <= DTC_SCAN_UDS_METER) {
        int64_t limit = dtc_isotp_any_active() ? 250 : 120;
        if (s_dtc_step_got_resp || elapsed >= limit) {
            if (st == DTC_SCAN_UDS_ABS) {
                dtc_enter_state(DTC_SCAN_UDS_SRS, now_ms);
            } else if (st == DTC_SCAN_UDS_SRS) {
                dtc_enter_state(DTC_SCAN_UDS_EPS, now_ms);
            } else if (st == DTC_SCAN_UDS_EPS) {
                dtc_enter_state(DTC_SCAN_UDS_METER, now_ms);
            } else {
                /* Finalize scan */
                s_dtc_work.valid            = true;
                s_dtc_work.cleared          = false;
                s_dtc_work.scan_in_progress = false;
                s_dtc_work.updated_ms       = (uint32_t)now_ms;

                if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    s_dtc_res = s_dtc_work;
                    xSemaphoreGive(s_telemetry_mutex);
                }

                /* Stage DTC history snapshot for Core 0 low-priority SPIFFS flush (never block prio-9 CAN RX) */
                if (s_log_flush_mutex && xSemaphoreTake(s_log_flush_mutex, pdMS_TO_TICKS(2)) == pdTRUE) {
                    s_dtc_hist_stage = s_dtc_work;
                    __atomic_store_n(&s_dtc_hist_pending, true, __ATOMIC_RELEASE);
                    xSemaphoreGive(s_log_flush_mutex);
                }

                ESP_LOGI(TAG, "DTC scan complete: %u code(s), freeze=%s",
                         (unsigned)s_dtc_work.count,
                         s_dtc_work.freeze.valid ? s_dtc_work.freeze.dtc_code : "none");

                dtc_isotp_reset();
                s_dtc_scan_state = DTC_SCAN_IDLE;
            }
        }
    }
}

/* ============================================================================
 * Internal Helper Functions
 * ============================================================================ */

static inline uint16_t read_uint16_le(const uint8_t *d, size_t offset) {
    return (uint16_t)d[offset] | ((uint16_t)d[offset + 1] << 8);
}

static inline int16_t read_int16_le(const uint8_t *d, size_t offset) {
    return (int16_t)((uint16_t)d[offset] | ((uint16_t)d[offset + 1] << 8));
}

static inline uint16_t read_bits_le_u16(const uint8_t *d, uint8_t start_bit, uint8_t bit_len) {
    uint64_t raw = 0;
    for (int i = 0; i < 8; i++) {
        raw |= ((uint64_t)d[i]) << (i * 8);
    }
    return (uint16_t)((raw >> start_bit) & ((1ULL << bit_len) - 1ULL));
}

static inline float clamp_float(float val, float min_v, float max_v) {
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static void evaluate_warnings_internal(gt86_telemetry_t *t, const gt86_warn_thresholds_t *th) {
    /* 1. Coolant Water Temperature */
    if (t->water_temp_c >= th->water_danger_c) {
        t->warn_water = GT86_WARN_DANGER;
    } else if (t->water_temp_c >= th->water_caution_c) {
        t->warn_water = GT86_WARN_CAUTION;
    } else {
        t->warn_water = GT86_WARN_NORMAL;
    }

    /* 2. Engine Oil Temperature */
    if (t->oil_temp_c >= th->oil_temp_danger_c) {
        t->warn_oil_temp = GT86_WARN_DANGER;
    } else if (t->oil_temp_c >= th->oil_temp_caution_c) {
        t->warn_oil_temp = GT86_WARN_CAUTION;
    } else {
        t->warn_oil_temp = GT86_WARN_NORMAL;
    }

    /* 3. Engine Oil Pressure (Low Pressure Alert) */
    if (t->oil_press_bar < 0.0f) {
        t->warn_oil_press = GT86_WARN_NORMAL;
    } else if (t->oil_press_bar <= th->oil_press_danger_bar) {
        t->warn_oil_press = GT86_WARN_DANGER;
    } else if (t->oil_press_bar <= th->oil_press_caution_bar) {
        t->warn_oil_press = GT86_WARN_CAUTION;
    } else {
        t->warn_oil_press = GT86_WARN_NORMAL;
    }

    /* 4. Fuel Level */
    if (t->fuel_level_pct <= th->fuel_danger_pct) {
        t->warn_fuel = GT86_WARN_DANGER;
    } else if (t->fuel_level_pct <= th->fuel_caution_pct) {
        t->warn_fuel = GT86_WARN_CAUTION;
    } else {
        t->warn_fuel = GT86_WARN_NORMAL;
    }
}

/* ============================================================================
 * CAN Frame Parser (Core Logic)
 * ============================================================================ */

static inline bool is_recognized_can_id(uint32_t can_id) {
    if ((can_id >= 0x7E8U && can_id <= 0x7EFU) ||
        can_id == GT86_CAN_ID_ABS_RESP ||
        can_id == GT86_CAN_ID_SRS_RESP ||
        can_id == GT86_CAN_ID_EPS_RESP) {
        return true;
    }
    switch (can_id) {
        case GT86_CAN_ID_STEERING_YAW:
        case GT86_CAN_ID_SPEED_BRAKE:
        case GT86_CAN_ID_VSC_STATUS:
        case GT86_CAN_ID_WHEEL_SPEEDS:
        case GT86_CAN_ID_ENGINE_RPM:
        case GT86_CAN_ID_ODOMETER_FUEL:
        case GT86_CAN_ID_TEMPS:
        case GT86_CAN_ID_OIL_PRESS_CUSTOM:
        case GT86_CAN_ID_ILLUMINATION:
        case GT86_CAN_ID_METER_RESP:
        case GT86_CAN_ID_OBD_RESP:
        case GR86_CAN_ID_ENGINE_RPM:
        case GR86_CAN_ID_STEERING_YAW:
        case GR86_CAN_ID_SPEED_BRAKE:
        case GR86_CAN_ID_WHEEL_SPEEDS:
        case GR86_CAN_ID_TEMPS:
            return true;
        default:
            return false;
    }
}

bool gt86_can_parse_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc) {
    if (data == NULL || dlc < 2 || !is_recognized_can_id(can_id)) {
        return false;
    }

    if (s_telemetry_mutex == NULL) {
        return false;
    }

    if (xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }

    bool recognized = true;
    const gt86_vehicle_profile_t profile = gt86_can_get_vehicle_profile();

    if (profile == GT86_VEHICLE_GR86_ZN8) {
        bool gr86_handled = true;
        switch (can_id) {
            /* 0x040: GR86 Engine RPM (14-bit LE bytes 2..3) & Accel pedal (byte 4) */
            case GR86_CAN_ID_ENGINE_RPM: {
                if (dlc >= 4) {
                    uint16_t raw_rpm = read_uint16_le(data, 2);
                    s_telemetry.rpm = gt86_can_scale_rpm(raw_rpm);
                    if (dlc >= 5) {
                        s_telemetry.throttle_pct = gt86_can_scale_throttle_pct(data[4]);
                    }
                } else {
                    recognized = false;
                }
                break;
            }

            /* 0x138: GR86 Steering angle (int16 LE bytes 2..3 * -0.1 deg), Yaw & G */
            case GR86_CAN_ID_STEERING_YAW: {
                if (dlc >= 4) {
                    int16_t raw_steer = read_int16_le(data, 2);
                    s_telemetry.steering_deg = gt86_can_scale_steer_deg(raw_steer);
                    if (dlc >= 6) {
                        int16_t raw_yaw = read_int16_le(data, 4);
                        s_telemetry.yaw_rate_dps = gt86_can_scale_yaw_dps(raw_yaw);
                    }
                    if (dlc >= 7) {
                        s_telemetry.lat_g = (float)((int8_t)data[6]) * 0.02f;
                    }
                    if (dlc >= 8) {
                        s_telemetry.lon_g = (float)((int8_t)data[7]) * 0.02f;
                    }
                } else {
                    recognized = false;
                }
                break;
            }

            /* 0x139: GR86 Speed (13-bit LE bytes 2..3 * 0.05625 km/h) & Brake (byte 5) */
            case GR86_CAN_ID_SPEED_BRAKE: {
                if (dlc >= 4) {
                    uint16_t raw_spd = read_uint16_le(data, 2);
                    s_telemetry.speed_kmh = gr86_can_scale_speed_kmh(raw_spd);
                    if (dlc >= 6) {
                        s_telemetry.brake_press_bar = gt86_can_scale_brake_bar(data[5]);
                    }
                } else {
                    recognized = false;
                }
                break;
            }

            /* 0x13A: GR86 4-Wheel Speeds (FL/FR/RL/RR, 13-bit LE packed * 0.05625 km/h) */
            case GR86_CAN_ID_WHEEL_SPEEDS: {
                if (dlc >= 8) {
                    s_telemetry.wheels.fl_kmh = gr86_can_scale_speed_kmh(read_bits_le_u16(data, 12, 13));
                    s_telemetry.wheels.fr_kmh = gr86_can_scale_speed_kmh(read_bits_le_u16(data, 25, 13));
                    s_telemetry.wheels.rl_kmh = gr86_can_scale_speed_kmh(read_bits_le_u16(data, 38, 13));
                    s_telemetry.wheels.rr_kmh = gr86_can_scale_speed_kmh(read_bits_le_u16(data, 51, 13));
                    s_telemetry.wheels.slip_ratio_pct = gt86_can_calc_wheel_slip(
                        s_telemetry.wheels.fl_kmh,
                        s_telemetry.wheels.fr_kmh,
                        s_telemetry.wheels.rl_kmh,
                        s_telemetry.wheels.rr_kmh
                    );
                } else {
                    recognized = false;
                }
                break;
            }

            /* 0x345: GR86 Engine Oil/Water/Intake Temperatures (raw - 40 C) */
            case GR86_CAN_ID_TEMPS: {
                if (dlc >= 4) {
                    s_telemetry.oil_temp_c   = gt86_can_scale_temp_c(data[2]);
                    s_telemetry.water_temp_c = gt86_can_scale_temp_c(data[3]);
                    if (dlc >= 5) {
                        s_telemetry.intake_temp_c = gt86_can_scale_temp_c(data[4]);
                    }
                    if (s_telemetry.water_temp_c > s_telemetry.water_temp_peak_c) {
                        s_telemetry.water_temp_peak_c = s_telemetry.water_temp_c;
                    }
                    if (s_telemetry.oil_temp_c > s_telemetry.oil_temp_peak_c) {
                        s_telemetry.oil_temp_peak_c = s_telemetry.oil_temp_c;
                    }
                } else {
                    recognized = false;
                }
                break;
            }

            /* Ignore ZN6-only IDs when GR86 profile is active */
            case GT86_CAN_ID_STEERING_YAW:
            case GT86_CAN_ID_SPEED_BRAKE:
            case GT86_CAN_ID_VSC_STATUS:
            case GT86_CAN_ID_WHEEL_SPEEDS:
            case GT86_CAN_ID_ENGINE_RPM:
            case GT86_CAN_ID_TEMPS:
                recognized = false;
                break;

            default:
                gr86_handled = false;
                break;
        }

        if (gr86_handled) {
            if (recognized) {
                evaluate_warnings_internal(&s_telemetry, &s_config.thresholds);
                s_telemetry.last_update_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
            }
            xSemaphoreGive(s_telemetry_mutex);
            return recognized;
        }
    }

    switch (can_id) {
        /* --------------------------------------------------------------------
         * 0x0D0 (208): Steering Wheel Angle & Yaw Rate
         * Formula: Angle (deg) = (int16_t)raw * -0.1f
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_STEERING_YAW: {
            if (dlc >= 2) {
                int16_t raw_steer = read_int16_le(data, 0);
                s_telemetry.steering_deg = gt86_can_scale_steer_deg(raw_steer);
            }
            if (dlc >= 4) {
                int16_t raw_yaw = read_int16_le(data, 2);
                s_telemetry.yaw_rate_dps = gt86_can_scale_yaw_dps(raw_yaw);
            }
            if (dlc >= 7) {
                /* Real GT86 0x0D0 byte 6: signed 8-bit lateral accel, 0.2 m/s^2 / LSB */
                s_telemetry.lat_g = (float)((int8_t)data[6]) * (0.2f / 9.80665f);
            }
            if (dlc >= 8) {
                /* Real GT86 0x0D0 byte 7: signed 8-bit longitudinal accel, -0.1 m/s^2 / LSB */
                s_telemetry.lon_g = (float)((int8_t)data[7]) * (-0.1f / 9.80665f);
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x0D1 (209): Vehicle Speed & Brake Pressure
         * Formula: Speed = raw * 0.05625 km/h
         *          Brake = raw * 1.28 bar
         * (Note: TRC/VSC mode indicators are on 0x0D3 on real ZN6, not 0x0D1)
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_SPEED_BRAKE: {
            if (dlc >= 3) {
                uint16_t raw_spd = read_uint16_le(data, 0);
                s_telemetry.speed_kmh = gt86_can_scale_speed_kmh(raw_spd);
                s_telemetry.brake_press_bar = gt86_can_scale_brake_bar(data[2]);
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x0D3 (211): EBCM / ABS / VSC / TRC Status & Cluster Indicators (DLC 7)
         * Real ZN6 measurements (Bytes 0..3, Byte 6 = rolling counter):
         *   NORMAL:       00 86 C0 0F
         *   TRC OFF:      20 86 C0 0F  (B0 & 0x20)
         *   TRACK/SPORT:  08 8E C0 0F  (B0 & 0x08, B1 & 0x08)
         *   VDC/FULL OFF: 20 8E C0 0E  (B0 & 0x20, B1 & 0x08, B3 & 0x01 == 0)
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_VSC_STATUS: {
            if (dlc >= 2) {
                static uint8_t s_last_0d3[6] = {0};
                static bool s_0d3_seen = false;
                uint8_t cmp_len = (dlc < 6) ? dlc : 6;
                if (!s_0d3_seen || memcmp(s_last_0d3, data, cmp_len) != 0) {
                    memset(s_last_0d3, 0, sizeof(s_last_0d3));
                    memcpy(s_last_0d3, data, cmp_len);
                    s_0d3_seen = true;
                    ESP_LOGI(TAG, "0x0D3 EBCM (dlc=%u): %02X %02X %02X %02X %02X %02X",
                             (unsigned)dlc,
                             s_last_0d3[0], s_last_0d3[1], s_last_0d3[2],
                             s_last_0d3[3], s_last_0d3[4], s_last_0d3[5]);
                }

                bool vsc_sport = (data[0] & GT86_0D3_B0_VSC_SPORT) != 0;
                bool trc_off   = (data[0] & GT86_0D3_B0_TRC_OFF) != 0;
                bool vsc_off   = ((data[1] & GT86_0D3_B1_VSC_OFF) != 0) ||
                                 (trc_off && ((data[1] & 0x08U) != 0));

                if (vsc_off) {
                    s_telemetry.trc_mode = GT86_TRC_MODE_FULL_OFF;
                } else if (vsc_sport) {
                    s_telemetry.trc_mode = GT86_TRC_MODE_VSC_SPORT;
                } else if (trc_off) {
                    s_telemetry.trc_mode = GT86_TRC_MODE_TRC_OFF;
                } else {
                    s_telemetry.trc_mode = GT86_TRC_MODE_NORMAL;
                }
                if (dlc >= 3) {
                    /* NOTE: On real GT86 (ZN6), 0x0D3 B2 & 0x20 is the foot brake pedal switch,
                     * NOT the mechanical parking brake / handbrake switch. Keep unlinked (false). */
                    s_telemetry.handbrake_on = false;
                }
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x0D4 (212): 4-Wheel Individual Speeds
         * Formula: Speed = raw * 0.05747 km/h
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_WHEEL_SPEEDS: {
            if (dlc >= 8) {
                s_telemetry.wheels.fl_kmh = gt86_can_scale_wheel_kmh(read_uint16_le(data, 0));
                s_telemetry.wheels.fr_kmh = gt86_can_scale_wheel_kmh(read_uint16_le(data, 2));
                s_telemetry.wheels.rl_kmh = gt86_can_scale_wheel_kmh(read_uint16_le(data, 4));
                s_telemetry.wheels.rr_kmh = gt86_can_scale_wheel_kmh(read_uint16_le(data, 6));

                s_telemetry.wheels.slip_ratio_pct = gt86_can_calc_wheel_slip(
                    s_telemetry.wheels.fl_kmh,
                    s_telemetry.wheels.fr_kmh,
                    s_telemetry.wheels.rl_kmh,
                    s_telemetry.wheels.rr_kmh
                );
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x140 (320): Accelerator Pedal (%) & Engine RPM
         * Accel: data[0] / 2.55
         * RPM:   14-bit unsigned LE (data[2..3] & 0x3FFF)
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_ENGINE_RPM: {
            if (dlc >= 4) {
                s_telemetry.throttle_pct = gt86_can_scale_throttle_pct(data[0]);
                uint16_t raw_rpm = read_uint16_le(data, 2);
                s_telemetry.rpm = gt86_can_scale_rpm(raw_rpm);
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x2D0 (720): Odometer & Trip Meters
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_ODOMETER_FUEL: {
            if (dlc >= 6) {
                uint32_t trip_a_raw = (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16);
                s_telemetry.trip_a_km = (float)trip_a_raw * 0.1f;
                uint16_t trip_b_raw = read_uint16_le(data, 4);
                s_telemetry.trip_b_km = (float)trip_b_raw * 0.1f;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x360 (864): Engine Oil & Water Coolant Temperatures
         * Formula: deg C = raw - 40.0f
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_TEMPS: {
            if (dlc >= 4) {
                s_telemetry.oil_temp_c   = gt86_can_scale_temp_c(data[2]);
                s_telemetry.water_temp_c = gt86_can_scale_temp_c(data[3]);
                /* Note: real GT86 0x360 byte 4 is NOT intake air temp (it drops on DFCO/throttle lift).
                 * Intake Air Temp (IAT) is read via OBD-II Mode 01 PID 0x0F (0x7E8). */

                /* Update peak holds */
                if (s_telemetry.water_temp_c > s_telemetry.water_temp_peak_c) {
                    s_telemetry.water_temp_peak_c = s_telemetry.water_temp_c;
                }
                if (s_telemetry.oil_temp_c > s_telemetry.oil_temp_peak_c) {
                    s_telemetry.oil_temp_peak_c = s_telemetry.oil_temp_c;
                }
                if (dlc >= 6) {
                    /* GT86 ZN6 0x360 byte 5: bit 4 (0x10) = CRUISE READY, bit 5 (0x20) = CRUISE SET (ON) */
                    if (data[5] & 0x20U) {
                        s_telemetry.cruise_state = 2U;
                    } else if (data[5] & 0x10U) {
                        s_telemetry.cruise_state = 1U;
                    } else {
                        s_telemetry.cruise_state = 0U;
                    }
                }
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x361 (865): On real ZN6, 0x361 is transmission/gear status (NOT fuel level).
         * Fuel level & battery voltage are decoded from OBD-II 0x7E8 (PID 0x2F / 0x42)
         * so real 0x361 frames do not overwrite fuel_level_pct.
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_FUEL_BATTERY: {
            recognized = false;
            break;
        }

        /* --------------------------------------------------------------------
         * 0x362 (866): Custom Extended Oil Pressure Frame
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_OIL_PRESS_CUSTOM: {
            if (dlc >= 5 && data[4] != 0) {
                s_telemetry.oil_press_bar = -1.0f;
            } else if (dlc >= 2) {
                uint16_t cbar = read_uint16_le(data, 0);
                s_telemetry.oil_press_bar = (float)cbar * 0.01f;

                if (s_telemetry.oil_press_bar < s_telemetry.oil_press_min_bar) {
                    s_telemetry.oil_press_min_bar = s_telemetry.oil_press_bar;
                }
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x630 (1584): Body Integrated Unit (BIU) / Lighting Status
         * Byte 0: Bit 0 = Clearance/Parking, Bit 1 = Headlight Low Beam
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_ILLUMINATION: {
            if (dlc >= 1) {
                s_telemetry.illumination_on = (data[0] & 0x03) != 0;
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x7C8 (1992): Combination Meter (Cluster) Mode 21 Response
         * PID 0x29: Fuel Level (data[3] = A: 0..100%, L = (A*50)/100)
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_METER_RESP: {
            if (dlc >= 4 && (data[0] & 0xF0) == 0x00 && (data[0] & 0x0F) >= 3 &&
                data[1] == (GT86_METER_MODE_21 + 0x40) && data[2] == GT86_METER_PID_FUEL_LEVEL) {
                s_telemetry.fuel_level_pct = clamp_float((float)data[3], 0.0f, 100.0f);
                s_telemetry.fuel_segments  = gt86_can_calc_fuel_segments(s_telemetry.fuel_level_pct);
                s_meter_fuel_seen = true;
                s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
            } else {
                recognized = false;
            }
            break;
        }

        /* --------------------------------------------------------------------
         * 0x7E8 (2024): OBD-II ECU Mode 01 Single-Frame Response
         * Byte 0: 0x04..0x07 (Single Frame, len >= 4), Byte 1: 0x41 (Mode 01+40)
         * Byte 2: PID (0x44 Cmd Lambda, 0x24/0x34 Measured Wideband Lambda)
         * Bytes 3..4: 16-bit big-endian equivalence ratio: lambda = raw * 2 / 65536
         * -------------------------------------------------------------------- */
        case GT86_CAN_ID_OBD_RESP: {
            if (s_dtc_scan_state == DTC_SCAN_IDLE &&
                dlc >= 2 && (data[0] & 0xF0) == 0x00 && data[1] == 0x43) {
                /* Legacy single-frame OBD-II Mode 03 Response (e.g. direct injection when idle) */
                uint8_t sf_len = data[0] & 0x0F;
                memset(&s_dtc_res, 0, sizeof(s_dtc_res));
                s_dtc_res.valid = true;
                s_dtc_res.cleared = false;
                s_dtc_res.updated_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
                uint8_t parsed_cnt = 0;
                for (uint8_t pos = 3; pos + 1 < dlc && pos <= sf_len && parsed_cnt < GT86_DTC_MAX_CODES; pos += 2) {
                    uint8_t a = data[pos];
                    uint8_t b = data[pos + 1];
                    if (a == 0x00 && b == 0x00) continue;
                    dtc_format_2byte(a, b, s_dtc_res.codes[parsed_cnt]);
                    s_dtc_res.sources[parsed_cnt] = (uint8_t)GT86_DTC_SRC_ECU_CONFIRMED;
                    parsed_cnt++;
                }
                s_dtc_res.count = parsed_cnt;
                s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                break;
            }
            if (s_dtc_scan_state == DTC_SCAN_IDLE &&
                dlc >= 2 && (data[0] & 0xF0) == 0x00 && data[1] == 0x44) {
                /* Legacy single-frame OBD-II Mode 04 Positive Response: DTCs Cleared */
                memset(&s_dtc_res, 0, sizeof(s_dtc_res));
                s_dtc_res.valid = true;
                s_dtc_res.cleared = true;
                s_dtc_res.count = 0;
                s_dtc_res.updated_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
                s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                break;
            }
            if (dlc >= 4 && (data[0] & 0xF0) == 0x00 && (data[0] & 0x0F) >= 3 &&
                data[1] == (GT86_OBD_MODE_CURRENT + 0x40)) {
                uint8_t pid = data[2];

                if (pid == GT86_OBD_PID_CALC_LOAD) {
                    s_telemetry.engine_load_pct   = ((float)data[3] * 100.0f) / 255.0f;
                    s_telemetry.engine_load_valid = true;
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_INTAKE_TEMP) {
                    s_telemetry.intake_temp_c = (float)data[3] - 40.0f;
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_STFT_B1) {
                    s_telemetry.stft_pct = ((float)data[3] - 128.0f) * (100.0f / 128.0f);
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_LTFT_B1) {
                    s_telemetry.ltft_pct = ((float)data[3] - 128.0f) * (100.0f / 128.0f);
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_IGN_ADVANCE) {
                    s_telemetry.ign_adv_deg = ((float)data[3] * 0.5f) - 64.0f;
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_AMBIENT_TEMP) {
                    s_telemetry.ambient_temp_c = (float)data[3] - 40.0f;
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_CAT_TEMP && dlc >= 5 && (data[0] & 0x0F) >= 4) {
                    float cat_c = (float)(((uint16_t)data[3] << 8) | data[4]) * 0.1f - 40.0f;
                    if (cat_c >= -40.0f && cat_c <= 1500.0f) {
                        s_telemetry.cat_temp_c = cat_c;
                    }
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_MAF_RATE && dlc >= 5 && (data[0] & 0x0F) >= 4) {
                    s_telemetry.maf_gps = (float)(((uint16_t)data[3] << 8) | data[4]) * 0.01f;
                    if (s_telemetry.rpm > 100U) {
                        s_telemetry.engine_load = (s_telemetry.maf_gps * 60.0f) / (float)s_telemetry.rpm;
                    }
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_FUEL_LEVEL) {
                    s_telemetry.fuel_level_pct = ((float)data[3] * 100.0f) / 255.0f;
                    s_telemetry.fuel_segments  = gt86_can_calc_fuel_segments(s_telemetry.fuel_level_pct);
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (pid == GT86_OBD_PID_CTRL_VOLT && dlc >= 5 && (data[0] & 0x0F) >= 4) {
                    float v = (float)(((uint16_t)data[3] << 8) | data[4]) * 0.001f;
                    if (v >= 8.0f && v <= 18.0f) {
                        s_telemetry.battery_volt = v;
                    }
                    s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                } else if (dlc >= 5 && (data[0] & 0x0F) >= 4 &&
                           (pid == GT86_OBD_PID_CMD_EQUIV_RATIO ||
                            pid == GT86_OBD_PID_O2_S1_LAMBDA ||
                            pid == GT86_OBD_PID_O2_S1_WR_LAMBDA)) {
                    float lambda = (2.0f / 65536.0f) * (float)(((uint16_t)data[3] << 8) | data[4]);
                    float afr = lambda * 14.7f;

                    if (pid == GT86_OBD_PID_CMD_EQUIV_RATIO) {
                        if (afr >= 8.0f && afr <= 25.0f) {
                            s_telemetry.c_afr = afr;
                        }
                        s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                    } else {
                        if (afr >= 8.0f && afr <= 25.0f) {
                            s_telemetry.r_afr = afr;
                        }
                        s_obd_wr_pid = pid;
                        s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
                    }
                } else {
                    recognized = false;
                }
                if (recognized) {
                    __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
                }
            } else {
                recognized = false;
            }
            break;
        }

        default:
            recognized = false;
            break;
    }

    if (recognized) {
        /* Only re-evaluate temp/pressure/fuel warnings on frames that actually carry those fields */
        if (can_id == GT86_CAN_ID_TEMPS || can_id == GR86_CAN_ID_TEMPS ||
            can_id == GT86_CAN_ID_FUEL_BATTERY || can_id == GT86_CAN_ID_OIL_PRESS_CUSTOM ||
            can_id == GT86_CAN_ID_METER_RESP || can_id == GT86_CAN_ID_OBD_RESP) {
            evaluate_warnings_internal(&s_telemetry, &s_config.thresholds);
            s_telemetry.last_update_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
        }
    }

    xSemaphoreGive(s_telemetry_mutex);
    return recognized;
}

static volatile uint32_t s_rx_count_pending = 0;

/* Non-blocking Fan Active-Test Diagnostic Probe (captures real ECU 0x7E8 responses) */
static volatile bool s_fan_probe_req = false;
static volatile bool s_fan_probe_abort = false;
static uint8_t       s_fan_probe_step = 0;     /* 0=IDLE, 1..4=probing candidates */
static int64_t       s_fan_probe_step_ms = 0;
static char          s_fan_probe_r[4][10];     /* e.g. "5003", "7F3011", "--" */
static uint8_t       s_fan_probe_raw[4][8];
static uint8_t       s_fan_probe_dlc[4];
static char          s_fan_probe_summary[64] = "";

static void fan_probe_save_log(const fan_probe_log_stage_t *st_log) {
    if (!st_log) return;
    struct stat st;
    const char *mode = "a";
    if (stat("/storage/fan_probe.txt", &st) == 0 && st.st_size >= 16384) {
        mode = "w";
    }
    FILE *f = fopen("/storage/fan_probe.txt", mode);
    if (!f) return;
    fprintf(f, "[%lldms] %s\n", (long long)st_log->now_ms, st_log->summary);
    for (int i = 0; i < 4; i++) {
        if (st_log->dlc[i] > 0) {
            fprintf(f, "  step%d RX7E8(%u): %02X %02X %02X %02X %02X %02X %02X %02X\n",
                    i + 1, (unsigned)st_log->dlc[i],
                    st_log->raw[i][0], st_log->raw[i][1],
                    st_log->raw[i][2], st_log->raw[i][3],
                    st_log->raw[i][4], st_log->raw[i][5],
                    st_log->raw[i][6], st_log->raw[i][7]);
        } else {
            fprintf(f, "  step%d RX7E8: NONE\n", i + 1);
        }
    }
    fclose(f);
}

void gt86_can_flush_pending_logs(void) {
    if (!s_log_flush_mutex) {
        return;
    }
    if (__atomic_load_n(&s_dtc_hist_pending, __ATOMIC_ACQUIRE)) {
        gt86_dtc_result_t dtc_copy;
        bool has_dtc = false;
        if (xSemaphoreTake(s_log_flush_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            if (__atomic_exchange_n(&s_dtc_hist_pending, false, __ATOMIC_ACQ_REL)) {
                dtc_copy = s_dtc_hist_stage;
                has_dtc = true;
            }
            xSemaphoreGive(s_log_flush_mutex);
        }
        if (has_dtc) {
            gt86_dtc_history_append(&dtc_copy);
        }
    }
    if (__atomic_load_n(&s_fan_log_pending, __ATOMIC_ACQUIRE)) {
        fan_probe_log_stage_t fan_copy;
        bool has_fan = false;
        if (xSemaphoreTake(s_log_flush_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            if (__atomic_exchange_n(&s_fan_log_pending, false, __ATOMIC_ACQ_REL)) {
                fan_copy = s_fan_log_stage;
                has_fan = true;
            }
            xSemaphoreGive(s_log_flush_mutex);
        }
        if (has_fan) {
            fan_probe_save_log(&fan_copy);
        }
    }
}

static void fan_probe_on_rx(const uint8_t *data, uint8_t dlc) {
    if (s_fan_probe_step < 1 || s_fan_probe_step > 4 || dlc < 3) return;
    /* Ignore leftover Mode 01 (0x41) OBD responses */
    if (data[1] == 0x41) return;

    uint8_t idx = (uint8_t)(s_fan_probe_step - 1);
    uint8_t copy_len = (dlc > 8) ? 8 : dlc;
    memset(s_fan_probe_raw[idx], 0, 8);
    memcpy(s_fan_probe_raw[idx], data, copy_len);
    s_fan_probe_dlc[idx] = copy_len;

    if (data[1] == 0x7F) {
        if (dlc >= 4) {
            snprintf(s_fan_probe_r[idx], sizeof(s_fan_probe_r[idx]), "7F%02X%02X",
                     (unsigned)data[2], (unsigned)data[3]);
        } else {
            snprintf(s_fan_probe_r[idx], sizeof(s_fan_probe_r[idx]), "7F%02X",
                     (unsigned)data[2]);
        }
    } else {
        snprintf(s_fan_probe_r[idx], sizeof(s_fan_probe_r[idx]), "%02X%02X",
                 (unsigned)data[1], (unsigned)data[2]);
    }
    ESP_LOGW(TAG, "FAN_PROBE[%u] RX 7E8: %02X %02X %02X %02X %02X %02X",
             (unsigned)s_fan_probe_step,
             data[0], data[1], data[2],
             (dlc > 3) ? data[3] : 0,
             (dlc > 4) ? data[4] : 0, (dlc > 5) ? data[5] : 0);
}

static void fan_probe_send_step(uint8_t step, int64_t now_ms) {
    static const uint8_t payloads[4][8] = {
        { 0x02, 0x10, 0x03, 0x55, 0x55, 0x55, 0x55, 0x55 }, /* 1: UDS Extended Session */
        { 0x04, 0x30, 0x04, 0x07, 0x01, 0x55, 0x55, 0x55 }, /* 2: Toyota Mode 30 LID 04 Fan */
        { 0x04, 0x30, 0x03, 0x07, 0x01, 0x55, 0x55, 0x55 }, /* 3: Toyota Mode 30 LID 03 Alt */
        { 0x05, 0x2F, 0x01, 0x04, 0x03, 0x01, 0x55, 0x55 }, /* 4: UDS Mode 2F IOCBI Probe */
    };
    twai_message_t req = {
        .identifier       = GT86_CAN_ID_OBD_REQ,
        .data_length_code = 8,
    };
    memcpy(req.data, payloads[step - 1], 8);
    s_fan_probe_step    = step;
    s_fan_probe_step_ms = now_ms;
    gt86_can_transmit(&req, pdMS_TO_TICKS(10));
    ESP_LOGW(TAG, "FAN_PROBE[%u] TX 7E0: %02X %02X %02X %02X %02X",
             (unsigned)step, req.data[0], req.data[1], req.data[2], req.data[3], req.data[4]);
}

static void fan_probe_tick(int64_t now_ms) {
    if (__atomic_exchange_n(&s_fan_probe_abort, false, __ATOMIC_ACQ_REL)) {
        s_fan_probe_step = 0;
        __atomic_store_n(&s_fan_probe_req, false, __ATOMIC_RELEASE);
        return;
    }
    if (s_dtc_scan_state != DTC_SCAN_IDLE) return;

    if (s_fan_probe_step == 0) {
        if (__atomic_exchange_n(&s_fan_probe_req, false, __ATOMIC_ACQ_REL)) {
            for (int i = 0; i < 4; i++) {
                strcpy(s_fan_probe_r[i], "--");
                s_fan_probe_dlc[i] = 0;
                memset(s_fan_probe_raw[i], 0, 8);
            }
            if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                snprintf(s_fan_probe_summary, sizeof(s_fan_probe_summary), "PROBING ECU 7E0...");
                xSemaphoreGive(s_telemetry_mutex);
            }
            fan_probe_send_step(1, now_ms);
        }
        return;
    }

    if ((now_ms - s_fan_probe_step_ms) >= 180) {
        if (s_fan_probe_step < 4) {
            fan_probe_send_step((uint8_t)(s_fan_probe_step + 1), now_ms);
        } else {
            s_fan_probe_step = 0;
            char line[64];
            snprintf(line, sizeof(line), "10:%s 30:%s/%s 2F:%s",
                     s_fan_probe_r[0], s_fan_probe_r[1], s_fan_probe_r[2], s_fan_probe_r[3]);
            ESP_LOGW(TAG, "FAN_PROBE DONE -> %s", line);
            if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                strncpy(s_fan_probe_summary, line, sizeof(s_fan_probe_summary) - 1);
                s_fan_probe_summary[sizeof(s_fan_probe_summary) - 1] = '\0';
                xSemaphoreGive(s_telemetry_mutex);
            }
            if (s_log_flush_mutex && xSemaphoreTake(s_log_flush_mutex, pdMS_TO_TICKS(2)) == pdTRUE) {
                s_fan_log_stage.now_ms = now_ms;
                snprintf(s_fan_log_stage.summary, sizeof(s_fan_log_stage.summary), "%s", line);
                memcpy(s_fan_log_stage.raw, s_fan_probe_raw, sizeof(s_fan_log_stage.raw));
                memcpy(s_fan_log_stage.dlc, s_fan_probe_dlc, sizeof(s_fan_log_stage.dlc));
                __atomic_store_n(&s_fan_log_pending, true, __ATOMIC_RELEASE);
                xSemaphoreGive(s_log_flush_mutex);
            }
        }
    }
}

/* Non-blocking Fan-OFF 2-frame sequence (avoids vTaskDelay on Core 1 LVGL UI thread) */
static volatile uint8_t s_fan_off_seq = 0; /* 0=idle, 1=send fan_off, 2=wait 25ms & send def_sess */
static int64_t          s_fan_off_due_ms = 0;

/* Non-blocking UDS 0x23 (primary) / Subaru SSM 0xA8 (fallback) Knock & RAM Polling
 * (FLKC 0xFFF8B048, FBKC 0xFFF8AFAC, IAM 0xFFF8119C) */
typedef enum {
    SSM_KNOCK_IDLE = 0,
    SSM_KNOCK_WAIT_FC,
    SSM_KNOCK_SEND_CF2,
    SSM_KNOCK_WAIT_FC2,
    SSM_KNOCK_WAIT_RESP,
} ssm_knock_state_t;

typedef enum {
    RAM_PROTO_UDS23  = 0, /* Single-frame UDS 0x23 ReadMemoryByAddress (GT86/BRZ ZN6 native) */
    RAM_PROTO_SSM_A8 = 1, /* Multi-frame ISO-TP SSM 0xA8 ReadAddress (legacy Subaru fallback) */
} ram_proto_t;

static ssm_knock_state_t s_ssm_state          = SSM_KNOCK_IDLE;
static uint8_t           s_ssm_req_kind       = 0; /* 0=FLKC, 1=FBKC, 2=IAM, 3=WOT_STD6 */
static bool              s_ssm_req_is_uds23   = false;
static ram_proto_t       s_ram_proto          = RAM_PROTO_UDS23;
static bool              s_ram_proto_locked   = false;
static uint8_t           s_ram_switch_cnt     = 0;
static int64_t           s_ssm_state_ms       = 0;
static int64_t           s_ssm_cf2_due_us     = 0;
static uint8_t           s_ram_consec_err     = 0;
static int64_t           s_ram_backoff_until  = 0;
static uint8_t           s_std6_consec_to     = 0;
static int64_t           s_std6_backoff_until = 0;
static uint8_t           s_ssm_cf1[8]         = {0};
static uint8_t           s_ssm_cf2[8]         = {0};
static QueueHandle_t     s_inject_rx_queue    = NULL;

static void ram_proto_on_error(int64_t now_ms, bool force_switch) {
    s_ram_consec_err++;
    if (!s_ram_proto_locked && (force_switch || s_ram_consec_err >= 3U)) {
        s_ram_proto = (s_ram_proto == RAM_PROTO_UDS23) ? RAM_PROTO_SSM_A8 : RAM_PROTO_UDS23;
        s_ram_consec_err = 0;
        s_ram_switch_cnt++;
        ESP_LOGW(TAG, "Switching knock/IAM RAM poll protocol to %s",
                 (s_ram_proto == RAM_PROTO_UDS23) ? "UDS 0x23" : "SSM 0xA8");
        if (s_ram_switch_cnt >= 2U) {
            s_ram_backoff_until = now_ms + 10000LL;
            s_ram_switch_cnt = 0;
        }
    } else if (s_ram_consec_err >= 5U) {
        s_ram_backoff_until = now_ms + 10000LL;
        s_ram_consec_err = 0;
    }
}

__attribute__((unused))
static bool ssm_wot_std6_start(int64_t now_ms) {
    if (now_ms < s_std6_backoff_until) return false;

    /* 20-byte ISO-TP payload: A8 00 + 6 x 3-byte standard SSM2 addresses:
     *   [0] 0x00001D MAF Voltage      (x / 50.0 V)
     *   [1] 0x000022 Knock Correction ((x - 128) / 2.0 deg)
     *   [2] 0x000038 VVT Intake R     (x - 50 deg)
     *   [3] 0x000039 VVT Intake L     (x - 50 deg)
     *   [4] 0x000118 VVT Exhaust R    (x - 50 deg)
     *   [5] 0x000119 VVT Exhaust L    (x - 50 deg)
     * Response is a SINGLE 7-byte frame: 07 E8 v0 v1 v2 v3 v4 v5! */
    twai_message_t ff = {
        .identifier       = GT86_CAN_ID_OBD_REQ,
        .data_length_code = 8,
        .data             = { 0x10, 0x14, GT86_SSM_CMD_READ_ADDR, 0x00, 0x00, 0x00, 0x1D, 0x00 },
    };
    s_ssm_cf1[0] = 0x21; s_ssm_cf1[1] = 0x00; s_ssm_cf1[2] = 0x22;
    s_ssm_cf1[3] = 0x00; s_ssm_cf1[4] = 0x00; s_ssm_cf1[5] = 0x38;
    s_ssm_cf1[6] = 0x00; s_ssm_cf1[7] = 0x00;

    s_ssm_cf2[0] = 0x22; s_ssm_cf2[1] = 0x39;
    s_ssm_cf2[2] = 0x00; s_ssm_cf2[3] = 0x01; s_ssm_cf2[4] = 0x18;
    s_ssm_cf2[5] = 0x00; s_ssm_cf2[6] = 0x01; s_ssm_cf2[7] = 0x19;

    if (gt86_can_transmit(&ff, 0) == ESP_OK) {
        s_ssm_req_kind     = 3;
        s_ssm_req_is_uds23 = false;
        s_ssm_state        = SSM_KNOCK_WAIT_FC;
        s_ssm_state_ms     = now_ms;
        return true;
    }
    return false;
}

static int64_t isotp_stmin_to_us(uint8_t stmin) {
    if (stmin <= 0x7FU) {
        return (int64_t)stmin * 1000LL;
    }
    if (stmin >= 0xF1U && stmin <= 0xF9U) {
        return (int64_t)(stmin - 0xF0U) * 100LL;
    }
    return 10000LL; /* Reserved values -> safe 10ms fallback */
}

static bool ssm_knock_start(uint8_t kind, uint32_t addr24, int64_t now_ms) {
    if (now_ms < s_ram_backoff_until) return false;

    if (s_ram_proto == RAM_PROTO_UDS23) {
        /* Single-frame UDS Service 0x23 ReadMemoryByAddress (ISO 14229-1):
         * 07 23 14 FF [addr24:3] [len] -> reads 4B BE float32 (or 2B BE uint16 for kind==4 MAF Voltage).
         * Response is a single frame: 05 63 b0 b1 b2 b3 (or 03 63 hi lo). */
        uint8_t read_len = (kind == 4U) ? 0x02U : 0x04U;
        twai_message_t req = {
            .identifier       = GT86_CAN_ID_OBD_REQ,
            .data_length_code = 8,
            .data             = {
                0x07, GT86_UDS_CMD_READ_MEM, GT86_UDS_ALFID_LEN1_ADDR4,
                0xFF,
                (uint8_t)((addr24 >> 16) & 0xFFU),
                (uint8_t)((addr24 >> 8)  & 0xFFU),
                (uint8_t)(addr24 & 0xFFU),
                read_len
            },
        };
        if (gt86_can_transmit(&req, 0) == ESP_OK) {
            s_ssm_req_kind     = kind;
            s_ssm_req_is_uds23 = true;
            s_ssm_state        = SSM_KNOCK_WAIT_RESP;
            s_ssm_state_ms     = now_ms;
            return true;
        }
        return false;
    }

    uint32_t a0 = addr24 & 0xFFFFFFU;
    uint32_t a1 = (addr24 + 1U) & 0xFFFFFFU;
    uint32_t a2 = (addr24 + 2U) & 0xFFFFFFU;
    uint32_t a3 = (addr24 + 3U) & 0xFFFFFFU;

    /* 14-byte ISO-TP payload: A8 00 [a0(3)] [a1(3)] [a2(3)] [a3(3)] */
    twai_message_t ff = {
        .identifier       = GT86_CAN_ID_OBD_REQ,
        .data_length_code = 8,
        .data             = {
            0x10, 0x0E, GT86_SSM_CMD_READ_ADDR, 0x00,
            (uint8_t)(a0 >> 16), (uint8_t)(a0 >> 8), (uint8_t)(a0),
            (uint8_t)(a1 >> 16)
        },
    };
    s_ssm_cf1[0] = 0x21;
    s_ssm_cf1[1] = (uint8_t)(a1 >> 8);
    s_ssm_cf1[2] = (uint8_t)(a1);
    s_ssm_cf1[3] = (uint8_t)(a2 >> 16);
    s_ssm_cf1[4] = (uint8_t)(a2 >> 8);
    s_ssm_cf1[5] = (uint8_t)(a2);
    s_ssm_cf1[6] = (uint8_t)(a3 >> 16);
    s_ssm_cf1[7] = (uint8_t)(a3 >> 8);

    s_ssm_cf2[0] = 0x22;
    s_ssm_cf2[1] = (uint8_t)(a3);
    s_ssm_cf2[2] = 0x00;
    s_ssm_cf2[3] = 0x00;
    s_ssm_cf2[4] = 0x00;
    s_ssm_cf2[5] = 0x00;
    s_ssm_cf2[6] = 0x00;
    s_ssm_cf2[7] = 0x00;

    if (gt86_can_transmit(&ff, 0) == ESP_OK) {
        s_ssm_req_kind     = kind;
        s_ssm_req_is_uds23 = false;
        s_ssm_state        = SSM_KNOCK_WAIT_FC;
        s_ssm_state_ms     = now_ms;
        return true;
    }
    return false;
}

static bool ssm_knock_on_rx(const uint8_t *data, uint8_t dlc) {
    if (s_ssm_state == SSM_KNOCK_IDLE || !data || dlc < 3) return false;

    uint8_t pci_type = data[0] & 0xF0U;
    if ((s_ssm_state == SSM_KNOCK_WAIT_FC || s_ssm_state == SSM_KNOCK_WAIT_FC2) && pci_type == 0x30U) {
        uint8_t fs = data[0] & 0x0FU;
        if (fs == 0x01U) { /* Flow Control: WAIT -> extend timeout */
            s_ssm_state_ms = esp_timer_get_time() / 1000LL;
            return true;
        }
        if (fs != 0x00U) { /* OVFLW or invalid */
            s_ssm_state = SSM_KNOCK_IDLE;
            return true;
        }
        int64_t now_us = esp_timer_get_time();
        int64_t st_us  = isotp_stmin_to_us(data[2]);
        if (s_ssm_state == SSM_KNOCK_WAIT_FC) {
            twai_message_t cf1 = { .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8 };
            memcpy(cf1.data, s_ssm_cf1, 8);
            if (gt86_can_transmit(&cf1, 0) != ESP_OK) {
                s_ssm_state = SSM_KNOCK_IDLE;
                return true;
            }
            if (data[1] == 1U) {
                /* ECU requested Block Size = 1 -> wait for 2nd Flow Control before CF2 */
                s_ssm_state    = SSM_KNOCK_WAIT_FC2;
                s_ssm_state_ms = now_us / 1000LL;
            } else if (st_us == 0) {
                twai_message_t cf2 = { .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8 };
                memcpy(cf2.data, s_ssm_cf2, 8);
                s_ssm_state    = (gt86_can_transmit(&cf2, 0) == ESP_OK) ? SSM_KNOCK_WAIT_RESP : SSM_KNOCK_IDLE;
                s_ssm_state_ms = now_us / 1000LL;
            } else {
                /* Non-blocking STmin defer: ssm_knock_tick() sends CF2 once due */
                s_ssm_cf2_due_us = now_us + st_us;
                s_ssm_state      = SSM_KNOCK_SEND_CF2;
                s_ssm_state_ms   = now_us / 1000LL;
            }
        } else { /* SSM_KNOCK_WAIT_FC2 -> send CF2 */
            twai_message_t cf2 = { .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8 };
            memcpy(cf2.data, s_ssm_cf2, 8);
            s_ssm_state    = (gt86_can_transmit(&cf2, 0) == ESP_OK) ? SSM_KNOCK_WAIT_RESP : SSM_KNOCK_IDLE;
            s_ssm_state_ms = now_us / 1000LL;
        }
        return true;
    }

    /* Handle Negative Response (0x7F) in any waiting state so we don't stall for 150ms */
    if (pci_type == 0x00U && dlc >= 4 && data[1] == 0x7FU) {
        uint8_t rej_sid = data[2];
        uint8_t nrc     = data[3];
        if ((s_ssm_req_is_uds23 && rej_sid == GT86_UDS_CMD_READ_MEM) ||
            (!s_ssm_req_is_uds23 && rej_sid == GT86_SSM_CMD_READ_ADDR)) {
            int64_t now_ms = esp_timer_get_time() / 1000LL;
            static int64_t s_last_nrc_log_ms = 0;
            if (now_ms - s_last_nrc_log_ms >= 5000LL) {
                s_last_nrc_log_ms = now_ms;
                ESP_LOGW(TAG, "RAM/SSM NRC: sid=0x%02X nrc=0x%02X kind=%u",
                         (unsigned)rej_sid, (unsigned)nrc, (unsigned)s_ssm_req_kind);
            }
            if (s_ssm_req_kind == 3) {
                s_std6_consec_to++;
                if (s_std6_consec_to >= 3U || nrc == 0x11U) {
                    s_std6_backoff_until = now_ms + 30000LL;
                    s_std6_consec_to = 0;
                }
            } else {
                ram_proto_on_error(now_ms, (nrc == 0x11U || nrc == 0x12U));
            }
            s_ssm_state = SSM_KNOCK_IDLE;
            return true;
        }
    }

    if (s_ssm_state == SSM_KNOCK_WAIT_RESP && pci_type == 0x00U) {
        uint8_t sf_len = data[0] & 0x0FU;
        if (s_ssm_req_kind == 3 && !s_ssm_req_is_uds23 &&
            dlc >= 8 && sf_len >= 7 && data[1] == GT86_SSM_RESP_READ_ADDR) {
            if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                s_telemetry.maf_voltage      = (float)data[2] * 0.02f;
                s_telemetry.maf_volt_valid   = true;
                s_telemetry.knock_corr_deg   = ((float)data[3] - 128.0f) * 0.5f;
                s_telemetry.knock_corr_valid = true;
                s_telemetry.vvt_int_r_deg    = (float)data[4] - 50.0f;
                s_telemetry.vvt_int_l_deg    = (float)data[5] - 50.0f;
                s_telemetry.vvt_exh_r_deg    = (float)data[6] - 50.0f;
                s_telemetry.vvt_exh_l_deg    = (float)data[7] - 50.0f;
                xSemaphoreGive(s_telemetry_mutex);
            }
            s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
            s_std6_consec_to   = 0;
            s_ssm_state        = SSM_KNOCK_IDLE;
            return true;
        }
        uint8_t expected_resp = s_ssm_req_is_uds23 ? GT86_UDS_RESP_READ_MEM : GT86_SSM_RESP_READ_ADDR;
        if (s_ssm_req_kind == 4U && dlc >= 4 && sf_len >= 3 && data[1] == expected_resp) {
            uint16_t raw_u16 = (uint16_t)(((uint16_t)data[2] << 8) | (uint16_t)data[3]);
            float val = (float)raw_u16 * (5.0f / 65536.0f);
            if (isfinite(val) && val >= 0.0f && val <= 5.5f) {
                if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    s_telemetry.maf_voltage    = val;
                    s_telemetry.maf_volt_valid = true;
                    xSemaphoreGive(s_telemetry_mutex);
                }
            }
            s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
            s_ram_consec_err   = 0;
            s_ram_switch_cnt   = 0;
            s_ssm_state        = SSM_KNOCK_IDLE;
            return true;
        }
        if ((s_ssm_req_kind <= 2U || s_ssm_req_kind == 5U) &&
            dlc >= 6 && sf_len >= 5 && data[1] == expected_resp) {
            uint32_t raw_u32 = ((uint32_t)data[2] << 24) | ((uint32_t)data[3] << 16) |
                               ((uint32_t)data[4] << 8)  | (uint32_t)data[5];
            float val = 0.0f;
            memcpy(&val, &raw_u32, sizeof(val));
            if (!s_ram_proto_locked) {
                s_ram_proto_locked = true;
                ESP_LOGI(TAG, "Knock/IAM RAM poll locked to %s (kind=%u raw=0x%08lX val=%.3f)",
                         s_ssm_req_is_uds23 ? "UDS 0x23" : "SSM 0xA8",
                         (unsigned)s_ssm_req_kind, (unsigned long)raw_u32, (double)val);
            }
            bool in_range = false;
            if (isfinite(val)) {
                if (s_ssm_req_kind == 0U || s_ssm_req_kind == 1U) {
                    in_range = (val >= -15.0f && val <= 15.0f);
                } else if (s_ssm_req_kind == 2U) {
                    in_range = (val >= 0.0f && val <= 1.5f);
                } else if (s_ssm_req_kind == 5U) {
                    in_range = (val >= -15.0f && val <= 20.0f);
                }
            }
            if (in_range) {
                if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    if (s_ssm_req_kind == 0U) {
                        s_telemetry.flkc_deg   = val;
                        s_telemetry.flkc_valid = true;
                    } else if (s_ssm_req_kind == 1U) {
                        s_telemetry.fbkc_deg   = val;
                        s_telemetry.fbkc_valid = true;
                    } else if (s_ssm_req_kind == 2U) {
                        s_telemetry.iam       = val;
                        s_telemetry.iam_valid = true;
                    } else if (s_ssm_req_kind == 5U) {
                        s_telemetry.knock_corr_deg   = val;
                        s_telemetry.knock_corr_valid = true;
                    }
                    xSemaphoreGive(s_telemetry_mutex);
                }
            } else {
                static int64_t s_last_oor_log_ms = 0;
                int64_t now_ms = esp_timer_get_time() / 1000LL;
                if (now_ms - s_last_oor_log_ms >= 5000LL) {
                    s_last_oor_log_ms = now_ms;
                    ESP_LOGW(TAG, "RAM float out-of-range: kind=%u raw=0x%08lX (CALID mismatch?)",
                             (unsigned)s_ssm_req_kind, (unsigned long)raw_u32);
                }
            }
            s_last_obd_resp_ms = esp_timer_get_time() / 1000LL;
            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
            s_ram_consec_err   = 0;
            s_ram_switch_cnt   = 0;
            s_ssm_state        = SSM_KNOCK_IDLE;
            return true;
        }
    }
    return false;
}

static void ssm_knock_tick(int64_t now_ms) {
    /* Process non-blocking Fan-OFF 2-frame sequence safely on CAN RX task */
    uint8_t foff = __atomic_load_n(&s_fan_off_seq, __ATOMIC_ACQUIRE);
    if (foff == 1U) {
        twai_message_t fan_off = {
            .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8,
            .data = { 0x04, 0x30, 0x04, 0x00, 0x00, 0x55, 0x55, 0x55 }
        };
        gt86_can_transmit(&fan_off, 0);
        s_fan_off_due_ms = now_ms + 25;
        __atomic_store_n(&s_fan_off_seq, 2U, __ATOMIC_RELEASE);
    } else if (foff == 2U && now_ms >= s_fan_off_due_ms) {
        twai_message_t def_sess = {
            .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8,
            .data = { 0x02, 0x10, 0x01, 0x55, 0x55, 0x55, 0x55, 0x55 }
        };
        gt86_can_transmit(&def_sess, 0);
        __atomic_store_n(&s_fan_off_seq, 0U, __ATOMIC_RELEASE);
    }

    if (s_ssm_state == SSM_KNOCK_SEND_CF2) {
        int64_t now_us = esp_timer_get_time();
        if (now_us >= s_ssm_cf2_due_us) {
            twai_message_t cf2 = { .identifier = GT86_CAN_ID_OBD_REQ, .data_length_code = 8 };
            memcpy(cf2.data, s_ssm_cf2, 8);
            s_ssm_state    = (gt86_can_transmit(&cf2, 0) == ESP_OK) ? SSM_KNOCK_WAIT_RESP : SSM_KNOCK_IDLE;
            s_ssm_state_ms = now_ms;
        }
        return;
    }

    if (s_ssm_state != SSM_KNOCK_IDLE && (now_ms - s_ssm_state_ms) > 150) {
        s_ssm_state = SSM_KNOCK_IDLE;
        if (s_ssm_req_kind == 3) {
            s_std6_consec_to++;
            if (s_std6_consec_to >= 3U) {
                s_std6_backoff_until = now_ms + 30000LL;
                s_std6_consec_to = 0;
            }
        } else {
            ram_proto_on_error(now_ms, false);
        }
    }
}

static bool process_rx_message(const twai_message_t *msg, bool count_rx) {
    /* DTC scan has highest priority on diagnostic responses so Fan probe never steals 0x7E8 */
    if (s_dtc_scan_state != DTC_SCAN_IDLE && dtc_is_diag_resp_id(msg->identifier)) {
        dtc_isotp_on_frame(msg->identifier, msg->data, msg->data_length_code);
        if (count_rx) {
            s_rx_count_pending++;
        }
        return true;
    }
    if (s_fan_probe_step != 0 && msg->identifier == GT86_CAN_ID_OBD_RESP) {
        fan_probe_on_rx(msg->data, msg->data_length_code);
        if (count_rx) {
            s_rx_count_pending++;
        }
        return true;
    }
    if (s_ssm_state != SSM_KNOCK_IDLE && msg->identifier == GT86_CAN_ID_OBD_RESP) {
        if (ssm_knock_on_rx(msg->data, msg->data_length_code)) {
            if (count_rx) {
                s_rx_count_pending++;
            }
            return true;
        }
    }
    bool parsed = gt86_can_parse_frame(msg->identifier, msg->data, msg->data_length_code);
    if (parsed) {
        if (count_rx) {
            s_rx_count_pending++;
        }
        if (s_user_rx_cb != NULL) {
            s_user_rx_cb(msg, NULL, s_user_rx_ctx);
        }
    }
    return parsed;
}

esp_err_t gt86_can_enqueue_rx(const twai_message_t *msg) {
    if (msg == NULL) return ESP_ERR_INVALID_ARG;
    if (s_is_running && s_inject_rx_queue != NULL) {
        return (xQueueSend(s_inject_rx_queue, msg, 0) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
    }
    process_rx_message(msg, false);
    return ESP_OK;
}

/* ============================================================================
 * FreeRTOS RX & Bus Error Recovery Task
 * ============================================================================ */

static volatile uint8_t s_can_dump_mode = 0;   /* 0=OFF, 1=changed(skip 100Hz chassis/rpm), 2=changed(ALL) */
static volatile int64_t s_diag_tx_until_ms = 0;

typedef struct {
    uint32_t id;
    int64_t  last_log_ms;
    uint8_t  dlc;
    uint8_t  data[8];
    bool     used;
} can_dump_entry_t;

static can_dump_entry_t s_dump_cache[48];

void gt86_can_set_dump_mode(uint8_t mode) {
    if (mode > 2) mode = 2;
    __atomic_store_n(&s_can_dump_mode, mode, __ATOMIC_RELEASE);
    ESP_LOGW(TAG, "CANDUMP mode -> %u", (unsigned)mode);
}

esp_err_t gt86_can_diag_tx(const uint8_t *data, uint8_t len) {
    if (__atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!data || len == 0 || len > 8) return ESP_ERR_INVALID_ARG;
    int64_t now_ms = esp_timer_get_time() / 1000LL;
    __atomic_store_n(&s_diag_tx_until_ms, now_ms + 500, __ATOMIC_RELEASE);
    twai_message_t req = {
        .identifier       = GT86_CAN_ID_OBD_REQ,
        .data_length_code = 8,
        .data             = { 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55 },
    };
    memcpy(req.data, data, len);
    esp_err_t err = gt86_can_transmit(&req, pdMS_TO_TICKS(20));
    ESP_LOGW(TAG, "DIAG_TX 7E0 (%u): %02X %02X %02X %02X %02X %02X %02X %02X (err=%d)",
             (unsigned)len,
             req.data[0], req.data[1], req.data[2], req.data[3],
             req.data[4], req.data[5], req.data[6], req.data[7], (int)err);
    return err;
}

static void can_dump_process(const twai_message_t *msg, int64_t now_ms) {
    uint8_t mode = __atomic_load_n(&s_can_dump_mode, __ATOMIC_ACQUIRE);
    if (mode == 0) return;
    if (mode == 1) {
        if (msg->identifier == GT86_CAN_ID_STEERING_YAW ||
            msg->identifier == GT86_CAN_ID_SPEED_BRAKE ||
            msg->identifier == GT86_CAN_ID_WHEEL_SPEEDS ||
            msg->identifier == GT86_CAN_ID_ENGINE_RPM ||
            msg->identifier == GT86_CAN_ID_OBD_RESP) {
            return;
        }
    }
    int slot = -1;
    for (int i = 0; i < 48; i++) {
        if (s_dump_cache[i].used && s_dump_cache[i].id == msg->identifier) {
            slot = i;
            break;
        }
        if (!s_dump_cache[i].used && slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) return;
    uint8_t dlc = (msg->data_length_code > 8) ? 8 : msg->data_length_code;
    bool changed = (!s_dump_cache[slot].used ||
                    s_dump_cache[slot].dlc != dlc ||
                    memcmp(s_dump_cache[slot].data, msg->data, dlc) != 0);
    if (changed && (!s_dump_cache[slot].used || (now_ms - s_dump_cache[slot].last_log_ms) >= 100)) {
        s_dump_cache[slot].used        = true;
        s_dump_cache[slot].id          = msg->identifier;
        s_dump_cache[slot].dlc         = dlc;
        s_dump_cache[slot].last_log_ms = now_ms;
        memset(s_dump_cache[slot].data, 0, 8);
        memcpy(s_dump_cache[slot].data, msg->data, dlc);
        ESP_LOGW(TAG, "CANDUMP %03" PRIX32 " (%u): %02X %02X %02X %02X %02X %02X %02X %02X",
                 msg->identifier, (unsigned)dlc,
                 s_dump_cache[slot].data[0], s_dump_cache[slot].data[1],
                 s_dump_cache[slot].data[2], s_dump_cache[slot].data[3],
                 s_dump_cache[slot].data[4], s_dump_cache[slot].data[5],
                 s_dump_cache[slot].data[6], s_dump_cache[slot].data[7]);
    }
}

static void gt86_can_send_door_lock(bool lock) {
    /* Toyota/GT86 BIU (0x750, sub-address 0x40) Mode 30 Door Lock / Unlock:
     *   Lock   : 40 05 30 11 00 80 00 00
     *   Unlock : 40 05 30 11 00 40 00 00 */
    twai_message_t msg = {
        .identifier       = 0x750,
        .data_length_code = 8,
        .data             = { 0x40, 0x05, 0x30, 0x11, 0x00, lock ? 0x80 : 0x40, 0x00, 0x00 },
    };
    gt86_can_transmit(&msg, pdMS_TO_TICKS(10));
    ESP_LOGW(TAG, "Auto Door %s TX 0x750", lock ? "LOCK" : "UNLOCK");
}

static void gt86_can_auto_door_lock_tick(int64_t now_ms) {
    static bool s_hb_init = false;
    static bool s_prev_hb = false;

    float spd = 0.0f;
    bool hb = false;
    bool auto_door_en = false;
    bool do_lock = false;
    bool do_unlock = false;
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        spd = s_telemetry.speed_kmh;
        hb  = s_telemetry.handbrake_on;
        auto_door_en = s_vctrl.auto_door_lock;
        if (auto_door_en && s_last_hw_rx_ms > 0 && (now_ms - s_last_hw_rx_ms) <= 2000) {
            /* 1. Speed-linked Auto Door Lock (>= 20 km/h with handbrake down) */
            if (!s_auto_locked_once && spd >= 20.0f && !hb) {
                s_auto_locked_once = true;
                do_lock = true;
            }
            /* 2. Handbrake-Up Auto Door Unlock (stopped < 2 km/h, handbrake 0 -> 1) */
            if (s_hb_init && !s_prev_hb && hb && spd < 2.0f) {
                s_auto_locked_once = false;
                do_unlock = true;
            }
        }
        xSemaphoreGive(s_telemetry_mutex);
    } else {
        return;
    }

    if (do_lock) {
        gt86_can_send_door_lock(true);
    }
    if (do_unlock) {
        gt86_can_send_door_lock(false);
    }

    s_prev_hb = hb;
    s_hb_init = true;
}

static void gt86_can_rx_task(void *pvParameters) {
    ESP_LOGI(TAG, "CAN RX task started on core %d (priority %d)",
             xPortGetCoreID(), uxTaskPriorityGet(NULL));

    twai_message_t rx_msg;
    uint32_t alerts_triggered = 0;
    int64_t last_obd_poll_ms = 0;
    int64_t last_diag_poll_ms = 0;
    uint8_t obd_poll_step = 0;

    while (s_is_running) {
        /* Safe handshake pause when switching TWAI between NORMAL and LISTEN_ONLY */
        if (__atomic_load_n(&s_rx_pause_req, __ATOMIC_ACQUIRE)) {
            while (s_is_running && __atomic_load_n(&s_rx_pause_req, __ATOMIC_ACQUIRE)) {
                __atomic_store_n(&s_rx_paused_ack, true, __ATOMIC_RELEASE);
                vTaskDelay(pdMS_TO_TICKS(5));
            }
            __atomic_store_n(&s_rx_paused_ack, false, __ATOMIC_RELEASE);
            if (!s_is_running) {
                break;
            }
            continue;
        }

        if (!__atomic_load_n(&s_twai_installed, __ATOMIC_ACQUIRE)) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        /* Fast-path Passive Listen-Only Sniffer mode: zero TX, skip telemetry & OBD polling */
        if (__atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
            esp_err_t rx_res = twai_receive(&rx_msg, pdMS_TO_TICKS(10));
            if (rx_res == ESP_OK) {
                int burst = 0;
                do {
                    gt86_can_raw_rx_cb_t raw_cb = __atomic_load_n(&s_raw_rx_cb, __ATOMIC_ACQUIRE);
                    if (raw_cb == NULL) {
                        break;
                    }
                    raw_cb(esp_timer_get_time(), &rx_msg);
                    s_rx_count_pending++;
                    burst++;
                } while (burst < 64 &&
                         !__atomic_load_n(&s_rx_pause_req, __ATOMIC_ACQUIRE) &&
                         twai_receive(&rx_msg, 0) == ESP_OK);
            } else if (rx_res != ESP_ERR_TIMEOUT) {
                if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    s_stats.rx_err_count++;
                    xSemaphoreGive(s_stats_mutex);
                }
            }

            int64_t now_ms = esp_timer_get_time() / 1000LL;
            if ((now_ms - last_diag_poll_ms) >= 200) {
                last_diag_poll_ms = now_ms;
                uint32_t pending_rx = s_rx_count_pending;
                s_rx_count_pending = 0;

                if (twai_read_alerts(&alerts_triggered, 0) == ESP_OK && alerts_triggered != 0) {
                    if (alerts_triggered & TWAI_ALERT_RX_QUEUE_FULL) {
                        if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                            s_stats.rx_err_count++;
                            xSemaphoreGive(s_stats_mutex);
                        }
                    }
                    if (alerts_triggered & TWAI_ALERT_BUS_ERROR) {
                        if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                            s_stats.bus_err_count++;
                            xSemaphoreGive(s_stats_mutex);
                        }
                    }
                }
                if (pending_rx > 0 && s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    s_stats.rx_count += pending_rx;
                    xSemaphoreGive(s_stats_mutex);
                }
            }
            continue;
        }

        /* 0. Drain software-injected CAN frames (USB PC simulator / onboard demo) on single RX owner task */
        if (s_inject_rx_queue != NULL) {
            twai_message_t inj_msg;
            int drained = 0;
            while (drained < 16 && xQueueReceive(s_inject_rx_queue, &inj_msg, 0) == pdTRUE) {
                process_rx_message(&inj_msg, false);
                drained++;
            }
        }

        /* 1. Receive incoming CAN messages (shorter wait while SSM CF2 timer is pending) */
        TickType_t rx_wait = (s_ssm_state == SSM_KNOCK_SEND_CF2) ? pdMS_TO_TICKS(1) : pdMS_TO_TICKS(10);
        esp_err_t rx_res = twai_receive(&rx_msg, rx_wait);
        int64_t now_ms = esp_timer_get_time() / 1000LL;
        if (rx_res == ESP_OK) {
            if (!rx_msg.rtr && !rx_msg.extd) {
                /* External Diagnostic Tool Auto-Yield detection (ignore self-transmitted frames) */
                if (!rx_msg.self) {
                    uint32_t id = rx_msg.identifier;
                    if (id == 0x7DFU || (id >= 0x7E0U && id <= 0x7E7U) || id == 0x7B0U || id == 0x7C0U) {
                        __atomic_store_n(&s_last_ext_diag_ms, now_ms, __ATOMIC_RELEASE);
                    }
                }
                if (rx_msg.identifier != GT86_CAN_ID_OBD_RESP) {
                    s_last_hw_rx_ms = now_ms;
                }
                int64_t diag_until = __atomic_load_n(&s_diag_tx_until_ms, __ATOMIC_ACQUIRE);
                if (now_ms < diag_until && rx_msg.identifier == GT86_CAN_ID_OBD_RESP &&
                    rx_msg.data_length_code >= 2 && rx_msg.data[1] != 0x41) {
                    ESP_LOGW(TAG, "DIAG_RX 7E8 (%u): %02X %02X %02X %02X %02X %02X %02X %02X",
                             (unsigned)rx_msg.data_length_code,
                             rx_msg.data[0], rx_msg.data[1], rx_msg.data[2], rx_msg.data[3],
                             rx_msg.data[4], rx_msg.data[5], rx_msg.data[6], rx_msg.data[7]);
                }
                can_dump_process(&rx_msg, now_ms);
                process_rx_message(&rx_msg, true);
            }
        } else if (rx_res != ESP_ERR_TIMEOUT) {
            if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                s_stats.rx_err_count++;
                xSemaphoreGive(s_stats_mutex);
            }
        }

        /* Evaluate External Diagnostic Tool Auto-Yield BEFORE all TX state machines (10 s holdoff) */
        int64_t last_ext = __atomic_load_n(&s_last_ext_diag_ms, __ATOMIC_ACQUIRE);
        bool ext_diag_active = (last_ext > 0) && ((now_ms - last_ext) < GT86_EXT_DIAG_HOLDOFF_MS);
        if (ext_diag_active && !s_ext_diag_yielded) {
            s_ext_diag_yielded = true;
            ESP_LOGW(TAG, "External diagnostic tool detected on CAN bus - yielding OBD-II/UDS polling for 10 s");
        } else if (!ext_diag_active && s_ext_diag_yielded) {
            s_ext_diag_yielded = false;
            ESP_LOGI(TAG, "External diagnostic tool silent for 10 s - resuming OBD-II/UDS polling");
        }

        /* 2. Monitor TWAI hardware alerts & bus status at 5 Hz (every 200 ms) instead of per-frame */
        if ((now_ms - last_diag_poll_ms) >= 200) {
            last_diag_poll_ms = now_ms;

            uint32_t pending_rx = s_rx_count_pending;
            s_rx_count_pending = 0;

            if (twai_read_alerts(&alerts_triggered, 0) == ESP_OK && alerts_triggered != 0) {
                /* Bus-Off Condition Detected */
                if (alerts_triggered & TWAI_ALERT_BUS_OFF) {
                    ESP_LOGE(TAG, "TWAI_ALERT_BUS_OFF triggered! Transceiver bus lost.");
                    if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                        s_stats.bus_off_count++;
                        xSemaphoreGive(s_stats_mutex);
                    }

                    if (s_config.auto_recovery) {
                        ESP_LOGW(TAG, "Initiating automatic TWAI bus-off recovery...");
                        gt86_can_recover_bus_off();
                    }
                }

                /* Bus Recovery Completed */
                if (alerts_triggered & TWAI_ALERT_BUS_RECOVERED) {
                    ESP_LOGI(TAG, "TWAI_ALERT_BUS_RECOVERED: Bus recovery complete. Restarting driver...");
                    twai_start();
                    if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                        s_stats.bus_recovery_count++;
                        xSemaphoreGive(s_stats_mutex);
                    }
                }

                /* Bus Errors / Queue Full */
                if (alerts_triggered & TWAI_ALERT_BUS_ERROR) {
                    if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                        s_stats.bus_err_count++;
                        xSemaphoreGive(s_stats_mutex);
                    }
                }
                if (alerts_triggered & TWAI_ALERT_RX_QUEUE_FULL) {
                    ESP_LOGW(TAG, "TWAI RX queue overflow! Consider increasing rx_queue_len.");
                    if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                        s_stats.rx_err_count++;
                        xSemaphoreGive(s_stats_mutex);
                    }
                }
                if (alerts_triggered & TWAI_ALERT_TX_FAILED) {
                    if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                        s_stats.tx_err_count++;
                        xSemaphoreGive(s_stats_mutex);
                    }
                }
            }

            /* Periodic diagnostic status update */
            twai_status_info_t status;
            if (twai_get_status_info(&status) == ESP_OK) {
                if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    s_stats.rx_count += pending_rx;
                    s_stats.tec       = status.tx_error_counter;
                    s_stats.rec       = status.rx_error_counter;
                    s_stats.state     = status.state;
                    xSemaphoreGive(s_stats_mutex);
                }

                /* Secondary check if bus is in bus-off state */
                if (status.state == TWAI_STATE_BUS_OFF && s_config.auto_recovery) {
                    gt86_can_recover_bus_off();
                }
            } else if (pending_rx > 0 && s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                s_stats.rx_count += pending_rx;
                xSemaphoreGive(s_stats_mutex);
            }

            /* Speed-linked Auto Door Lock / Handbrake Unlock state machine (5 Hz, yields to ext diag tool) */
            if (!ext_diag_active) {
                gt86_can_auto_door_lock_tick(now_ms);
            }
        }

        /* 2b. Advance non-blocking multi-module ISO-TP DTC scan / clear, Fan probe & SSM knock state machines */
        if (!ext_diag_active) {
            dtc_scan_tick(now_ms);
            fan_probe_tick(now_ms);
            ssm_knock_tick(now_ms);
        } else if (s_ssm_state != SSM_KNOCK_IDLE) {
            /* Abort any in-flight multi-frame SSM request so no partial frame is sent during ext diag yield */
            s_ssm_state = SSM_KNOCK_IDLE;
        }

        /* 3. Periodic OBD-II Mode 01 AFR & Subaru SSM 0xA8 Polling
         *    - Auto-yields for 10 s whenever an external diagnostic tool is detected on CAN bus
         *    - Normal mode: 20 Hz slot pacing (50 ms/slot)
         *    - WOT mode: Adaptive high-speed polling (fires next slot immediately on ECU reply or 20 ms timeout) */
        if (!ext_diag_active && s_obd_poll_enabled && s_dtc_scan_state == DTC_SCAN_IDLE && s_fan_probe_step == 0 &&
            s_ssm_state == SSM_KNOCK_IDLE &&
            now_ms >= __atomic_load_n(&s_diag_tx_until_ms, __ATOMIC_ACQUIRE)) {
            bool wot_on = __atomic_load_n(&s_wot_mode, __ATOMIC_ACQUIRE);
            bool wot_ready = wot_on &&
                (__atomic_exchange_n(&s_wot_resp_rx, false, __ATOMIC_ACQ_REL) ||
                 (now_ms - last_obd_poll_ms) >= 20);
            if (wot_ready) {
                last_obd_poll_ms = now_ms;
                if (s_last_hw_rx_ms > 0 && (now_ms - s_last_hw_rx_ms) <= 2000) {
                    static uint8_t s_wot_fast_idx = 0;
                    static uint8_t s_wot_slow_idx = 0;
                    uint8_t step = s_wot_fast_idx;
                    s_wot_fast_idx = (uint8_t)((s_wot_fast_idx + 1U) % 8U);

                    if (step == 4U && gt86_can_get_vehicle_profile() == GT86_VEHICLE_GT86_ZN6) {
                        bool sent = false;
#if (GT86_UDS_ADDR_MAF_VOLT_24B != 0U) && (GT86_UDS_ADDR_KNOCK_CORR_24B != 0U)
                        static uint8_t s_wot_extra_toggle = 0;
                        if ((s_wot_extra_toggle++ & 1U) == 0U) {
                            sent = ssm_knock_start(4, GT86_UDS_ADDR_MAF_VOLT_24B, now_ms);
                        } else {
                            sent = ssm_knock_start(5, GT86_UDS_ADDR_KNOCK_CORR_24B, now_ms);
                        }
#elif (GT86_UDS_ADDR_MAF_VOLT_24B != 0U)
                        sent = ssm_knock_start(4, GT86_UDS_ADDR_MAF_VOLT_24B, now_ms);
#elif (GT86_UDS_ADDR_KNOCK_CORR_24B != 0U)
                        sent = ssm_knock_start(5, GT86_UDS_ADDR_KNOCK_CORR_24B, now_ms);
#else
                        sent = ssm_wot_std6_start(now_ms);
#endif
                        if (!sent) {
                            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
                        }
                    } else if (step == 5U && gt86_can_get_vehicle_profile() == GT86_VEHICLE_GT86_ZN6) {
                        if (!ssm_knock_start(0, GT86_SSM_ADDR_FLKC_24B, now_ms)) {
                            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
                        }
                    } else if (step == 6U && gt86_can_get_vehicle_profile() == GT86_VEHICLE_GT86_ZN6) {
                        if (!ssm_knock_start(1, GT86_SSM_ADDR_FBKC_24B, now_ms)) {
                            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
                        }
                    } else if (step == 7U && s_wot_slow_idx == 3U &&
                               gt86_can_get_vehicle_profile() == GT86_VEHICLE_GT86_ZN6) {
                        s_wot_slow_idx = 0;
                        if (!ssm_knock_start(2, GT86_SSM_ADDR_IAM_24B, now_ms)) {
                            __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
                        }
                    } else {
                        uint8_t pid = GT86_OBD_PID_MAF_RATE;
                        if (step == 0U) {
                            pid = GT86_OBD_PID_MAF_RATE;
                        } else if (step == 1U) {
                            pid = GT86_OBD_PID_IGN_ADVANCE;
                        } else if (step == 2U) {
                            pid = (s_obd_wr_pid != 0) ? s_obd_wr_pid : GT86_OBD_PID_O2_S1_WR_LAMBDA;
                        } else if (step == 3U) {
                            pid = GT86_OBD_PID_CMD_EQUIV_RATIO;
                        } else {
                            uint8_t sl = s_wot_slow_idx;
                            s_wot_slow_idx = (uint8_t)((s_wot_slow_idx + 1U) % 4U);
                            if (sl == 0U)      pid = GT86_OBD_PID_INTAKE_TEMP;
                            else if (sl == 1U) pid = GT86_OBD_PID_STFT_B1;
                            else               pid = GT86_OBD_PID_LTFT_B1;
                        }
                        twai_message_t obd_req = {
                            .identifier       = GT86_CAN_ID_OBD_REQ,
                            .data_length_code = 8,
                            .data             = { 0x02, GT86_OBD_MODE_CURRENT, pid, 0x55, 0x55, 0x55, 0x55, 0x55 },
                        };
                        gt86_can_transmit(&obd_req, 0);
                    }
                }
            } else if (!wot_on && (now_ms - last_obd_poll_ms) >= 50) {
                last_obd_poll_ms = now_ms;
                if (s_last_hw_rx_ms > 0 && (now_ms - s_last_hw_rx_ms) <= 2000) {
                    uint32_t slot = obd_poll_step;
                    obd_poll_step = (uint8_t)((obd_poll_step + 1U) % 20U);

                    if (slot == 19U) {
                        /* Poll Combination Meter (0x7C0) Mode 21 PID 29 for exact cluster fuel level */
                        twai_message_t meter_req = {
                            .identifier       = GT86_CAN_ID_METER_REQ,
                            .data_length_code = 8,
                            .data             = { 0x02, GT86_METER_MODE_21, GT86_METER_PID_FUEL_LEVEL,
                                                  0x55, 0x55, 0x55, 0x55, 0x55 },
                        };
                        gt86_can_transmit(&meter_req, 0);
                    } else if ((slot == 6U || slot == 16U) &&
                               gt86_can_get_vehicle_profile() == GT86_VEHICLE_GT86_ZN6) {
                        /* Subaru SSM 0xA8 ReadMemoryByAddress (1 Hz FLKC + 1 Hz FBKC) */
                        if (slot == 6U) {
                            ssm_knock_start(0, GT86_SSM_ADDR_FLKC_24B, now_ms);
                        } else {
                            ssm_knock_start(1, GT86_SSM_ADDR_FBKC_24B, now_ms);
                        }
                    } else {
                        uint8_t pid;
                        if (slot == 18U && !s_meter_fuel_seen) {
                            pid = GT86_OBD_PID_FUEL_LEVEL; /* Fallback until 0x7C8 responds */
                        } else if (slot == 17U) {
                            pid = GT86_OBD_PID_CTRL_VOLT;
                        } else if (slot == 15U) {
                            pid = GT86_OBD_PID_INTAKE_TEMP;
                        } else if (slot == 14U) {
                            pid = GT86_OBD_PID_CAT_TEMP;
                        } else if (slot == 3U || slot == 7U || slot == 11U || slot == 13U) {
                            pid = GT86_OBD_PID_MAF_RATE;
                        } else if (slot == 2U || slot == 8U || slot == 12U) {
                            pid = GT86_OBD_PID_CALC_LOAD;
                        } else if ((obd_poll_step & 1U) == 0U) {
                            pid = GT86_OBD_PID_CMD_EQUIV_RATIO;
                        } else if (s_obd_wr_pid != 0) {
                            pid = s_obd_wr_pid;
                        } else {
                            pid = ((obd_poll_step & 2U) == 0U)
                                ? GT86_OBD_PID_O2_S1_LAMBDA
                                : GT86_OBD_PID_O2_S1_WR_LAMBDA;
                        }

                        twai_message_t obd_req = {
                            .identifier       = GT86_CAN_ID_OBD_REQ,
                            .data_length_code = 8,
                            .data             = { 0x02, GT86_OBD_MODE_CURRENT, pid, 0x55, 0x55, 0x55, 0x55, 0x55 },
                        };
                        gt86_can_transmit(&obd_req, 0);
                    }
                }
            }

            /* Keep ECU Active Test (Radiator Fan 100%) alive with Tester Present (0x3E) every 1.5s */
            static int64_t last_fan_tp_ms = 0;
            if (s_last_hw_rx_ms > 0 && (now_ms - last_fan_tp_ms) >= 1500) {
                bool fan_100 = false;
                if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    fan_100 = s_vctrl.fan_100_on;
                    xSemaphoreGive(s_telemetry_mutex);
                }
                if (fan_100) {
                    last_fan_tp_ms = now_ms;
                    twai_message_t tp_msg = {
                        .identifier       = GT86_CAN_ID_OBD_REQ,
                        .data_length_code = 8,
                        .data             = { 0x02, 0x3E, 0x00, 0x55, 0x55, 0x55, 0x55, 0x55 },
                    };
                    gt86_can_transmit(&tp_msg, 0);
                }
            }
        }

        /* Clear stale OBD-II telemetry after 2000 ms even when external diag tool yields our polling */
        if (s_obd_poll_enabled && s_last_obd_resp_ms > 0 && (now_ms - s_last_obd_resp_ms) > 2000) {
            s_last_obd_resp_ms = 0;
            gt86_can_clear_obd_telemetry();
        }
    }

    ESP_LOGI(TAG, "CAN RX task terminating.");
    s_rx_task_handle = NULL;
    vTaskDelete(NULL);
}

/* ============================================================================
 * Driver Lifecycle Implementation
 * ============================================================================ */

esp_err_t gt86_can_init(const gt86_can_config_t *config) {
    if (s_is_initialized) {
        ESP_LOGW(TAG, "Driver already initialized.");
        return ESP_OK;
    }

    if (config != NULL) {
        s_config = *config;
    } else {
        gt86_can_config_t def = GT86_CAN_CONFIG_DEFAULT();
        s_config = def;
    }

    /* Apply sensible defaults if not explicitly set */
    if (s_config.rx_queue_len == 0) s_config.rx_queue_len = 32;
    if (s_config.tx_queue_len == 0) s_config.tx_queue_len = 16;
    if (s_config.rx_task_priority == 0) s_config.rx_task_priority = 9;
    if (s_config.rx_task_stack_size == 0) s_config.rx_task_stack_size = 6144;

    /* Clean zero-initialized telemetry state until real CAN / simulator frames arrive */
    memset(&s_telemetry, 0, sizeof(s_telemetry));
    s_telemetry.oil_press_bar     = -1.0f;
    s_telemetry.oil_press_min_bar = 9.99f;
    s_telemetry.iam               = 0.0f;
    s_telemetry.iam_valid         = false;
    s_last_hw_rx_ms               = 0;
    s_last_obd_resp_ms            = 0;
    s_obd_wr_pid                  = 0;
    evaluate_warnings_internal(&s_telemetry, &s_config.thresholds);

    memset(&s_stats, 0, sizeof(s_stats));

    /* Create Synchronization Primitives */
    if (s_inject_rx_queue == NULL) {
        s_inject_rx_queue = xQueueCreate(32, sizeof(twai_message_t));
    }
    if (s_telemetry_mutex == NULL) {
        s_telemetry_mutex = xSemaphoreCreateMutex();
        if (s_telemetry_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create telemetry mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    if (s_stats_mutex == NULL) {
        s_stats_mutex = xSemaphoreCreateMutex();
        if (s_stats_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create stats mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    if (s_mode_mutex == NULL) {
        s_mode_mutex = xSemaphoreCreateMutex();
        if (s_mode_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create mode mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    if (s_log_flush_mutex == NULL) {
        s_log_flush_mutex = xSemaphoreCreateMutex();
        if (s_log_flush_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create log flush mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    if (s_config.tx_io_num < 0 || s_config.rx_io_num < 0) {
        s_twai_installed = false;
        s_is_initialized = true;
        ESP_LOGW(TAG, "TWAI hardware skipped (USB/Flash mode active on GPIO19/20); simulator-only mode.");
        return ESP_OK;
    }

    /* Configure ESP-IDF TWAI General, Timing and Filter structures */
    twai_general_config_t g_config = {
        .mode           = s_config.op_mode,
        .tx_io          = s_config.tx_io_num,
        .rx_io          = s_config.rx_io_num,
        .clkout_io      = TWAI_IO_UNUSED,
        .bus_off_io     = TWAI_IO_UNUSED,
        .tx_queue_len   = s_config.tx_queue_len,
        .rx_queue_len   = s_config.rx_queue_len,
        .alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED |
                          TWAI_ALERT_ERR_PASS | TWAI_ALERT_BUS_ERROR |
                          TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_TX_FAILED |
                          TWAI_ALERT_ABOVE_ERR_WARN,
        .clkout_divider = 0,
        .intr_flags     = 0,
    };

    /* Toyota 86 standard 500 kbps bit rate */
    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();

    /* Accept all frames at hardware layer; software filter handles precise IDs */
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t err = twai_driver_install(&g_config, &t_config, &f_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_install failed: %s (0x%x)", esp_err_to_name(err), err);
        return err;
    }

    s_twai_installed = true;
    s_is_initialized = true;
    ESP_LOGI(TAG, "TWAI initialized (TX=GPIO%d, RX=GPIO%d, Baud=500kbps, Mode=%d)",
             s_config.tx_io_num, s_config.rx_io_num, s_config.op_mode);
    return ESP_OK;
}

esp_err_t gt86_can_start(void) {
    if (!s_is_initialized) {
        ESP_LOGE(TAG, "Driver not initialized. Call gt86_can_init() first.");
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_twai_installed) {
        ESP_LOGW(TAG, "TWAI hardware not installed (USB/Flash mode); CAN bus RX/TX disabled.");
        return ESP_OK;
    }

    if (s_is_running) {
        ESP_LOGW(TAG, "Driver already running.");
        return ESP_OK;
    }

    esp_err_t err = twai_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "twai_start failed: %s", esp_err_to_name(err));
        return err;
    }

    s_is_running = true;

    /* Spawn FreeRTOS RX & Health Monitor Task */
    BaseType_t ret = xTaskCreatePinnedToCore(
        gt86_can_rx_task,
        "gt86_can_rx",
        s_config.rx_task_stack_size,
        NULL,
        s_config.rx_task_priority,
        &s_rx_task_handle,
        s_config.rx_task_core
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create gt86_can_rx task");
        twai_stop();
        s_is_running = false;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "TWAI driver started successfully.");
    return ESP_OK;
}

esp_err_t gt86_can_stop(void) {
    if (!s_is_running) {
        return ESP_OK;
    }

    s_is_running = false;

    /* Wait for RX task termination */
    for (int i = 0; i < 20 && s_rx_task_handle != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    esp_err_t err = twai_stop();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "twai_stop error: %s", esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "TWAI driver stopped.");
    return ESP_OK;
}

esp_err_t gt86_can_deinit(void) {
    if (s_is_running) {
        gt86_can_stop();
    }

    if (s_is_initialized) {
        if (__atomic_load_n(&s_twai_installed, __ATOMIC_SEQ_CST)) {
            __atomic_store_n(&s_twai_installed, false, __ATOMIC_SEQ_CST);
            int64_t drain_start_ms = esp_timer_get_time() / 1000LL;
            while (__atomic_load_n(&s_tx_inflight, __ATOMIC_SEQ_CST) != 0U) {
                if ((esp_timer_get_time() / 1000LL) - drain_start_ms >= 100LL) {
                    break;
                }
                vTaskDelay(1);
            }
            twai_driver_uninstall();
        }
        s_is_initialized = false;
    }

    if (s_telemetry_mutex != NULL) {
        vSemaphoreDelete(s_telemetry_mutex);
        s_telemetry_mutex = NULL;
    }

    if (s_stats_mutex != NULL) {
        vSemaphoreDelete(s_stats_mutex);
        s_stats_mutex = NULL;
    }

    if (s_mode_mutex != NULL) {
        vSemaphoreDelete(s_mode_mutex);
        s_mode_mutex = NULL;
    }

    if (s_log_flush_mutex != NULL) {
        vSemaphoreDelete(s_log_flush_mutex);
        s_log_flush_mutex = NULL;
    }

    __atomic_store_n(&s_listen_only, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_rx_pause_req, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_rx_paused_ack, false, __ATOMIC_RELEASE);

    ESP_LOGI(TAG, "TWAI driver uninstalled.");
    return ESP_OK;
}

esp_err_t gt86_can_transmit(const twai_message_t *msg, TickType_t wait_ticks) {
    if (msg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Dekker pair with gt86_can_set_listen_only()/gt86_can_deinit() using SEQ_CST:
     * increment s_tx_inflight BEFORE checking s_twai_installed so uninstall cannot race */
    __atomic_fetch_add(&s_tx_inflight, 1U, __ATOMIC_SEQ_CST);
    if (!s_is_initialized || !s_is_running ||
        !__atomic_load_n(&s_twai_installed, __ATOMIC_SEQ_CST) ||
        __atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        __atomic_fetch_sub(&s_tx_inflight, 1U, __ATOMIC_RELEASE);
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = twai_transmit(msg, wait_ticks);
    __atomic_fetch_sub(&s_tx_inflight, 1U, __ATOMIC_RELEASE);

    if (err == ESP_OK) {
        if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            s_stats.tx_count++;
            xSemaphoreGive(s_stats_mutex);
        }
    } else {
        if (s_stats_mutex && xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            s_stats.tx_err_count++;
            xSemaphoreGive(s_stats_mutex);
        }
    }
    return err;
}

esp_err_t gt86_can_get_telemetry(gt86_telemetry_t *out_telemetry) {
    if (out_telemetry == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_telemetry_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        memcpy(out_telemetry, &s_telemetry, sizeof(gt86_telemetry_t));
        xSemaphoreGive(s_telemetry_mutex);
        return ESP_OK;
    }

    return ESP_ERR_TIMEOUT;
}

esp_err_t gt86_can_get_stats(gt86_can_stats_t *out_stats) {
    if (out_stats == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_stats_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_stats_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        memcpy(out_stats, &s_stats, sizeof(gt86_can_stats_t));
        xSemaphoreGive(s_stats_mutex);
        return ESP_OK;
    }

    return ESP_ERR_TIMEOUT;
}

esp_err_t gt86_can_recover_bus_off(void) {
    if (__atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        return ESP_ERR_INVALID_STATE;
    }
    twai_status_info_t st;
    esp_err_t err = twai_get_status_info(&st);
    if (err != ESP_OK) {
        return err;
    }

    if (st.state == TWAI_STATE_BUS_OFF) {
        ESP_LOGW(TAG, "Entering bus-off recovery protocol (128x 11 recessive bits)...");
        err = twai_initiate_recovery();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "twai_initiate_recovery failed: %s", esp_err_to_name(err));
            return err;
        }
    }
    return ESP_OK;
}

void gt86_can_reset_peaks(void) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_telemetry.water_temp_peak_c = s_telemetry.water_temp_c;
        s_telemetry.oil_temp_peak_c   = s_telemetry.oil_temp_c;
        s_telemetry.oil_press_min_bar = (s_telemetry.oil_press_bar >= 0.0f) ? s_telemetry.oil_press_bar : 9.99f;
        xSemaphoreGive(s_telemetry_mutex);
        ESP_LOGI(TAG, "Telemetry peaks & min hold values reset.");
    }
}

void gt86_can_set_oil_pressure_adc(float sensor_voltage) {
    /* Linear 0.5V ~ 4.5V pressure transducer: 0.5V = 0.0 bar, 4.5V = 10.0 bar */
    float clamped_v = clamp_float(sensor_voltage, 0.5f, 4.5f);
    float raw_bar   = (clamped_v - 0.5f) * (10.0f / 4.0f);

    /* Exponential Moving Average (EMA) Low-Pass Filter (alpha = 0.25) to remove engine pulsation */
    const float alpha = 0.25f;
    if (!s_adc_filter_init) {
        s_adc_filtered_bar = raw_bar;
        s_adc_filter_init  = true;
    } else {
        s_adc_filtered_bar = (alpha * raw_bar) + ((1.0f - alpha) * s_adc_filtered_bar);
    }

    gt86_can_set_oil_pressure(s_adc_filtered_bar);
}

void gt86_can_set_oil_pressure(float bar) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        s_telemetry.oil_press_bar = bar;
        if (bar < s_telemetry.oil_press_min_bar) {
            s_telemetry.oil_press_min_bar = bar;
        }
        evaluate_warnings_internal(&s_telemetry, &s_config.thresholds);
        xSemaphoreGive(s_telemetry_mutex);
    }
}

esp_err_t gt86_can_register_rx_callback(gt86_can_rx_cb_t cb, void *user_ctx) {
    s_user_rx_cb  = cb;
    s_user_rx_ctx = user_ctx;
    return ESP_OK;
}

/* ============================================================================
 * OBD-II & Live Telemetry Reset Helpers
 * ============================================================================ */

void gt86_can_clear_obd_telemetry(void) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_telemetry.maf_gps          = 0.0f;
        s_telemetry.maf_voltage      = 0.0f;
        s_telemetry.maf_volt_valid   = false;
        s_telemetry.engine_load      = 0.0f;
        s_telemetry.engine_load_pct  = 0.0f;
        s_telemetry.engine_load_valid = false;
        s_telemetry.knock_corr_deg   = 0.0f;
        s_telemetry.knock_corr_valid = false;
        s_telemetry.ign_adv_deg    = 0.0f;
        s_telemetry.stft_pct       = 0.0f;
        s_telemetry.ltft_pct       = 0.0f;
        s_telemetry.iam            = 0.0f;
        s_telemetry.iam_valid      = false;
        s_telemetry.vvt_int_r_deg  = 0.0f;
        s_telemetry.vvt_int_l_deg  = 0.0f;
        s_telemetry.vvt_exh_r_deg  = 0.0f;
        s_telemetry.vvt_exh_l_deg  = 0.0f;
        s_telemetry.cat_temp_c     = 0.0f;
        s_telemetry.c_afr          = 0.0f;
        s_telemetry.r_afr          = 0.0f;
        s_telemetry.flkc_valid     = false;
        s_telemetry.flkc_deg       = 0.0f;
        s_telemetry.fbkc_valid     = false;
        s_telemetry.fbkc_deg       = 0.0f;
        xSemaphoreGive(s_telemetry_mutex);
    }
}

void gt86_can_set_wot_mode(bool enable) {
    __atomic_store_n(&s_wot_mode, enable, __ATOMIC_RELEASE);
    if (enable) {
        __atomic_store_n(&s_wot_resp_rx, true, __ATOMIC_RELEASE);
    }
}

bool gt86_can_is_wot_mode(void) {
    return __atomic_load_n(&s_wot_mode, __ATOMIC_ACQUIRE);
}

void gt86_can_reset_live_telemetry(void) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_telemetry.water_temp_c       = 0.0f;
        s_telemetry.water_temp_peak_c  = 0.0f;
        s_telemetry.oil_temp_c         = 0.0f;
        s_telemetry.oil_temp_peak_c    = 0.0f;
        s_telemetry.oil_press_bar      = -1.0f;
        s_telemetry.oil_press_min_bar  = 9.99f;
        s_telemetry.fuel_level_pct     = 0.0f;
        s_telemetry.fuel_segments      = 0;
        s_telemetry.inst_fuel_kml      = 0.0f;
        s_telemetry.speed_kmh          = 0.0f;
        s_telemetry.rpm                = 0;
        s_telemetry.throttle_pct       = 0.0f;
        s_telemetry.steering_deg       = 0.0f;
        s_telemetry.yaw_rate_dps       = 0.0f;
        s_telemetry.lat_g              = 0.0f;
        s_telemetry.lon_g              = 0.0f;
        s_telemetry.brake_press_bar    = 0.0f;
        s_telemetry.intake_temp_c      = 0.0f;
        s_telemetry.ambient_temp_c     = 0.0f;
        s_telemetry.cat_temp_c         = 0.0f;
        s_telemetry.maf_gps            = 0.0f;
        s_telemetry.trc_mode           = GT86_TRC_MODE_NORMAL;
        s_telemetry.cruise_state       = 0;
        s_telemetry.handbrake_on       = false;
        s_telemetry.c_afr              = 0.0f;
        s_telemetry.r_afr              = 0.0f;
        s_telemetry.flkc_valid         = false;
        s_telemetry.flkc_deg           = 0.0f;
        s_telemetry.fbkc_valid         = false;
        s_telemetry.fbkc_deg           = 0.0f;
        s_telemetry.iam_valid          = false;
        s_telemetry.iam                = 0.0f;
        s_telemetry.maf_voltage        = 0.0f;
        s_telemetry.maf_volt_valid     = false;
        s_telemetry.knock_corr_deg     = 0.0f;
        s_telemetry.knock_corr_valid   = false;
        s_telemetry.wheels.fl_kmh         = 0.0f;
        s_telemetry.wheels.fr_kmh         = 0.0f;
        s_telemetry.wheels.rl_kmh         = 0.0f;
        s_telemetry.wheels.rr_kmh         = 0.0f;
        s_telemetry.wheels.slip_ratio_pct = 0.0f;
        s_telemetry.abs_active            = false;
        s_telemetry.trc_active            = false;
        s_telemetry.vdc_active            = false;
        s_telemetry.battery_volt          = 0.0f;
        s_telemetry.engine_load           = 0.0f;
        s_telemetry.engine_load_pct       = 0.0f;
        s_telemetry.engine_load_valid     = false;
        s_telemetry.ign_adv_deg           = 0.0f;
        s_telemetry.stft_pct              = 0.0f;
        s_telemetry.ltft_pct              = 0.0f;
        s_telemetry.gear                  = 0;
        s_telemetry.vvt_int_r_deg         = 0.0f;
        s_telemetry.vvt_int_l_deg         = 0.0f;
        s_telemetry.vvt_exh_r_deg         = 0.0f;
        s_telemetry.vvt_exh_l_deg         = 0.0f;
        evaluate_warnings_internal(&s_telemetry, &s_config.thresholds);
        xSemaphoreGive(s_telemetry_mutex);
    }
}

void gt86_can_set_sim_flkc(bool valid, float flkc_deg) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_telemetry.flkc_valid = valid;
        s_telemetry.flkc_deg   = flkc_deg;
        xSemaphoreGive(s_telemetry_mutex);
    }
}

void gt86_can_set_sim_fbkc(bool valid, float fbkc_deg) {
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_telemetry.fbkc_valid = valid;
        s_telemetry.fbkc_deg   = fbkc_deg;
        xSemaphoreGive(s_telemetry_mutex);
    }
}

void gt86_can_set_obd_poll_enabled(bool enable) {
    if (s_obd_poll_enabled != enable) {
        s_obd_poll_enabled = enable;
        s_last_obd_resp_ms = 0;
        s_obd_wr_pid       = 0;
        gt86_can_clear_obd_telemetry();
    }
}

void gt86_can_set_vehicle_profile(gt86_vehicle_profile_t profile) {
    uint8_t p = (profile == GT86_VEHICLE_GR86_ZN8)
        ? (uint8_t)GT86_VEHICLE_GR86_ZN8
        : (uint8_t)GT86_VEHICLE_GT86_ZN6;
    __atomic_store_n(&s_vehicle_profile, p, __ATOMIC_RELEASE);
}

gt86_vehicle_profile_t gt86_can_get_vehicle_profile(void) {
    return (gt86_vehicle_profile_t)__atomic_load_n(&s_vehicle_profile, __ATOMIC_ACQUIRE);
}

esp_err_t gt86_can_set_vehicle_ctrl(const gt86_vehicle_ctrl_t *ctrl) {
    if (!ctrl) return ESP_ERR_INVALID_ARG;
    if (__atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        return ESP_ERR_INVALID_STATE;
    }

    float cur_speed = 0.0f;
    gt86_vehicle_ctrl_t prev = {0};
    gt86_vehicle_ctrl_t next = *ctrl;

    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        cur_speed = s_telemetry.speed_kmh;
        prev = s_vctrl;
        /* Safety Interlock: Pedal Dance & ABS Disable only permitted at full stop (< 1.5 km/h) */
        if (cur_speed >= 1.5f) {
            next.pedal_dance = prev.pedal_dance;
            next.abs_disable = prev.abs_disable;
        }
        s_vctrl = next;
        if (next.auto_door_lock != prev.auto_door_lock) {
            s_auto_locked_once = false;
        }
        xSemaphoreGive(s_telemetry_mutex);
    } else if (!s_telemetry_mutex) {
        prev = s_vctrl;
        s_vctrl = next;
        if (next.auto_door_lock != prev.auto_door_lock) {
            s_auto_locked_once = false;
        }
    } else {
        return ESP_ERR_TIMEOUT;
    }

    /* 1. Pedal Dance (ABS/VSC 0x7B0 Diagnostic Routine) */
    if (next.pedal_dance != prev.pedal_dance) {
        twai_message_t sess = {
            .identifier = 0x7B0, .data_length_code = 8,
            .data = { 0x02, 0x10, 0x03, 0x55, 0x55, 0x55, 0x55, 0x55 }
        };
        twai_message_t cmd = {
            .identifier = 0x7B0, .data_length_code = 8,
            .data = { 0x04, 0x30, 0x1F, 0x00, next.pedal_dance ? 0x01 : 0x00, 0x55, 0x55, 0x55 }
        };
        gt86_can_transmit(&sess, 0);
        gt86_can_transmit(&cmd, 0);
        ESP_LOGW(TAG, "Vehicle Ctrl: Pedal Dance -> %s", next.pedal_dance ? "ON" : "OFF");
    }

    /* 2. Radiator Cooling Fan 100% Override + ECU Diagnostic Probe */
    if (next.fan_100_on != prev.fan_100_on) {
        if (next.fan_100_on) {
            __atomic_store_n(&s_fan_off_seq, 0U, __ATOMIC_RELEASE);
            __atomic_store_n(&s_fan_probe_abort, false, __ATOMIC_RELEASE);
            __atomic_store_n(&s_fan_probe_req, true, __ATOMIC_RELEASE);
        } else {
            __atomic_store_n(&s_fan_probe_req, false, __ATOMIC_RELEASE);
            __atomic_store_n(&s_fan_probe_abort, true, __ATOMIC_RELEASE);
            __atomic_store_n(&s_fan_off_seq, 1U, __ATOMIC_RELEASE);
            if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                snprintf(s_fan_probe_summary, sizeof(s_fan_probe_summary), "FAN OFF (AUTO)");
                xSemaphoreGive(s_telemetry_mutex);
            }
        }
        ESP_LOGI(TAG, "Vehicle Ctrl: Cooling Fan 100%% -> %s", next.fan_100_on ? "ON (PROBING)" : "OFF");
    }

    /* 3. ABS Disable (Track Only, 0x7B0) */
    if (next.abs_disable != prev.abs_disable) {
        twai_message_t abs_cmd = {
            .identifier = 0x7B0, .data_length_code = 8,
            .data = { 0x04, 0x30, 0x20, 0x00, next.abs_disable ? 0x01 : 0x00, 0x55, 0x55, 0x55 }
        };
        gt86_can_transmit(&abs_cmd, 0);
        ESP_LOGW(TAG, "Vehicle Ctrl: ABS Disable -> %s", next.abs_disable ? "ON" : "OFF");
    }

    /* 3b. Speed-Linked Auto Door Lock / Handbrake Unlock (s_auto_locked_once reset under mutex above) */
    if (next.auto_door_lock != prev.auto_door_lock) {
        ESP_LOGI(TAG, "Vehicle Ctrl: Auto Door Lock/Unlock -> %s", next.auto_door_lock ? "ON" : "OFF");
    }

    /* 4. Seatbelt Chime Disable (BIU 0x750) */
    if (next.seatbelt_mute != prev.seatbelt_mute) {
        twai_message_t belt_cmd = {
            .identifier = 0x750, .data_length_code = 8,
            .data = { 0x40, 0x04, 0x3B, 0xA7, next.seatbelt_mute ? 0x00 : 0xC0, 0x00, 0x00, 0x00 }
        };
        gt86_can_transmit(&belt_cmd, 0);
        ESP_LOGI(TAG, "Vehicle Ctrl: Seatbelt Chime Mute -> %s", next.seatbelt_mute ? "ON" : "OFF");
    }

    /* 5. TPMS Warning Suppress (0x750) */
    if (next.tpms_suppress != prev.tpms_suppress) {
        twai_message_t tpms_cmd = {
            .identifier = 0x750, .data_length_code = 8,
            .data = { 0x2A, 0x04, 0x3B, 0x10, next.tpms_suppress ? 0x00 : 0x01, 0x00, 0x00, 0x00 }
        };
        gt86_can_transmit(&tpms_cmd, 0);
        ESP_LOGI(TAG, "Vehicle Ctrl: TPMS Suppress -> %s", next.tpms_suppress ? "ON" : "OFF");
    }

    return ESP_OK;
}

esp_err_t gt86_can_get_vehicle_ctrl(gt86_vehicle_ctrl_t *out_ctrl) {
    if (!out_ctrl) return ESP_ERR_INVALID_ARG;
    if (s_telemetry_mutex) {
        if (xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) != pdTRUE) {
            return ESP_ERR_TIMEOUT;
        }
        *out_ctrl = s_vctrl;
        xSemaphoreGive(s_telemetry_mutex);
    } else {
        *out_ctrl = s_vctrl;
    }
    return ESP_OK;
}

esp_err_t gt86_can_request_dtc_read(void) {
    if (!s_is_initialized || !s_is_running || __atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_dtc_res.scan_in_progress = true;
        s_dtc_res.cleared          = false;
        xSemaphoreGive(s_telemetry_mutex);
    }
    __atomic_store_n(&s_dtc_req_scan, true, __ATOMIC_RELEASE);
    ESP_LOGI(TAG, "Queued Universal + Extended multi-module DTC scan");
    return ESP_OK;
}

esp_err_t gt86_can_request_dtc_clear(void) {
    if (!s_is_initialized || !s_is_running || __atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE)) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        s_dtc_res.scan_in_progress = true;
        xSemaphoreGive(s_telemetry_mutex);
    }
    __atomic_store_n(&s_dtc_req_clear, true, __ATOMIC_RELEASE);
    ESP_LOGW(TAG, "Queued OBD-II Mode 04 (Clear DTCs)");
    return ESP_OK;
}

esp_err_t gt86_can_get_dtc_result(gt86_dtc_result_t *out_res) {
    if (!out_res) return ESP_ERR_INVALID_ARG;
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        *out_res = s_dtc_res;
        xSemaphoreGive(s_telemetry_mutex);
        return ESP_OK;
    }
    return ESP_ERR_TIMEOUT;
}

void gt86_can_get_fan_probe_status(char *out_buf, size_t out_len) {
    if (!out_buf || out_len == 0) return;
    out_buf[0] = '\0';
    if (s_telemetry_mutex && xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        strncpy(out_buf, s_fan_probe_summary, out_len - 1);
        out_buf[out_len - 1] = '\0';
        xSemaphoreGive(s_telemetry_mutex);
    }
}

/* ============================================================================
 * External Diagnostic Tool Auto-Yield & Passive Listen-Only Sniffer API
 * ============================================================================ */

bool gt86_can_is_ext_diag_active(void) {
    int64_t last_ext = __atomic_load_n(&s_last_ext_diag_ms, __ATOMIC_ACQUIRE);
    if (last_ext <= 0) {
        return false;
    }
    int64_t now_ms = esp_timer_get_time() / 1000LL;
    return (now_ms - last_ext) < GT86_EXT_DIAG_HOLDOFF_MS;
}

void gt86_can_register_raw_rx_cb(gt86_can_raw_rx_cb_t cb) {
    __atomic_store_n(&s_raw_rx_cb, cb, __ATOMIC_RELEASE);
}

bool gt86_can_is_listen_only(void) {
    return __atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE);
}

esp_err_t gt86_can_set_listen_only(bool enable) {
    if (!s_is_initialized || s_mode_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mode_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    if (!__atomic_load_n(&s_twai_installed, __ATOMIC_ACQUIRE)) {
        xSemaphoreGive(s_mode_mutex);
        return ESP_ERR_INVALID_STATE;
    }

    if (__atomic_load_n(&s_listen_only, __ATOMIC_ACQUIRE) == enable) {
        xSemaphoreGive(s_mode_mutex);
        return ESP_OK;
    }

    /* 1. Safely pause RX task via atomic handshake so twai_receive() is never called during uninstall */
    bool paused_rx = false;
    if (s_is_running && s_rx_task_handle != NULL) {
        __atomic_store_n(&s_rx_paused_ack, false, __ATOMIC_RELEASE);
        __atomic_store_n(&s_rx_pause_req, true, __ATOMIC_RELEASE);
        for (int i = 0; i < 100; i++) {
            if (__atomic_load_n(&s_rx_paused_ack, __ATOMIC_ACQUIRE)) {
                paused_rx = true;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (!paused_rx) {
            __atomic_store_n(&s_rx_pause_req, false, __ATOMIC_RELEASE);
            ESP_LOGE(TAG, "Timed out waiting for CAN RX task to pause for mode switch");
            xSemaphoreGive(s_mode_mutex);
            return ESP_ERR_TIMEOUT;
        }
    }

    /* 2. Block any concurrent TX while reinstalling TWAI driver and drain in-flight calls (Dekker SEQ_CST) */
    __atomic_store_n(&s_twai_installed, false, __ATOMIC_SEQ_CST);
    if (enable) {
        __atomic_store_n(&s_listen_only, true, __ATOMIC_RELEASE);
    }
    int64_t tx_drain_start_ms = esp_timer_get_time() / 1000LL;
    while (__atomic_load_n(&s_tx_inflight, __ATOMIC_SEQ_CST) != 0U) {
        if ((esp_timer_get_time() / 1000LL) - tx_drain_start_ms >= 100LL) {
            ESP_LOGW(TAG, "Timed out waiting for %lu in-flight TX before TWAI mode switch",
                     (unsigned long)__atomic_load_n(&s_tx_inflight, __ATOMIC_SEQ_CST));
            break;
        }
        vTaskDelay(1);
    }

    /* 3. Stop and uninstall current TWAI driver */
    esp_err_t stop_err = twai_stop();
    if (stop_err != ESP_OK && stop_err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "twai_stop during mode switch returned: %s", esp_err_to_name(stop_err));
    }
    esp_err_t uninst_err = twai_driver_uninstall();
    if (uninst_err != ESP_OK) {
        ESP_LOGE(TAG, "twai_driver_uninstall failed: %s", esp_err_to_name(uninst_err));
    }

    /* 4. Reinstall TWAI driver with Listen-Only or Normal configuration */
    twai_general_config_t g_config = {
        .mode           = enable ? TWAI_MODE_LISTEN_ONLY : s_config.op_mode,
        .tx_io          = s_config.tx_io_num,
        .rx_io          = s_config.rx_io_num,
        .clkout_io      = TWAI_IO_UNUSED,
        .bus_off_io     = TWAI_IO_UNUSED,
        .tx_queue_len   = enable ? 0 : s_config.tx_queue_len,
        .rx_queue_len   = enable ? 256 : s_config.rx_queue_len,
        .alerts_enabled = enable
                          ? (TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_BUS_ERROR)
                          : (TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED |
                             TWAI_ALERT_ERR_PASS | TWAI_ALERT_BUS_ERROR |
                             TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_TX_FAILED |
                             TWAI_ALERT_ABOVE_ERR_WARN),
        .clkout_divider = 0,
        .intr_flags     = 0,
    };
    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t err = twai_driver_install(&g_config, &t_config, &f_config);
    if (err == ESP_OK && s_is_running) {
        err = twai_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "twai_start failed after install (%s); uninstalling", esp_err_to_name(err));
            (void)twai_driver_uninstall();
        }
    }

    if (err == ESP_OK) {
        __atomic_store_n(&s_listen_only, enable, __ATOMIC_RELEASE);
        __atomic_store_n(&s_twai_installed, true, __ATOMIC_RELEASE);
        ESP_LOGI(TAG, "TWAI mode switched to %s (rx_queue=%u, tx_queue=%u)",
                 enable ? "TWAI_MODE_LISTEN_ONLY (ZERO-TX)" : "TWAI_MODE_NORMAL",
                 (unsigned)g_config.rx_queue_len, (unsigned)g_config.tx_queue_len);
    } else {
        ESP_LOGE(TAG, "Failed to reinstall/start TWAI in %s mode: %s",
                 enable ? "LISTEN_ONLY" : "NORMAL", esp_err_to_name(err));
        __atomic_store_n(&s_listen_only, false, __ATOMIC_RELEASE);

        /* Fallback: if entering LISTEN_ONLY failed, attempt to restore NORMAL mode */
        if (enable) {
            twai_general_config_t fb_cfg = {
                .mode           = s_config.op_mode,
                .tx_io          = s_config.tx_io_num,
                .rx_io          = s_config.rx_io_num,
                .clkout_io      = TWAI_IO_UNUSED,
                .bus_off_io     = TWAI_IO_UNUSED,
                .tx_queue_len   = s_config.tx_queue_len,
                .rx_queue_len   = s_config.rx_queue_len,
                .alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED |
                                  TWAI_ALERT_ERR_PASS | TWAI_ALERT_BUS_ERROR |
                                  TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_TX_FAILED |
                                  TWAI_ALERT_ABOVE_ERR_WARN,
                .clkout_divider = 0,
                .intr_flags     = 0,
            };
            esp_err_t fb_err = twai_driver_install(&fb_cfg, &t_config, &f_config);
            if (fb_err == ESP_OK && s_is_running) {
                fb_err = twai_start();
                if (fb_err != ESP_OK) {
                    (void)twai_driver_uninstall();
                }
            }
            if (fb_err == ESP_OK) {
                __atomic_store_n(&s_twai_installed, true, __ATOMIC_RELEASE);
                ESP_LOGW(TAG, "Fallback recovery to TWAI_MODE_NORMAL succeeded");
            } else {
                ESP_LOGE(TAG, "Fallback recovery to TWAI_MODE_NORMAL failed: %s", esp_err_to_name(fb_err));
            }
        }
    }

    /* 5. Resume RX task and wait briefly for pause-ack clear before releasing s_mode_mutex */
    if (paused_rx) {
        __atomic_store_n(&s_rx_pause_req, false, __ATOMIC_RELEASE);
        for (int i = 0; i < 10 && __atomic_load_n(&s_rx_paused_ack, __ATOMIC_ACQUIRE); i++) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }

    xSemaphoreGive(s_mode_mutex);
    return err;
}
