/**
 * @file gt86_ble.h
 * @brief RaceChrono & PC Compatible BLE CAN Telemetry Component for Toyota 86 Logger
 *
 * Implements the official RaceChrono DIY Bluetooth Low Energy (BLE) CAN protocol:
 * - Service UUID: 00001ff8-0000-1000-8000-00805f9b34fb (short 0x1FF8)
 * - Data Characteristic: 00000001-0000-1000-8000-00805f9b34fb (0x0001) [READ, NOTIFY]
 * - Filter Characteristic: 00000002-0000-1000-8000-00805f9b34fb (0x0002) [WRITE]
 *
 * Transmits batched CAN frames (4-byte LE ID + 8-byte payload) with MTU packing,
 * low-latency FreeRTOS queues, dynamic RaceChrono PID filtering, and oil pressure / gear synthesis.
 */

#ifndef GT86_BLE_H
#define GT86_BLE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/* ============================================================================
 * 1. RaceChrono DIY BLE Protocol Identifiers
 * ============================================================================ */
#define GT86_BLE_SERVICE_UUID_16         0x1FF8
#define GT86_BLE_CHAR_DATA_UUID_16       0x0001
#define GT86_BLE_CHAR_FILTER_UUID_16     0x0002

#define GT86_BLE_SERVICE_UUID_STR        "00001ff8-0000-1000-8000-00805f9b34fb"
#define GT86_BLE_CHAR_DATA_UUID_STR      "00000001-0000-1000-8000-00805f9b34fb"
#define GT86_BLE_CHAR_FILTER_UUID_STR    "00000002-0000-1000-8000-00805f9b34fb"

#define GT86_BLE_DEFAULT_DEVICE_NAME     "GT86-CAN-Logger"
#define GT86_BLE_MAX_FILTER_IDS          32
#define GT86_BLE_BYTES_PER_CAN_FRAME     12  /* 4 bytes CAN ID + 8 bytes payload */

/* ============================================================================
 * 2. Configuration & Statistics Data Types
 * ============================================================================ */
typedef struct {
    const char *device_name;          /*!< BLE GAP Advertising Name (default: "GT86-CAN-Logger") */
    uint16_t    queue_size;           /*!< Depth of FreeRTOS CAN frame ingestion queue (default: 64) */
    uint8_t     batch_max_frames;     /*!< Max frames packed per notification (default: 16) */
    uint16_t    flush_period_ms;      /*!< Timeout in ms to flush pending batch (default: 20 ms / 50 Hz) */
    UBaseType_t task_priority;        /*!< FreeRTOS BLE TX Task priority (default: 5) */
    BaseType_t  task_core;            /*!< CPU core affinity for BLE TX Task (default: 0) */
    uint32_t    task_stack_size;      /*!< Stack size for BLE TX Task (default: 4096) */
    bool        filter_allow_all;     /*!< Allow all CAN IDs until filter command received (default: true) */
} gt86_ble_config_t;

#define GT86_BLE_CONFIG_DEFAULT() {             \
    .device_name      = "GT86-CAN-Logger",      \
    .queue_size       = 64,                     \
    .batch_max_frames = 16,                     \
    .flush_period_ms  = 20,                     \
    .task_priority    = 5,                      \
    .task_core        = 0,                      \
    .task_stack_size  = 4096,                   \
    .filter_allow_all = true                    \
}

typedef struct {
    uint32_t frames_received;        /*!< Frames submitted to gt86_ble_send_can_frame */
    uint32_t frames_filtered_out;    /*!< Frames rejected by active RaceChrono filter */
    uint32_t frames_queued;          /*!< Frames accepted into queue */
    uint32_t frames_dropped;         /*!< Frames dropped due to queue saturation */
    uint32_t notifications_sent;     /*!< Total GATT notifications successfully transmitted */
    uint32_t bytes_sent;             /*!< Total binary payload bytes transmitted */
    uint32_t tx_error_count;         /*!< Failed notification calls */
    uint32_t connect_count;          /*!< Count of peer connections */
    uint32_t disconnect_count;       /*!< Count of peer disconnections */
    uint16_t mtu_size;               /*!< Current negotiated ATT MTU size (e.g. 23..512) */
    bool     is_connected;           /*!< True when BLE peer is actively connected */
    bool     notify_enabled;         /*!< True when peer has subscribed to notifications */
} gt86_ble_stats_t;

/* Single binary CAN frame inside BLE batch */
typedef struct {
    uint32_t can_id;                 /*!< 32-bit CAN ID (11-bit standard or 29-bit extended) */
    uint8_t  dlc;                    /*!< Data Length Code (0..8) */
    uint8_t  data[8];                /*!< Raw payload bytes */
} gt86_ble_frame_t;

/* ============================================================================
 * 3. Public API Functions
 * ============================================================================ */

/**
 * @brief Initialize the NimBLE Bluetooth stack, GATT service, and queues
 *
 * @param config Pointer to configuration struct, or NULL for defaults
 * @return ESP_OK on success, or appropriate error code
 */
esp_err_t gt86_ble_init(const gt86_ble_config_t *config);

/**
 * @brief Start BLE advertising and spawn the background TX streaming task
 *
 * @return ESP_OK on success
 */
esp_err_t gt86_ble_start(void);

/**
 * @brief Stop BLE streaming and advertising
 *
 * @return ESP_OK on success
 */
esp_err_t gt86_ble_stop(void);

/**
 * @brief Runtime-safe BLE enable/disable (starts/stops advertising & disconnects)
 *
 * Unlike gt86_ble_stop(), keeps NimBLE host task intact so toggling ON/OFF in
 * settings is safe and lets BT modem sleep drop RF draw to ~1-2 mA when OFF.
 */
esp_err_t gt86_ble_set_enabled(bool enabled);

/**
 * @brief Check if a BLE peer is connected and listening to telemetry notifications
 *
 * @return true if connected and notifications are enabled
 */
bool gt86_ble_is_connected(void);

/**
 * @brief Stream a CAN frame to connected BLE peers
 *
 * Non-blocking, thread-safe. Can be safely invoked directly from CAN RX callbacks
 * or high-frequency tasks. Frames are checked against active RaceChrono filters
 * and batched into multi-frame MTU notifications.
 *
 * @param can_id 11-bit or 29-bit CAN identifier
 * @param data Pointer to 1..8 data bytes
 * @param dlc Number of payload bytes
 * @return ESP_OK if enqueued or ignored (no subscriber), ESP_ERR_NO_MEM if queue full
 */
esp_err_t gt86_ble_send_can_frame(uint32_t can_id, const uint8_t *data, uint8_t dlc);

/**
 * @brief Synthesize virtual telemetry frames for external sensors (Oil Pressure, Gear, Fuel)
 *
 * Generates custom CAN frames to supply RaceChrono with parameters not natively available
 * on factory GT86 CAN:
 * - Frame 0x361: Oil Pressure (bytes 2-3 in 0.01 bar), Gear (byte 4), Oil Temp (byte 0), Fuel % (byte 1)
 * - Frame 0x2D0: Dedicated oil pressure frame (bytes 0-1 & 2-3 in 0.01 bar)
 *
 * @param oil_press_bar Current engine oil pressure in bar
 * @param oil_temp_c Current engine oil temperature in deg C
 * @param water_temp_c Current engine coolant temperature in deg C
 * @param gear Current gear position (0=N, 1..6=1st..6th, 7=R)
 * @param fuel_pct Current fuel level percentage (0..100)
 * @param battery_volt Current battery voltage in volts
 * @return ESP_OK on success
 */
esp_err_t gt86_ble_synthesize_telemetry(float oil_press_bar,
                                        float oil_temp_c,
                                        float water_temp_c,
                                        uint8_t gear,
                                        float fuel_pct,
                                        float battery_volt);

/**
 * @brief Update dynamic drivetrain & tire parameters for gear estimation
 *
 * Pre-computes per-gear N/v (RPM / km/h) ratios from transmission gear ratios,
 * final drive ratio, and tire dimensions. Safe to call at runtime when settings change.
 *
 * @param gear_ratio_m Array of 6 forward gear ratios * 1000 (e.g., 3626 for 3.626:1)
 * @param final_drive_m Final drive ratio * 1000 (e.g., 4100 for 4.100:1)
 * @param tire_width_mm Tire section width in mm (e.g., 215)
 * @param tire_aspect_pct Tire aspect ratio in percent (e.g., 45)
 * @param tire_rim_in Wheel rim diameter in inches (e.g., 17)
 */
void gt86_ble_set_drivetrain_config(const uint16_t gear_ratio_m[6],
                                    uint16_t final_drive_m,
                                    uint16_t tire_width_mm,
                                    uint8_t tire_aspect_pct,
                                    uint8_t tire_rim_in);

/**
 * @brief Estimate manual transmission gear from vehicle speed and engine RPM
 *
 * Uses configured (or default GT86 AZ6 + 4.10 + 215/45R17) N/v ratios with
 * +/-10% matching tolerance and 5-call debounce (~100ms at 50Hz).
 *
 * @param speed_kmh Vehicle speed in km/h
 * @param rpm Engine RPM
 * @return 0 = Neutral / Stopped / Clutch pressed, 1..6 = Gears 1 to 6, 7 = Reverse
 */
uint8_t gt86_ble_estimate_gear(float speed_kmh, uint16_t rpm);

/**
 * @brief Retrieve current BLE telemetry streaming diagnostics and stats
 *
 * @param out_stats Pointer to stats structure
 * @return ESP_OK on success
 */
esp_err_t gt86_ble_get_stats(gt86_ble_stats_t *out_stats);

/**
 * @brief Reset BLE statistics counters
 */
void gt86_ble_reset_stats(void);

/* ============================================================================
 * 4. Filter Control APIs (Called automatically by GATT Characteristic 0x0002)
 * ============================================================================ */
void gt86_ble_filter_deny_all(void);
void gt86_ble_filter_allow_all(uint16_t interval_ms);
void gt86_ble_filter_allow_pid(uint32_t can_id, uint16_t interval_ms);

#ifdef __cplusplus
}
#endif

#endif /* GT86_BLE_H */
