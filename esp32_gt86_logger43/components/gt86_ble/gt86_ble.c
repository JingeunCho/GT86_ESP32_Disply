/**
 * @file gt86_ble.c
 * @brief RaceChrono & PC Compatible BLE CAN Telemetry Component for Toyota 86 Logger
 *
 * Implements high-throughput Bluetooth Low Energy streaming conforming to the
 * official RaceChrono DIY CAN protocol (Service 0x1FF8, Data 0x0001, Filter 0x0002).
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "nvs_flash.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "gt86_ble.h"
#include "gt86_elm327.h"

static const char *TAG = "GT86_BLE";

/* ============================================================================
 * State & Internal Buffers
 * ============================================================================ */
static gt86_ble_config_t s_config;
static gt86_ble_stats_t  s_stats;
static bool              s_initialized = false;
static bool              s_started = false;

/* BLE Connection & GATT Handles */
static uint16_t          s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool              s_is_connected = false;
static bool              s_notify_enabled = false;
static uint16_t          s_can_data_val_handle = 0;

/* BLE ELM327 (0xFFF0) GATT State */
static bool              s_elm_notify_enabled = false;
static uint16_t          s_elm_tx_val_handle = 0;
static gt86_elm327_ctx_t s_ble_elm_ctx;
static char              s_ble_elm_line[48];
static size_t            s_ble_elm_line_len = 0;
static bool              s_ble_elm_prev_cr = false;

/* FreeRTOS Ingestion Queue & TX Task */
static QueueHandle_t     s_can_queue = NULL;
static TaskHandle_t      s_tx_task_handle = NULL;
static SemaphoreHandle_t s_filter_mutex = NULL;

/* Filter State (Controlled via Characteristic 0x0002) */
static bool              s_filter_allow_all = true;
static uint32_t          s_filter_pids[GT86_BLE_MAX_FILTER_IDS];
static uint16_t          s_filter_intervals[GT86_BLE_MAX_FILTER_IDS];
static uint32_t          s_filter_last_sent_ms[GT86_BLE_MAX_FILTER_IDS];
static uint8_t           s_filter_count = 0;

/* Multi-Frame Batch Buffer for GATT Notifications */
static uint8_t           s_batch_buf[512];
static uint16_t          s_batch_len = 0;
static uint8_t           s_batch_frames = 0;

/* Last Frame Cache for Characteristic 0x0001 READ operation */
static uint8_t           s_last_frame_buf[GT86_BLE_BYTES_PER_CAN_FRAME];
static uint8_t           s_last_frame_len = 0;

/* Forward Declarations */
static void ble_advertise(void);
static void flush_batch(void);
static void append_frame_to_batch(const gt86_ble_frame_t *f);
static inline uint16_t get_max_batch_payload(void);
static bool is_can_id_allowed(uint32_t can_id);

/* ============================================================================
 * GATT Services & Characteristic Callbacks
 * ============================================================================ */

/* Service UUID: 00001ff8-0000-1000-8000-00805f9b34fb (short 0x1FF8) */
static const ble_uuid16_t s_rc_svc_uuid = BLE_UUID16_INIT(GT86_BLE_SERVICE_UUID_16);

/* Main CAN Data Characteristic: 00000001-0000-1000-8000-00805f9b34fb (0x0001) */
static const ble_uuid16_t s_rc_chr_data_uuid = BLE_UUID16_INIT(GT86_BLE_CHAR_DATA_UUID_16);

/* CAN Filter Characteristic: 00000002-0000-1000-8000-00805f9b34fb (0x0002) */
static const ble_uuid16_t s_rc_chr_filter_uuid = BLE_UUID16_INIT(GT86_BLE_CHAR_FILTER_UUID_16);

/* Standard BLE ELM327 Service (0xFFF0: TX Notify 0xFFF1, RX Write 0xFFF2) */
static const ble_uuid16_t s_elm_svc_uuid    = BLE_UUID16_INIT(0xFFF0);
static const ble_uuid16_t s_elm_chr_tx_uuid = BLE_UUID16_INIT(0xFFF1);
static const ble_uuid16_t s_elm_chr_rx_uuid = BLE_UUID16_INIT(0xFFF2);

static void elm_ble_send_response(uint16_t conn_handle, const char *resp, size_t len)
{
    if (!resp || len == 0 || !s_is_connected || !s_elm_notify_enabled) {
        return;
    }
    uint16_t mtu = ble_att_mtu(conn_handle);
    size_t max_chunk = (mtu > 3) ? (size_t)(mtu - 3) : 20U;
    if (max_chunk > 240U) max_chunk = 240U;

    size_t off = 0;
    while (off < len) {
        size_t chunk = len - off;
        if (chunk > max_chunk) chunk = max_chunk;
        struct os_mbuf *om = ble_hs_mbuf_from_flat(&resp[off], (uint16_t)chunk);
        if (!om) {
            s_stats.tx_error_count++;
            break;
        }
        int rc = ble_gatts_notify_custom(conn_handle, s_elm_tx_val_handle, om);
        if (rc != 0) {
            s_stats.tx_error_count++;
            break;
        }
        off += chunk;
    }
}

static int gatt_chr_access_elm_tx(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_chr_access_elm_rx(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
    if (len == 0) return 0;

    uint8_t buf[64];
    if (len > sizeof(buf)) len = sizeof(buf);
    os_mbuf_copydata(ctxt->om, 0, len, buf);

    char resp[128];
    for (uint16_t i = 0; i < len; i++) {
        char ch = (char)buf[i];
        if (ch == '\n' && s_ble_elm_prev_cr) {
            s_ble_elm_prev_cr = false;
            continue;
        }
        s_ble_elm_prev_cr = (ch == '\r');

        if (ch == '\r' || ch == '\n') {
            s_ble_elm_line[s_ble_elm_line_len] = '\0';
            size_t rlen = gt86_elm327_process_cmd(&s_ble_elm_ctx, s_ble_elm_line, resp, sizeof(resp));
            if (rlen > 0) {
                elm_ble_send_response(conn_handle, resp, rlen);
            }
            s_ble_elm_line_len = 0;
        } else if (s_ble_elm_line_len + 1 < sizeof(s_ble_elm_line)) {
            s_ble_elm_line[s_ble_elm_line_len++] = ch;
        }
    }
    return 0;
}

/**
 * @brief Main Data Characteristic Access Callback (0x0001)
 */
static int gatt_chr_access_data(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (s_last_frame_len > 0) {
            int rc = os_mbuf_append(ctxt->om, s_last_frame_buf, s_last_frame_len);
            return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

/**
 * @brief Filter Characteristic Access Callback (0x0002 - WRITE)
 * Handles RaceChrono commands:
 * - 0x00: Deny all
 * - 0x01: Allow all
 * - 0x02: Allow PID [cmd(1B), interval_ms(2B BE), pid(4B)]
 */
static int gatt_chr_access_filter(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len == 0) {
            return 0;
        }

        uint8_t buf[32];
        if (len > sizeof(buf)) {
            len = sizeof(buf);
        }
        os_mbuf_copydata(ctxt->om, 0, len, buf);

        uint8_t cmd = buf[0];
        ESP_LOGI(TAG, "RaceChrono Filter Write: Cmd=0x%02X, PayloadLen=%u", cmd, (unsigned)len);

        if (cmd == 0x00) {
            /* Command 0x00: Deny all */
            gt86_ble_filter_deny_all();
        } else if (cmd == 0x01) {
            /* Command 0x01: Allow all */
            uint16_t interval = (len >= 3) ? (((uint16_t)buf[1] << 8) | buf[2]) : 0;
            gt86_ble_filter_allow_all(interval);
        } else if (cmd == 0x02) {
            /* Command 0x02: Allow one PID */
            if (len >= 7) {
                uint16_t interval = ((uint16_t)buf[1] << 8) | buf[2];
                /* Bytes 3..6: 32-bit CAN ID. Support both LE and BE encodings */
                uint32_t pid_le = (uint32_t)buf[3] | ((uint32_t)buf[4] << 8) |
                                  ((uint32_t)buf[5] << 16) | ((uint32_t)buf[6] << 24);
                uint32_t pid_be = ((uint32_t)buf[3] << 24) | ((uint32_t)buf[4] << 16) |
                                  ((uint32_t)buf[5] << 8) | (uint32_t)buf[6];

                /* Determine sensible CAN ID: standard 11-bit <= 0x7FF or 29-bit <= 0x1FFFFFFF */
                uint32_t pid = (pid_le <= 0x1FFFFFFF && pid_le != 0) ? pid_le : pid_be;
                gt86_ble_filter_allow_pid(pid, interval);
            }
        } else {
            ESP_LOGW(TAG, "Unknown RaceChrono filter command: 0x%02X", cmd);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = (const ble_uuid_t *)&s_rc_svc_uuid,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                /* Main Data Characteristic (0x0001): READ, NOTIFY */
                .uuid = (const ble_uuid_t *)&s_rc_chr_data_uuid,
                .access_cb = gatt_chr_access_data,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_can_data_val_handle,
            },
            {
                /* Filter Characteristic (0x0002): WRITE */
                .uuid = (const ble_uuid_t *)&s_rc_chr_filter_uuid,
                .access_cb = gatt_chr_access_filter,
                .flags = BLE_GATT_CHR_F_WRITE,
            },
            {
                0, /* End of characteristics */
            }
        },
    },
    {
        /* Standard BLE ELM327 Service (0xFFF0) for Car Scanner / RealDash / Infocar */
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = (const ble_uuid_t *)&s_elm_svc_uuid,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                /* ELM327 TX Characteristic (0xFFF1): READ, NOTIFY */
                .uuid = (const ble_uuid_t *)&s_elm_chr_tx_uuid,
                .access_cb = gatt_chr_access_elm_tx,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_elm_tx_val_handle,
            },
            {
                /* ELM327 RX Characteristic (0xFFF2): WRITE, WRITE_NO_RSP */
                .uuid = (const ble_uuid_t *)&s_elm_chr_rx_uuid,
                .access_cb = gatt_chr_access_elm_rx,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                0, /* End of characteristics */
            }
        },
    },
    {
        0, /* End of services */
    },
};

/* ============================================================================
 * Filter Management APIs
 * ============================================================================ */
void gt86_ble_filter_deny_all(void)
{
    if (s_filter_mutex && xSemaphoreTake(s_filter_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_filter_allow_all = false;
        s_filter_count = 0;
        xSemaphoreGive(s_filter_mutex);
        ESP_LOGI(TAG, "Filter: DENY ALL applied. Telemetry muted until PIDs requested.");
    }
}

void gt86_ble_filter_allow_all(uint16_t interval_ms)
{
    if (s_filter_mutex && xSemaphoreTake(s_filter_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_filter_allow_all = true;
        xSemaphoreGive(s_filter_mutex);
        ESP_LOGI(TAG, "Filter: ALLOW ALL applied (Interval=%u ms).", interval_ms);
    }
}

void gt86_ble_filter_allow_pid(uint32_t can_id, uint16_t interval_ms)
{
    if (!s_filter_mutex || xSemaphoreTake(s_filter_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }

    /* Check if PID already in table; update interval if so */
    for (uint8_t i = 0; i < s_filter_count; i++) {
        if (s_filter_pids[i] == can_id) {
            s_filter_intervals[i] = interval_ms;
            xSemaphoreGive(s_filter_mutex);
            ESP_LOGI(TAG, "Filter: Updated PID 0x%03X (Interval=%u ms)", (unsigned)can_id, interval_ms);
            return;
        }
    }

    /* Add new PID */
    if (s_filter_count < GT86_BLE_MAX_FILTER_IDS) {
        s_filter_pids[s_filter_count] = can_id;
        s_filter_intervals[s_filter_count] = interval_ms;
        s_filter_last_sent_ms[s_filter_count] = 0;
        s_filter_count++;
        ESP_LOGI(TAG, "Filter: Added PID 0x%03X (Interval=%u ms, Total=%u)",
                 (unsigned)can_id, interval_ms, s_filter_count);
    } else {
        ESP_LOGW(TAG, "Filter table full! Cannot add PID 0x%03X", (unsigned)can_id);
    }

    xSemaphoreGive(s_filter_mutex);
}

static bool is_can_id_allowed(uint32_t can_id)
{
    if (s_filter_allow_all) {
        return true;
    }

    if (xSemaphoreTake(s_filter_mutex, 0) == pdTRUE) {
        bool allowed = false;
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

        for (uint8_t i = 0; i < s_filter_count; i++) {
            if (s_filter_pids[i] == can_id) {
                uint16_t interval = s_filter_intervals[i];
                if (interval > 0) {
                    if ((now_ms - s_filter_last_sent_ms[i]) >= interval) {
                        s_filter_last_sent_ms[i] = now_ms;
                        allowed = true;
                    } else {
                        allowed = false; /* Suppressed by rate limit */
                    }
                } else {
                    allowed = true;
                }
                break;
            }
        }
        xSemaphoreGive(s_filter_mutex);
        return allowed;
    }

    /* Fallback if mutex contended: allow frame */
    return true;
}

/* ============================================================================
 * GAP & Advertising Management
 * ============================================================================ */
static int ble_gap_event(struct ble_gap_event *event, void *arg);
static volatile bool s_ble_enabled = true;
static volatile bool s_ble_synced  = false;

static void ble_advertise(void)
{
    if (!s_ble_enabled) {
        return;
    }
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    int rc;

    memset(&fields, 0, sizeof(fields));

    /* General discoverable mode, BR/EDR not supported */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* 16-bit Service UUIDs: 0x1FF8 (RaceChrono DIY) + 0xFFF0 (BLE ELM327)
     * Total Primary ADV payload = 3 (flags) + 6 (2x UUID16) + 17 (name) + 3 (tx_pwr) = 29 bytes <= 31B */
    fields.uuids16 = (ble_uuid16_t[]){
        BLE_UUID16_INIT(GT86_BLE_SERVICE_UUID_16),
        BLE_UUID16_INIT(0xFFF0)
    };
    fields.num_uuids16 = 2;
    fields.uuids16_is_complete = 1;

    /* Complete Local Name */
    const char *name = s_config.device_name ? s_config.device_name : GT86_BLE_DEFAULT_DEVICE_NAME;
    fields.name = (uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;

    /* Transmit Power Level */
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_set_fields failed; rc=%d", rc);
        return;
    }

    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND; /* Undirected connectable */
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN; /* General discoverable */
    adv_params.itvl_min = 320; /* 200 ms (320 * 0.625ms) - low power/thermal */
    adv_params.itvl_max = 480; /* 300 ms (480 * 0.625ms) */

    rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_start failed; rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "BLE Advertising active: '%s' [UUID: 0x1FF8 / %s]",
                 name, GT86_BLE_SERVICE_UUID_STR);
    }
}

/**
 * @brief NimBLE GAP Event Callback
 */
static int ble_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "BLE Peer Connection %s (status=%d, handle=%d)",
                 event->connect.status == 0 ? "ESTABLISHED" : "FAILED",
                 event->connect.status, event->connect.conn_handle);
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_is_connected = true;
            s_elm_notify_enabled = false;
            s_stats.is_connected = true;
            s_stats.connect_count++;
            gt86_elm327_ctx_init(&s_ble_elm_ctx);
            s_ble_elm_line_len = 0;
            s_ble_elm_prev_cr = false;

            /* Request fast connection interval (15ms - 30ms) for real-time telemetry */
            struct ble_gap_upd_params params = {
                .itvl_min = 12,              /* 15 ms (12 * 1.25ms) */
                .itvl_max = 24,              /* 30 ms (24 * 1.25ms) */
                .latency = 0,
                .supervision_timeout = 400,  /* 4.0 seconds */
                .min_ce_len = 0,
                .max_ce_len = 0,
            };
            ble_gap_update_params(s_conn_handle, &params);
        } else {
            ble_advertise();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE Peer Disconnected (reason=%d)", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_is_connected = false;
        s_notify_enabled = false;
        s_elm_notify_enabled = false;
        s_ble_elm_line_len = 0;
        s_ble_elm_prev_cr = false;
        s_stats.is_connected = false;
        s_stats.notify_enabled = false;
        s_stats.disconnect_count++;
        ble_advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        ESP_LOGI(TAG, "BLE Subscription Changed: val_handle=%d, cur_notify=%d",
                 event->subscribe.attr_handle, event->subscribe.cur_notify);
        if (event->subscribe.attr_handle == s_can_data_val_handle) {
            s_notify_enabled = event->subscribe.cur_notify;
            s_stats.notify_enabled = s_notify_enabled;
            if (s_notify_enabled) {
                ESP_LOGI(TAG, ">>> RaceChrono subscribed to CAN telemetry notifications! Streaming active. <<<");
            } else {
                ESP_LOGI(TAG, "RaceChrono unsubscribed from CAN notifications.");
            }
        } else if (event->subscribe.attr_handle == s_elm_tx_val_handle) {
            s_elm_notify_enabled = event->subscribe.cur_notify;
            ESP_LOGI(TAG, ">>> BLE ELM327 (0xFFF1) notifications %s <<<",
                     s_elm_notify_enabled ? "ENABLED" : "DISABLED");
        }
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "BLE MTU Updated: %d bytes (Max batch payload: %d bytes)",
                 event->mtu.value, event->mtu.value - 3);
        s_stats.mtu_size = event->mtu.value;
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ble_advertise();
        break;

    default:
        break;
    }
    return 0;
}

static void on_ble_sync(void)
{
    s_ble_synced = true;
    /* Set Device Name in Generic Access Service */
    const char *name = s_config.device_name ? s_config.device_name : GT86_BLE_DEFAULT_DEVICE_NAME;
    ble_svc_gap_device_name_set(name);

    /* Start Advertising if enabled */
    if (s_ble_enabled) {
        ble_advertise();
    } else {
        ESP_LOGI(TAG, "BLE synced (disabled by settings; radio idle/modem sleep)");
    }
}

static void on_ble_reset(int reason)
{
    ESP_LOGE(TAG, "NimBLE host reset; reason=%d", reason);
}

static void ble_host_task(void *param)
{
    ESP_LOGI(TAG, "NimBLE Host Task executing on Core %d", xPortGetCoreID());
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ============================================================================
 * Multi-Frame Batching & BLE TX Streaming Task
 * ============================================================================ */
static inline uint16_t get_max_batch_payload(void)
{
    if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return 20;
    }
    uint16_t mtu = ble_att_mtu(s_conn_handle);
    if (mtu <= 3) {
        return 20;
    }
    uint16_t payload = mtu - 3;
    if (payload > sizeof(s_batch_buf)) {
        payload = sizeof(s_batch_buf);
    }
    return payload;
}

static void append_frame_to_batch(const gt86_ble_frame_t *f)
{
    if ((s_batch_len + GT86_BLE_BYTES_PER_CAN_FRAME) > sizeof(s_batch_buf)) {
        flush_batch();
    }

    /* 4 bytes Little Endian CAN ID */
    s_batch_buf[s_batch_len + 0] = (uint8_t)(f->can_id & 0xFF);
    s_batch_buf[s_batch_len + 1] = (uint8_t)((f->can_id >> 8) & 0xFF);
    s_batch_buf[s_batch_len + 2] = (uint8_t)((f->can_id >> 16) & 0xFF);
    s_batch_buf[s_batch_len + 3] = (uint8_t)((f->can_id >> 24) & 0xFF);

    /* 8 bytes CAN Data Payload */
    memset(&s_batch_buf[s_batch_len + 4], 0, 8);
    uint8_t dlc = (f->dlc > 8) ? 8 : f->dlc;
    memcpy(&s_batch_buf[s_batch_len + 4], f->data, dlc);

    /* Update cache for direct READ */
    memcpy(s_last_frame_buf, &s_batch_buf[s_batch_len], GT86_BLE_BYTES_PER_CAN_FRAME);
    s_last_frame_len = GT86_BLE_BYTES_PER_CAN_FRAME;

    s_batch_len += GT86_BLE_BYTES_PER_CAN_FRAME;
    s_batch_frames++;
}

static void flush_batch(void)
{
    if (s_batch_len == 0 || !s_is_connected || !s_notify_enabled) {
        s_batch_len = 0;
        s_batch_frames = 0;
        return;
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(s_batch_buf, s_batch_len);
    if (om != NULL) {
        /* ble_gatts_notify_custom consumes 'om' regardless of return status */
        int rc = ble_gatts_notify_custom(s_conn_handle, s_can_data_val_handle, om);
        if (rc == 0) {
            s_stats.notifications_sent++;
            s_stats.bytes_sent += s_batch_len;
        } else {
            s_stats.tx_error_count++;
            if (rc != BLE_HS_ENOMEM) {
                ESP_LOGD(TAG, "ble_gatts_notify_custom error; rc=%d", rc);
            }
        }
    } else {
        s_stats.tx_error_count++;
        ESP_LOGW(TAG, "MSYS mbuf pool exhausted (size=%u)", s_batch_len);
    }

    s_batch_len = 0;
    s_batch_frames = 0;
}

static void gt86_ble_tx_task(void *pvParameters)
{
    ESP_LOGI(TAG, "BLE CAN TX Streaming Task active on Core %d", xPortGetCoreID());

    gt86_ble_frame_t frame;
    TickType_t flush_wait_ticks = pdMS_TO_TICKS(s_config.flush_period_ms);
    if (flush_wait_ticks == 0) flush_wait_ticks = 1;

    while (1) {
        /* Block until a CAN frame arrives or flush timer expires; sleep 1s when disconnected */
        TickType_t wait_ticks = (s_is_connected && s_notify_enabled) ? flush_wait_ticks : pdMS_TO_TICKS(1000);
        if (xQueueReceive(s_can_queue, &frame, wait_ticks) == pdTRUE) {
            if (s_is_connected && s_notify_enabled) {
                uint16_t max_payload = get_max_batch_payload();
                append_frame_to_batch(&frame);

                /* Drain pending frames from queue into current batch (cached MTU avoids per-frame host lock) */
                while (uxQueueMessagesWaiting(s_can_queue) > 0 &&
                       (s_batch_len + GT86_BLE_BYTES_PER_CAN_FRAME) <= max_payload &&
                       (s_batch_frames < s_config.batch_max_frames)) {
                    if (xQueueReceive(s_can_queue, &frame, 0) == pdTRUE) {
                        append_frame_to_batch(&frame);
                    }
                }

                /* Check if batch is full */
                if ((s_batch_len + GT86_BLE_BYTES_PER_CAN_FRAME) > max_payload ||
                    (s_batch_frames >= s_config.batch_max_frames)) {
                    flush_batch();
                }
            } else {
                /* Discard when subscriber absent */
                s_batch_len = 0;
                s_batch_frames = 0;
            }
        } else {
            /* Timeout: Flush pending buffered frames (or discard stale batch if disconnected) */
            if (s_batch_len > 0) {
                flush_batch();
            }
        }
    }
}

/* ============================================================================
 * Public APIs
 * ============================================================================ */
esp_err_t gt86_ble_init(const gt86_ble_config_t *config)
{
    if (s_initialized) {
        return ESP_OK;
    }

    if (config) {
        s_config = *config;
    } else {
        gt86_ble_config_t def = GT86_BLE_CONFIG_DEFAULT();
        s_config = def;
    }

    memset(&s_stats, 0, sizeof(s_stats));
    s_stats.mtu_size = 23; /* Standard initial BLE ATT MTU */
    s_filter_allow_all = s_config.filter_allow_all;
    s_filter_count = 0;

    /* Create Filter Mutex */
    s_filter_mutex = xSemaphoreCreateMutex();
    if (!s_filter_mutex) {
        ESP_LOGE(TAG, "Failed to create filter mutex");
        return ESP_ERR_NO_MEM;
    }

    /* Create FreeRTOS Ingestion Queue */
    s_can_queue = xQueueCreate(s_config.queue_size, sizeof(gt86_ble_frame_t));
    if (!s_can_queue) {
        ESP_LOGE(TAG, "Failed to create CAN ingestion queue");
        vSemaphoreDelete(s_filter_mutex);
        return ESP_ERR_NO_MEM;
    }

    /* Initialize NimBLE Port */
    esp_err_t ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(ret));
        vQueueDelete(s_can_queue);
        vSemaphoreDelete(s_filter_mutex);
        return ret;
    }

    /* Configure NimBLE Host */
    ble_hs_cfg.sync_cb = on_ble_sync;
    ble_hs_cfg.reset_cb = on_ble_reset;
    ble_hs_cfg.gatts_register_cb = NULL;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    /* Initialize GAP and GATT Services */
    ble_svc_gap_init();
    ble_svc_gatt_init();

    /* Register RaceChrono Service (0x1FF8) */
    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_count_cfg failed; rc=%d", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_add_svcs failed; rc=%d", rc);
        return ESP_FAIL;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "GT86 BLE component initialized successfully (Service: 0x1FF8)");
    return ESP_OK;
}

esp_err_t gt86_ble_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_started) {
        return ESP_OK;
    }

    /* Launch NimBLE Host FreeRTOS Task */
    nimble_port_freertos_init(ble_host_task);

    /* Launch BLE CAN TX Streaming Task */
    BaseType_t ret = xTaskCreatePinnedToCore(
        gt86_ble_tx_task,
        "gt86_ble_tx",
        s_config.task_stack_size,
        NULL,
        s_config.task_priority,
        &s_tx_task_handle,
        s_config.task_core
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to launch gt86_ble_tx task");
        return ESP_ERR_NO_MEM;
    }

    s_started = true;
    ESP_LOGI(TAG, "GT86 BLE Telemetry Streaming started on Core %d", (int)s_config.task_core);
    return ESP_OK;
}

esp_err_t gt86_ble_stop(void)
{
    if (!s_started) {
        return ESP_OK;
    }

    ble_gap_adv_stop();
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }

    if (s_tx_task_handle) {
        vTaskDelete(s_tx_task_handle);
        s_tx_task_handle = NULL;
    }

    s_started = false;
    ESP_LOGI(TAG, "GT86 BLE Telemetry Streaming stopped");
    return ESP_OK;
}

esp_err_t gt86_ble_set_enabled(bool enabled)
{
    s_ble_enabled = enabled;
    if (!s_started || !s_ble_synced) {
        return ESP_OK;
    }
    if (!enabled) {
        ble_gap_adv_stop();
        if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        ESP_LOGI(TAG, "BLE disabled by user (advertising stopped; modem sleep active)");
    } else {
        if (!s_is_connected && !ble_gap_adv_active()) {
            ble_advertise();
        }
        ESP_LOGI(TAG, "BLE enabled by user");
    }
    return ESP_OK;
}

bool gt86_ble_is_connected(void)
{
    return s_is_connected && (s_notify_enabled || s_elm_notify_enabled);
}

esp_err_t gt86_ble_send_can_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc)
{
    s_stats.frames_received++;

    /* Drop immediately if no subscriber is active (Zero CPU overhead) */
    if (!s_initialized || !s_is_connected || !s_notify_enabled) {
        return ESP_OK;
    }

    /* Filter check */
    if (!is_can_id_allowed(can_id)) {
        s_stats.frames_filtered_out++;
        return ESP_OK;
    }

    gt86_ble_frame_t frame;
    frame.can_id = can_id;
    frame.dlc = (dlc > 8) ? 8 : dlc;
    if (data && frame.dlc > 0) {
        memcpy(frame.data, data, frame.dlc);
    }
    if (frame.dlc < 8) {
        memset(&frame.data[frame.dlc], 0, 8 - frame.dlc);
    }

    /* Non-blocking queue insertion */
    if (xQueueSend(s_can_queue, &frame, 0) != pdTRUE) {
        s_stats.frames_dropped++;
        return ESP_ERR_NO_MEM;
    }

    s_stats.frames_queued++;
    return ESP_OK;
}

esp_err_t gt86_ble_synthesize_telemetry(float oil_press_bar,
                                        float oil_temp_c,
                                        float water_temp_c,
                                        uint8_t gear,
                                        float fuel_pct,
                                        float battery_volt)
{
    if (!s_initialized || !s_is_connected || !s_notify_enabled) {
        return ESP_OK;
    }

    float p_clamped   = (oil_press_bar < 0.0f) ? 0.0f : (oil_press_bar > 650.0f ? 650.0f : oil_press_bar);
    float ot_clamped  = (oil_temp_c + 40.0f < 0.0f) ? 0.0f : (oil_temp_c + 40.0f > 255.0f ? 255.0f : (oil_temp_c + 40.0f));
    float wt_clamped  = (water_temp_c + 40.0f < 0.0f) ? 0.0f : (water_temp_c + 40.0f > 255.0f ? 255.0f : (water_temp_c + 40.0f));
    float fl_clamped  = (fuel_pct < 0.0f) ? 0.0f : (fuel_pct > 100.0f ? 100.0f : fuel_pct);
    float bv_clamped  = (battery_volt <= 0.0f) ? 14.2f : (battery_volt > 30.0f ? 30.0f : battery_volt);
    uint16_t press_cbar  = (uint16_t)(p_clamped * 100.0f + 0.5f);
    uint8_t  oil_t_raw   = (uint8_t)(ot_clamped + 0.5f);
    uint8_t  water_t_raw = (uint8_t)(wt_clamped + 0.5f);
    uint8_t  fuel_raw    = (uint8_t)(fl_clamped + 0.5f);
    uint16_t batt_mv     = (uint16_t)(bv_clamped * 1000.0f + 0.5f);

    /*
     * 1. CAN Frame 0x361 (Fuel Level, Oil Temp, Oil Pressure, Gear, Battery)
     * Compatible with RaceChrono equations:
     * - Oil Temp (C): bytesToUint(raw, 0, 1) - 40
     * - Fuel Level (%): bytesToUint(raw, 1, 1)
     * - Oil Press (bar): bytesToUint(raw, 2, 2) * 0.01
     * - Gear: bytesToUint(raw, 4, 1)
     * - Battery (V): bytesToUint(raw, 5, 2) / 1000.0
     */
    uint8_t d361[8];
    d361[0] = oil_t_raw;                          /* Byte 0: Oil Temp (°C + 40) */
    d361[1] = fuel_raw;                           /* Byte 1: Fuel Tank Level % (0..100) */
    d361[2] = (uint8_t)(press_cbar & 0xFF);       /* Bytes 2-3: Oil Pressure (0.01 bar/LSB) LE */
    d361[3] = (uint8_t)((press_cbar >> 8) & 0xFF);
    d361[4] = gear;                               /* Byte 4: Gear Position (0=N, 1..6=1st..6th, 7=R) */
    d361[5] = (uint8_t)(batt_mv & 0xFF);          /* Bytes 5-6: Battery Voltage mV LE */
    d361[6] = (uint8_t)((batt_mv >> 8) & 0xFF);
    d361[7] = 0x00;

    gt86_ble_send_can_frame(0x361, d361, 8);

    /*
     * 2. CAN Frame 0x2D0 (Dedicated Custom Oil Pressure Frame)
     * - Oil Press (bar): bytesToUint(raw, 0, 2) * 0.01 OR bytesToUint(raw, 2, 2) * 0.01
     * - Gear: bytesToUint(raw, 4, 1)
     * - Fuel %: bytesToUint(raw, 5, 1)
     */
    uint8_t d2d0[8];
    d2d0[0] = (uint8_t)(press_cbar & 0xFF);       /* Bytes 0-1: Oil Pressure centibar */
    d2d0[1] = (uint8_t)((press_cbar >> 8) & 0xFF);
    d2d0[2] = (uint8_t)(press_cbar & 0xFF);       /* Bytes 2-3: Oil Pressure centibar (mirror) */
    d2d0[3] = (uint8_t)((press_cbar >> 8) & 0xFF);
    d2d0[4] = gear;                               /* Byte 4: Gear Position */
    d2d0[5] = fuel_raw;                           /* Byte 5: Fuel % */
    d2d0[6] = (uint8_t)(batt_mv & 0xFF);
    d2d0[7] = (uint8_t)((batt_mv >> 8) & 0xFF);

    gt86_ble_send_can_frame(0x2D0, d2d0, 8);

    /*
     * 3. CAN Frame 0x360 (Engine Water Temp & Oil Temp)
     * - Water Temp (C): bytesToUint(raw, 0, 1) - 40 AND bytesToUint(raw, 3, 1) - 40
     * - Oil Temp (C): bytesToUint(raw, 2, 1) - 40
     */
    uint8_t d360[8];
    d360[0] = water_t_raw;                        /* Byte 0: Water Temp */
    d360[1] = 0x00;
    d360[2] = oil_t_raw;                          /* Byte 2: Oil Temp */
    d360[3] = water_t_raw;                        /* Byte 3: Water Temp (OEM offset) */
    d360[4] = 0x00;
    d360[5] = 0x00;
    d360[6] = 0x00;
    d360[7] = 0x00;

    gt86_ble_send_can_frame(0x360, d360, 8);

    return ESP_OK;
}

/* Default AZ6 6MT + 4.100 FD + 215/45R17 N/v ratios (RPM per km/h) */
static portMUX_TYPE s_gear_nv_mux = portMUX_INITIALIZER_UNLOCKED;
static float s_gear_nv[6] = {
    126.13f, 76.11f, 53.60f, 42.19f, 34.79f, 26.68f
};

void gt86_ble_set_drivetrain_config(const uint16_t gear_ratio_m[6],
                                    uint16_t final_drive_m,
                                    uint16_t tire_width_mm,
                                    uint8_t tire_aspect_pct,
                                    uint8_t tire_rim_in)
{
    if (!gear_ratio_m || final_drive_m == 0 || tire_width_mm == 0 || tire_rim_in == 0) {
        return;
    }

    float d_mm = (float)tire_rim_in * 25.4f +
                 2.0f * (float)tire_width_mm * ((float)tire_aspect_pct / 100.0f);
    float c_m = 3.14159265f * d_mm / 1000.0f;
    if (c_m <= 0.1f) {
        return;
    }

    float k_final = (1000.0f / (60.0f * c_m)) * ((float)final_drive_m / 1000.0f);
    float new_nv[6];
    for (int i = 0; i < 6; i++) {
        if (gear_ratio_m[i] == 0) {
            return;
        }
        new_nv[i] = k_final * ((float)gear_ratio_m[i] / 1000.0f);
    }

    portENTER_CRITICAL(&s_gear_nv_mux);
    memcpy(s_gear_nv, new_nv, sizeof(s_gear_nv));
    portEXIT_CRITICAL(&s_gear_nv_mux);
}

uint8_t gt86_ble_estimate_gear(float speed_kmh, uint16_t rpm)
{
    static uint8_t s_gear_curr = 0;
    static uint8_t s_gear_cand = 0;
    static uint8_t s_gear_cnt  = 0;

    if (speed_kmh < 2.0f || rpm < 350) {
        s_gear_curr = 0;
        s_gear_cand = 0;
        s_gear_cnt  = 0;
        return 0; /* Only show N when stopped (speed < 2 km/h) or engine off */
    }

    float nv_local[6];
    portENTER_CRITICAL(&s_gear_nv_mux);
    memcpy(nv_local, s_gear_nv, sizeof(nv_local));
    portEXIT_CRITICAL(&s_gear_nv_mux);

    float ratio = (float)rpm / speed_kmh;
    float best_err = 1e9f;
    uint8_t best_gear = 0;

    for (int i = 0; i < 6; i++) {
        float nv = nv_local[i];
        if (nv <= 0.0f) continue;
        float err = fabsf(ratio - nv) / nv;
        if (err < best_err) {
            best_err = err;
            best_gear = (uint8_t)(i + 1);
        }
    }

    /* While moving, never drop to N during clutch-in / shifting; hold previous gear */
    if (best_err > 0.10f || best_gear == 0) {
        s_gear_cnt = 0;
        return s_gear_curr;
    }

    if (best_gear == s_gear_curr) {
        s_gear_cand = best_gear;
        s_gear_cnt  = 0;
    } else if (best_gear == s_gear_cand) {
        if (++s_gear_cnt >= 5) {
            s_gear_curr = best_gear;
            s_gear_cnt  = 0;
        }
    } else {
        s_gear_cand = best_gear;
        s_gear_cnt  = 1;
    }

    return s_gear_curr;
}

esp_err_t gt86_ble_get_stats(gt86_ble_stats_t *out_stats)
{
    if (!out_stats) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_stats = s_stats;
    return ESP_OK;
}

void gt86_ble_reset_stats(void)
{
    memset(&s_stats, 0, sizeof(s_stats));
    s_stats.is_connected = s_is_connected;
    s_stats.notify_enabled = s_notify_enabled;
    s_stats.mtu_size = 23;
}
