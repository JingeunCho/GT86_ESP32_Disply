/**
 * @file main.c
 * @brief Toyota 86 Defi ADVANCE FD Style Logger - ESP-IDF Main Firmware
 * Hardware Target:
 *   - ESP32-S3 (Primary) / ESP32-P4 (Compatible)
 *   - 4.3-inch 800x480 RGB LCD Panel
 *   - High-Speed 500kbps CAN (TWAI) Interface
 */

#if !defined(LVGL_LIVE_PREVIEW) && !defined(__EMSCRIPTEN__) && defined(__has_include) && __has_include("freertos/FreeRTOS.h")

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "driver/temperature_sensor.h"
#include "driver/usb_serial_jtag.h"

/* Telemetry & Display Modules */
#include "gt86_telemetry_hub.h"
#include "gt86_display.h"
#include "gt86_settings.h"
#include "gt86_can.h"
#include "gt86_dtc_db.h"
#include "gt86_engine.h"
#include "gt86_trip_fuel.h"
#include "gt86_ble.h"
#include "gt86_elm327.h"
#include "gt86_wot.h"

static const char *TAG = "GT86_MAIN";
static volatile bool s_real_car_detected = false;
static volatile bool s_real_car_switch_pending = false;
static volatile bool s_sync_sim_ui_off   = false;
static volatile bool s_headlight_pending = false;
static volatile bool s_headlight_state   = false;
static volatile int64_t s_last_usb_can_ms = 0;

extern void gt86_display_sync_sim_state(bool enabled) __attribute__((weak));
void gt86_app_on_wot_tile_changed(bool active);
void gt86_app_on_wot_logs_refresh(void);

#define TELEMETRY_DISPATCH_PERIOD_MS  20  /* 50 Hz UI refresh */

/**
 * @brief Frame dispatch callback invoked when a valid CAN frame is received
 */
static void on_can_frame_received(const twai_message_t *msg, const gt86_telemetry_t *telemetry, void *user_ctx)
{
    (void)telemetry;
    (void)user_ctx;
    if (!msg) return;

    /* Smart Auto-Switch: If frame arrived from real vehicle physical bus (self == 0),
     * defer simulator stop & NVS update to telemetry task so prio-9 CAN RX never blocks! */
    if (!msg->self) {
        if (!__atomic_load_n(&s_real_car_detected, __ATOMIC_ACQUIRE)) {
            __atomic_store_n(&s_real_car_detected, true, __ATOMIC_RELEASE);
            __atomic_store_n(&s_real_car_switch_pending, true, __ATOMIC_RELEASE);
        }
    }

    /* Defer Headlight / Illumination update to telemetry task (avoids 50ms LVGL lock on CAN RX) */
    if (msg->identifier == GT86_CAN_ID_ILLUMINATION && msg->data_length_code >= 1) {
        bool lights_on = (msg->data[0] & 0x03) != 0;
        __atomic_store_n(&s_headlight_state, lights_on, __ATOMIC_RELEASE);
        __atomic_store_n(&s_headlight_pending, true, __ATOMIC_RELEASE);
    }

    /* Feed frame to Engine Telemetry Processor only for relevant IDs (avoids mutex lock on other frames) */
    switch (msg->identifier) {
        case GT86_CAN_ID_TEMPS:
        case GR86_CAN_ID_TEMPS:
        case GT86_CAN_ID_ENGINE_RPM:
        case GR86_CAN_ID_ENGINE_RPM:
        case GT86_CAN_ID_OIL_PRESS_CUSTOM:
            gt86_engine_parse_can(msg->identifier, msg->data, msg->data_length_code);
            break;
        default:
            break;
    }

    /* Feed frame to Trip & Fuel Computer only for relevant IDs */
    switch (msg->identifier) {
        case GT86_CAN_ID_SPEED_BRAKE:
        case GR86_CAN_ID_SPEED_BRAKE:
        case GT86_CAN_ID_ENGINE_RPM:
        case GR86_CAN_ID_ENGINE_RPM:
        case GT86_CAN_ID_METER_RESP:
        case GT86_CAN_ID_OBD_RESP:
            gt86_trip_fuel_parse_can(msg->identifier, msg->data, msg->data_length_code);
            break;
        default:
            break;
    }

    /* Feed frame to BLE Telemetry Streamer (RaceChrono DIY Protocol).
     * Skip raw 0x360, 0x361, and 0x2D0 because gt86_ble_synthesize_telemetry()
     * transmits RaceChrono-formatted 0x360, 0x361, and 0x2D0 frames at 50Hz. */
    if (msg->identifier != GT86_CAN_ID_TEMPS &&
        msg->identifier != GT86_CAN_ID_FUEL_BATTERY &&
        msg->identifier != GT86_CAN_ID_ODOMETER_FUEL) {
        gt86_ble_send_can_frame(msg->identifier, msg->data, msg->data_length_code);
    }
}

uint8_t gt86_elm327_get_stored_dtcs(char out_codes[][6], uint8_t max_codes)
{
    if (!out_codes || max_codes == 0U) {
        return 0;
    }
    gt86_dtc_result_t dtc;
    if (gt86_can_get_dtc_result(&dtc) != ESP_OK || !dtc.valid || dtc.cleared || dtc.count == 0U) {
        return 0;
    }
    uint8_t n = dtc.count;
    if (n > max_codes) n = max_codes;
    if (n > GT86_DTC_MAX_CODES) n = GT86_DTC_MAX_CODES;
    for (uint8_t i = 0; i < n; i++) {
        memcpy(out_codes[i], dtc.codes[i], 6);
        out_codes[i][5] = '\0';
    }
    return n;
}

/**
 * @brief Main Telemetry Ingestion and UI Dispatch Task (Core 0)
 */
static void gt86_telemetry_task(void *arg)
{
    ESP_LOGI(TAG, "CAN Telemetry Dispatch Task started on Core 0");
    TickType_t last_wake_time = xTaskGetTickCount();

    gt86_engine_data_t eng = {0};
    gt86_trip_fuel_telemetry_t tf = {0};
    gt86_telemetry_t can_telem = {0};
    gt86_hub_state_t hub_state = {0};
    gt86_hub_get_state(&hub_state);
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    bool prev_sim_running = false;
#endif

    temperature_sensor_handle_t tsens_handle = NULL;
    temperature_sensor_config_t tsens_cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&tsens_cfg, &tsens_handle) == ESP_OK) {
        if (temperature_sensor_enable(tsens_handle) != ESP_OK) {
            temperature_sensor_uninstall(tsens_handle);
            tsens_handle = NULL;
        }
    }
    int64_t last_tsens_us = 0;
    int64_t last_can_diag_us = 0;

    while (1) {
        if (__atomic_exchange_n(&s_real_car_switch_pending, false, __ATOMIC_ACQ_REL)) {
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
            gt86_can_sim_stop();
            gt86_engine_clear_oil_press_sensor();
#endif
            gt86_settings_set_sim_enabled(0);
            gt86_can_set_obd_poll_enabled(true);
            s_sync_sim_ui_off = true;
            ESP_LOGW(TAG, ">>> Real GT86 vehicle CAN bus traffic detected! <<<");
            ESP_LOGW(TAG, ">>> Auto-stopped simulator task; switched to 100%% live car data. <<<");
        }
        if (__atomic_exchange_n(&s_headlight_pending, false, __ATOMIC_ACQ_REL)) {
            gt86_settings_set_headlight_state(__atomic_load_n(&s_headlight_state, __ATOMIC_ACQUIRE));
        }
        if (s_sync_sim_ui_off) {
            s_sync_sim_ui_off = false;
            if (gt86_display_sync_sim_state) {
                gt86_display_sync_sim_state(false);
            }
        }
        bool sim_running = false;
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
        sim_running = gt86_can_sim_is_running();
        if (prev_sim_running && !sim_running && !s_real_car_detected) {
            /* Demo stopped: reset simulated live gauges only (preserve saved NVS Trip A/B!) */
            gt86_engine_reset_live_state();
            gt86_trip_fuel_reset_live();
            gt86_can_reset_live_telemetry();
        }
        prev_sim_running = sim_running;
#endif
        int64_t now_ms_disp = esp_timer_get_time() / 1000LL;
        int64_t last_usb_ms = __atomic_load_n(&s_last_usb_can_ms, __ATOMIC_ACQUIRE);
        bool usb_sim_active = (last_usb_ms > 0 && (now_ms_disp - last_usb_ms) < 3000LL);
        gt86_trip_fuel_set_demo_freeze(sim_running || usb_sim_active);

        /* 1. Periodic trip computation update (time integration & NVS autosave) */
        gt86_trip_fuel_periodic_update();

        /* 2. Read latest evaluated state from Engine Domain */
        if (gt86_engine_get_data(&eng) == ESP_OK) {
            hub_state.water_temp      = eng.water_temp_c;
            hub_state.water_temp_peak = eng.peaks.water_temp_peak_c;
            hub_state.oil_temp        = eng.oil_temp_c;
            hub_state.oil_temp_peak   = eng.peaks.oil_temp_peak_c;
            hub_state.oil_press       = eng.oil_press_bar;
            hub_state.oil_press_min   = eng.peaks.oil_press_min_bar;
            hub_state.warn_water      = eng.warnings.water_temp;
            hub_state.warn_oilt       = eng.warnings.oil_temp;
            hub_state.warn_oilp       = eng.warnings.oil_press;
        }

        /* 3. Read latest evaluated state from Trip & Fuel Domain */
        if (gt86_trip_fuel_get_telemetry(&tf) == ESP_OK) {
            hub_state.speed_kmh      = tf.speed_kmh;
            hub_state.rpm            = tf.rpm;
            hub_state.throttle_pct   = tf.throttle_pct;
            hub_state.battery_volt   = tf.battery_volt;
            {
                float fp = tf.fuel_level_pct;
                if (fp < 0.0f) fp = 0.0f;
                if (fp > 100.0f) fp = 100.0f;
                hub_state.fuel_level_pct = (uint8_t)(fp + 0.5f);
            }
            hub_state.trip_a_dist    = tf.trip[GT86_TRIP_A].distance_km;
            hub_state.trip_b_dist    = tf.trip[GT86_TRIP_B].distance_km;
            hub_state.trip_dist      = tf.active_trip_dist_km;
            hub_state.avg_fuel       = tf.active_trip_avg_kml;
            hub_state.inst_fuel      = tf.inst_fuel_kml;
            hub_state.range_km       = tf.range_km;
            hub_state.active_trip    = (uint8_t)tf.active_trip;
            hub_state.warn_fuel      = tf.warn_fuel;
        }

        /* 3b. Estimate gear once, read chassis dynamics & OBD-II AFR from CAN Telemetry */
        uint8_t est_gear = gt86_ble_estimate_gear(hub_state.speed_kmh, hub_state.rpm);
        if (gt86_can_get_telemetry(&can_telem) == ESP_OK) {
            hub_state.brake_bar      = can_telem.brake_press_bar;
            hub_state.intake_temp    = can_telem.intake_temp_c;
            hub_state.ambient_temp   = can_telem.ambient_temp_c;
            hub_state.cat_temp       = can_telem.cat_temp_c;
            hub_state.steering_deg   = can_telem.steering_deg;
            hub_state.yaw_rate_dps   = can_telem.yaw_rate_dps;
            hub_state.lat_g          = can_telem.lat_g;
            hub_state.lon_g          = can_telem.lon_g;
            hub_state.wheel_fl_kmh   = can_telem.wheels.fl_kmh;
            hub_state.wheel_fr_kmh   = can_telem.wheels.fr_kmh;
            hub_state.wheel_rl_kmh   = can_telem.wheels.rl_kmh;
            hub_state.wheel_rr_kmh   = can_telem.wheels.rr_kmh;
            hub_state.slip_ratio_pct = can_telem.wheels.slip_ratio_pct;
            hub_state.c_afr          = can_telem.c_afr;
            hub_state.r_afr          = can_telem.r_afr;
            hub_state.flkc_deg         = can_telem.flkc_deg;
            hub_state.flkc_valid       = can_telem.flkc_valid;
            hub_state.fbkc_deg         = can_telem.fbkc_deg;
            hub_state.fbkc_valid       = can_telem.fbkc_valid;
            hub_state.iam              = can_telem.iam;
            hub_state.iam_valid        = can_telem.iam_valid;
            hub_state.knock_corr_deg   = can_telem.knock_corr_deg;
            hub_state.knock_corr_valid = can_telem.knock_corr_valid;
            hub_state.maf_gps          = can_telem.maf_gps;
            hub_state.maf_voltage      = can_telem.maf_voltage;
            hub_state.maf_volt_valid   = can_telem.maf_volt_valid;
            hub_state.engine_load_pct  = can_telem.engine_load_pct;
            hub_state.engine_load_valid = can_telem.engine_load_valid;
            hub_state.ign_adv_deg      = can_telem.ign_adv_deg;
            hub_state.trc_mode        = (uint8_t)can_telem.trc_mode;
            hub_state.cruise_state    = can_telem.cruise_state;
            hub_state.handbrake_on    = can_telem.handbrake_on;
            hub_state.door_lock_state = 0; /* Pending real-car BIU CAN bit capture */

            /* Feed WOT high-speed logger (20-25 Hz when armed on Tile 1,1) */
            can_telem.gear = est_gear;
            gt86_wot_feed_sample(&can_telem);
        }

        /* 3c. 1 Hz Wi-Fi auto-off check (non-blocking offload to wot_saver_task) */
        static uint8_t s_wifi_tick_div = 0;
        if (++s_wifi_tick_div >= 50U) {
            s_wifi_tick_div = 0;
            gt86_wifi_web_tick();
        }

        /* 3d. Snapshot WOT Logger status for Tile (1,1) UI */
        {
            gt86_wot_status_t ws;
            gt86_wot_get_status(&ws);
            hub_state.wot_state         = (uint8_t)ws.state;
            hub_state.wot_elapsed_s     = ws.elapsed_s;
            hub_state.wot_post_remain_s = ws.post_remain_s;
            hub_state.wot_peak_rpm      = ws.peak_rpm;
            hub_state.wot_peak_maf      = ws.peak_maf_gps;
            hub_state.wot_hz            = ws.actual_hz;
            hub_state.wot_log_count     = ws.log_count;
            hub_state.wot_sd_mounted    = ws.sd_mounted;
            hub_state.wot_wifi_active   = ws.wifi_active;
            hub_state.wot_auto_en       = ws.auto_trigger_en;
            memcpy(hub_state.wot_filename, ws.filename, sizeof(hub_state.wot_filename));
            memcpy(hub_state.wot_status_msg, ws.status_msg, sizeof(hub_state.wot_status_msg));
        }

        /* 4. Update Central Hub */
        hub_state.gear = est_gear;
        gt86_hub_set_state(&hub_state);

        /* 5. Synthesize external oil pressure & slow temps into BLE CAN stream at 10 Hz (not 50 Hz) */
        static uint8_t s_ble_synth_div = 0;
        if (++s_ble_synth_div >= 5U) {
            s_ble_synth_div = 0;
            gt86_ble_synthesize_telemetry(hub_state.oil_press,
                                          hub_state.oil_temp,
                                          hub_state.water_temp,
                                          est_gear,
                                          hub_state.fuel_level_pct,
                                          hub_state.battery_volt);
        }

        /* 5b. Feed cached telemetry snapshot to shared BLE/USB ELM327 emulator */
        {
            uint8_t cflags = 0;
            if (can_telem.abs_active) cflags |= 0x01U;
            if (can_telem.trc_active) cflags |= 0x02U;
            if (can_telem.vdc_active) cflags |= 0x04U;
            gt86_elm327_snapshot_t elm_snap = {
                .rpm            = hub_state.rpm,
                .speed_kmh      = hub_state.speed_kmh,
                .water_temp_c   = hub_state.water_temp,
                .oil_temp_c     = hub_state.oil_temp,
                .oil_press_bar  = hub_state.oil_press,
                .intake_temp_c  = hub_state.intake_temp,
                .ambient_temp_c = hub_state.ambient_temp,
                .maf_gps        = can_telem.maf_gps,
                .throttle_pct   = hub_state.throttle_pct,
                .brake_bar      = hub_state.brake_bar,
                .steering_deg   = hub_state.steering_deg,
                .wheel_fl_kmh   = hub_state.wheel_fl_kmh,
                .wheel_fr_kmh   = hub_state.wheel_fr_kmh,
                .wheel_rl_kmh   = hub_state.wheel_rl_kmh,
                .wheel_rr_kmh   = hub_state.wheel_rr_kmh,
                .fuel_level_pct = (float)hub_state.fuel_level_pct,
                .battery_volt   = hub_state.battery_volt,
                .c_afr          = hub_state.c_afr,
                .r_afr          = hub_state.r_afr,
                .gear           = est_gear,
                .trc_mode       = hub_state.trc_mode,
                .chassis_flags  = cflags,
            };
            gt86_elm327_update_snapshot(&elm_snap);
        }

        /* 6. Sync to 4.3" 800x480 LVGL Display */
        gt86_hub_sync_to_display();

        /* 6b. Push Passive CAN Sniffer status on every revision change (even on ENTER failure) + ~2 Hz while active */
        {
            static uint8_t  s_sniffer_ui_div = 0;
            static uint32_t s_sniffer_prev_rev = 0;
            bool snif_act = gt86_can_sniffer_is_active();
            uint32_t cur_rev = gt86_can_sniffer_get_rev();
            bool rev_changed = (cur_rev != s_sniffer_prev_rev);
            if (rev_changed || (snif_act && ++s_sniffer_ui_div >= 25U)) {
                s_sniffer_ui_div = 0;
                gt86_can_sniffer_status_t ss;
                gt86_can_sniffer_get_status(&ss);
                s_sniffer_prev_rev = ss.rev;
                gt86_ui_sniffer_status_t uis = {
                    .active         = ss.active,
                    .recording      = ss.recording,
                    .sd_ready       = ss.sd_ready,
                    .busy           = ss.busy,
                    .filter_mode    = ss.filter_mode,
                    .format_mode    = ss.format_mode,
                    .bus_fps        = ss.bus_fps,
                    .rx_frames      = ss.rx_frames,
                    .saved_frames   = ss.saved_frames,
                    .dropped_frames = ss.dropped_frames,
                    .file_bytes     = ss.file_bytes,
                    .elapsed_s      = ss.elapsed_s,
                };
                memcpy(uis.filename, ss.filename, sizeof(uis.filename));
                memcpy(uis.status_msg, ss.status_msg, sizeof(uis.status_msg));
                gt86_display_set_sniffer_status(&uis);
            }
        }

        /* 7. Periodic ESP32-S3 MCU Temperature & Resource Telemetry (every 10s) */
        {
            int64_t now_us = esp_timer_get_time();
            if (last_tsens_us == 0 || (now_us - last_tsens_us) >= 10000000LL) {
                float mcu_temp_c = 0.0f;
                if (tsens_handle != NULL && temperature_sensor_get_celsius(tsens_handle, &mcu_temp_c) == ESP_OK) {
                    ESP_LOGI(TAG, "MCU_TEMP: %.1f C", mcu_temp_c);
                    gt86_display_set_mcu_temp(mcu_temp_c);
                }
                ESP_LOGI(TAG, "RES_MON: dram_free=%lu dram_min=%lu psram_free=%lu mcu=%.1fC wot_st=%u wifi=%d telem_stk=%u",
                         (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                         (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                         (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                         mcu_temp_c,
                         (unsigned)hub_state.wot_state,
                         hub_state.wot_wifi_active ? 1 : 0,
                         (unsigned)uxTaskGetStackHighWaterMark(NULL));
                last_tsens_us = now_us;
            }
            /* 8. Periodic Live CAN Diagnostic Readout & DTC Result Sync (every 1s) */
            if (last_can_diag_us == 0 || (now_us - last_can_diag_us) >= 1000000LL) {
                gt86_can_stats_t cstats;
                if (gt86_can_get_stats(&cstats) == ESP_OK) {
                    gt86_display_set_can_diag(cstats.rx_count,
                                              cstats.bus_err_count + cstats.rx_err_count,
                                              cstats.state == TWAI_STATE_RUNNING);
                }
                static uint32_t s_last_dtc_ms = 0;
                static bool s_last_dtc_scanning = false;
                static gt86_ui_dtc_list_t s_ui_dtc_list;
                gt86_dtc_result_t dtc;
                if (gt86_can_get_dtc_result(&dtc) == ESP_OK &&
                    (dtc.updated_ms != s_last_dtc_ms || dtc.scan_in_progress != s_last_dtc_scanning)) {
                    s_last_dtc_ms = dtc.updated_ms;
                    s_last_dtc_scanning = dtc.scan_in_progress;

                    memset(&s_ui_dtc_list, 0, sizeof(s_ui_dtc_list));
                    s_ui_dtc_list.valid            = dtc.valid;
                    s_ui_dtc_list.cleared          = dtc.cleared;
                    s_ui_dtc_list.scan_in_progress = dtc.scan_in_progress;

                    uint8_t n = dtc.count;
                    if (n > GT86_UI_DTC_MAX_ITEMS) n = GT86_UI_DTC_MAX_ITEMS;
                    s_ui_dtc_list.count = n;

                    for (uint8_t i = 0; i < n; i++) {
                        memcpy(s_ui_dtc_list.items[i].code, dtc.codes[i], sizeof(s_ui_dtc_list.items[i].code));
                        s_ui_dtc_list.items[i].code[5] = '\0';
                        s_ui_dtc_list.items[i].source  = dtc.sources[i];
                        gt86_dtc_db_lookup(s_ui_dtc_list.items[i].code,
                                           s_ui_dtc_list.items[i].desc_ko,
                                           sizeof(s_ui_dtc_list.items[i].desc_ko),
                                           s_ui_dtc_list.items[i].desc_en,
                                           sizeof(s_ui_dtc_list.items[i].desc_en));
                    }

                    s_ui_dtc_list.freeze_valid = dtc.freeze.valid;
                    memcpy(s_ui_dtc_list.freeze_dtc, dtc.freeze.dtc_code, sizeof(s_ui_dtc_list.freeze_dtc));
                    s_ui_dtc_list.freeze_dtc[5]       = '\0';
                    s_ui_dtc_list.freeze_water_c      = dtc.freeze.water_temp_c;
                    s_ui_dtc_list.freeze_rpm          = dtc.freeze.rpm;
                    s_ui_dtc_list.freeze_speed_kmh    = dtc.freeze.speed_kmh;
                    s_ui_dtc_list.freeze_throttle_pct = dtc.freeze.throttle_pct;

                    gt86_display_set_dtc_list(&s_ui_dtc_list);
                }
                last_can_diag_us = now_us;
                {
                    static char s_last_fan_st[64] = "";
                    char fan_st[64];
                    gt86_can_get_fan_probe_status(fan_st, sizeof(fan_st));
                    if (fan_st[0] != '\0' && strcmp(fan_st, s_last_fan_st) != 0) {
                        strncpy(s_last_fan_st, fan_st, sizeof(s_last_fan_st) - 1);
                        s_last_fan_st[sizeof(s_last_fan_st) - 1] = '\0';
                        gt86_display_set_fan_status(fan_st);
                    }
                }
            }
        }

        TickType_t now = xTaskGetTickCount();
        const TickType_t period = pdMS_TO_TICKS(TELEMETRY_DISPATCH_PERIOD_MS);
        if ((TickType_t)(now - last_wake_time) >= period) {
            /* Overrun: reset phase and yield 1 tick to prevent Core 0 starvation */
            last_wake_time = now;
            vTaskDelay(1);
        } else {
            vTaskDelayUntil(&last_wake_time, period);
        }
    }
}

/**
 * @brief Lightweight USB-Serial/JTAG PC CAN Injector Task (Core 0)
 * Accepts ASCII lines over COM7: "CAN <HEX_ID> <HEX_BYTES>\n"
 * Example: "CAN 0D1 0807000000000000\n"
 */
static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static volatile bool s_usb_jtag_pause_req = false;
static volatile bool s_usb_jtag_paused    = false;

static void on_usb_msc_prepare(bool entering_msc)
{
    if (entering_msc) {
        __atomic_store_n(&s_usb_jtag_pause_req, true, __ATOMIC_RELEASE);
        for (int i = 0; i < 40; i++) {
            if (__atomic_load_n(&s_usb_jtag_paused, __ATOMIC_ACQUIRE)) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    } else {
        __atomic_store_n(&s_usb_jtag_pause_req, false, __ATOMIC_RELEASE);
    }
}

static void gt86_usb_can_rx_task(void *arg)
{
    (void)arg;
    usb_serial_jtag_driver_config_t usb_cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_cfg.rx_buffer_size = 512;
    usb_cfg.tx_buffer_size = 512;
    bool jtag_installed = (usb_serial_jtag_driver_install(&usb_cfg) == ESP_OK);
    if (!jtag_installed) {
        ESP_LOGW(TAG, "USB-Serial/JTAG RX driver already installed or unavailable");
    }

    ESP_LOGI(TAG, "USB PC CAN Injector & ELM327 Emulator active on USB-Serial/JTAG");

    gt86_elm327_ctx_t usb_elm_ctx;
    gt86_elm327_ctx_init(&usb_elm_ctx);
    bool usb_elm_log_silenced = false;
    bool prev_cr = false;

    char line[64];
    char resp[128];
    size_t len = 0;
    uint8_t rx_buf[64];

    while (1) {
        if (__atomic_load_n(&s_usb_jtag_pause_req, __ATOMIC_ACQUIRE)) {
            if (jtag_installed) {
                (void)usb_serial_jtag_driver_uninstall();
                jtag_installed = false;
            }
            __atomic_store_n(&s_usb_jtag_paused, true, __ATOMIC_RELEASE);
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (__atomic_load_n(&s_usb_jtag_paused, __ATOMIC_ACQUIRE)) {
            if (!jtag_installed) {
                jtag_installed = (usb_serial_jtag_driver_install(&usb_cfg) == ESP_OK);
            }
            __atomic_store_n(&s_usb_jtag_paused, false, __ATOMIC_RELEASE);
        }
        if (!jtag_installed) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        int n = usb_serial_jtag_read_bytes(rx_buf, sizeof(rx_buf), pdMS_TO_TICKS(100));
        if (n <= 0) continue;

        for (int i = 0; i < n; i++) {
            char ch = (char)rx_buf[i];
            if (ch == '\n' && prev_cr) {
                prev_cr = false;
                continue;
            }
            prev_cr = (ch == '\r');

            if (ch == '\r' || ch == '\n') {
                line[len] = '\0';
                if (strcmp(line, "FANLOG") == 0 || strcmp(line, "DTCLOG") == 0) {
                    const char *path = (line[0] == 'F') ? "/storage/fan_probe.txt" : "/storage/dtc_hist.txt";
                    FILE *f = fopen(path, "r");
                    if (!f) {
                        const char *empty_msg = "(no log file)\r\n";
                        usb_serial_jtag_write_bytes((const uint8_t *)empty_msg, strlen(empty_msg), pdMS_TO_TICKS(50));
                    } else {
                        char fbuf[128];
                        size_t rd;
                        while ((rd = fread(fbuf, 1, sizeof(fbuf), f)) > 0) {
                            usb_serial_jtag_write_bytes((const uint8_t *)fbuf, rd, pdMS_TO_TICKS(100));
                        }
                        fclose(f);
                    }
                } else if (strcmp(line, "WOTARM") == 0) {
                    gt86_app_on_wot_tile_changed(true);
                    const char *m = "WOT ARMED\r\n";
                    usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                } else if (strcmp(line, "WOTDISARM") == 0) {
                    gt86_app_on_wot_tile_changed(false);
                    const char *m = "WOT DISARMED\r\n";
                    usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                } else if (strcmp(line, "WOTWIFI") == 0) {
                    gt86_wot_request_wifi_toggle();
                    const char *m = "WOT WIFI TOGGLE SENT\r\n";
                    usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                } else if (strcmp(line, "WOTLIST") == 0) {
                    gt86_app_on_wot_logs_refresh();
                    const char *m = "WOT LIST REFRESH SENT\r\n";
                    usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                } else if (strcmp(line, "WOTSTAT") == 0) {
                    gt86_wot_status_t ws;
                    gt86_wot_get_status(&ws);
                    char sbuf[160];
                    int sl = snprintf(sbuf, sizeof(sbuf),
                                      "WOT st=%u t=%.1fs pk=%urpm/%.1fgps hz=%.1f logs=%lu sd=%d file=%s\r\n",
                                      (unsigned)ws.state, ws.elapsed_s, (unsigned)ws.peak_rpm,
                                      ws.peak_maf_gps, ws.actual_hz, (unsigned long)ws.log_count,
                                      ws.sd_mounted ? 1 : 0, ws.filename);
                    if (sl > 0) usb_serial_jtag_write_bytes((const uint8_t *)sbuf, (size_t)sl, pdMS_TO_TICKS(50));
                } else if (strncmp(line, "WOTHEAD ", 8) == 0) {
                    const char *fn = &line[8];
                    bool safe = (fn[0] != '\0' && strlen(fn) <= 60 && strstr(fn, "..") == NULL);
                    for (const char *p = fn; safe && *p; p++) {
                        char c = *p;
                        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
                            safe = false;
                        }
                    }
                    size_t fnlen = strlen(fn);
                    if (fnlen <= 4 || strcasecmp(fn + fnlen - 4, ".csv") != 0) safe = false;
                    if (!safe) {
                        const char *m = "(invalid csv filename)\r\n";
                        usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                    } else {
                        char path[128];
                        snprintf(path, sizeof(path), "%.32s/%.60s", gt86_storage_dir(), fn);
                        FILE *f = fopen(path, "r");
                        if (!f) {
                            const char *m = "(wot csv not found)\r\n";
                            usb_serial_jtag_write_bytes((const uint8_t *)m, strlen(m), pdMS_TO_TICKS(50));
                        } else {
                            char lbuf[256];
                            int lines = 0;
                            while (fgets(lbuf, sizeof(lbuf), f) && lines < 12) {
                                usb_serial_jtag_write_bytes((const uint8_t *)lbuf, strlen(lbuf), pdMS_TO_TICKS(50));
                                lines++;
                            }
                            fclose(f);
                        }
                    }
                } else if (strncmp(line, "CANDUMP ", 8) == 0) {
                    uint8_t mode = (uint8_t)strtoul(&line[8], NULL, 10);
                    gt86_can_set_dump_mode(mode);
                } else if (len >= 8 && strncmp(line, "TX7E0 ", 6) == 0) {
                    const char *p = &line[6];
                    while (*p == ' ' || *p == '\t') p++;
                    uint8_t tx_buf[8];
                    uint8_t tx_len = 0;
                    while (tx_len < 8 && p[0] && p[1]) {
                        int hi = hex_nibble(p[0]);
                        int lo = hex_nibble(p[1]);
                        if (hi < 0 || lo < 0) break;
                        tx_buf[tx_len++] = (uint8_t)((hi << 4) | lo);
                        p += 2;
                    }
                    if (tx_len > 0) {
                        gt86_can_diag_tx(tx_buf, tx_len);
                    }
                } else if (len >= 7 && strncmp(line, "CAN ", 4) == 0) {
                    char *endp = NULL;
                    unsigned long can_id = strtoul(&line[4], &endp, 16);
                    if (endp && can_id <= 0x7FFUL) {
                        while (*endp == ' ' || *endp == '\t') endp++;
                        twai_message_t msg = {
                            .identifier = (uint32_t)can_id,
                            .data_length_code = 0,
                            .self = 1,
                        };
                        while (msg.data_length_code < 8 && endp[0] && endp[1]) {
                            int hi = hex_nibble(endp[0]);
                            int lo = hex_nibble(endp[1]);
                            if (hi < 0 || lo < 0) break;
                            msg.data[msg.data_length_code++] = (uint8_t)((hi << 4) | lo);
                            endp += 2;
                        }
                        if (msg.data_length_code > 0) {
                            gt86_trip_fuel_set_demo_freeze(true);
                            __atomic_store_n(&s_last_usb_can_ms, esp_timer_get_time() / 1000LL, __ATOMIC_RELEASE);
                            gt86_can_enqueue_rx(&msg);
                        }
                    }
                } else if (len > 0 || usb_elm_log_silenced) {
                    /* Silence ESP-IDF USB logs once an ELM327 client starts talking (skip leading whitespace) */
                    if (!usb_elm_log_silenced) {
                        const char *p = line;
                        while (*p == ' ' || *p == '\t') p++;
                        if ((p[0] == 'A' || p[0] == 'a') && (p[1] == 'T' || p[1] == 't')) {
                            esp_log_level_set("*", ESP_LOG_NONE);
                            usb_elm_log_silenced = true;
                        }
                    }
                    size_t rlen = gt86_elm327_process_cmd(&usb_elm_ctx, line, resp, sizeof(resp));
                    size_t sent = 0;
                    while (sent < rlen) {
                        int w = usb_serial_jtag_write_bytes((const uint8_t *)&resp[sent],
                                                            rlen - sent, pdMS_TO_TICKS(50));
                        if (w <= 0) break;
                        sent += (size_t)w;
                    }
                }
                len = 0;
            } else if (len < sizeof(line) - 1) {
                line[len++] = ch;
            }
        }
    }
}

/* WOT Tile (1,1) UI Hooks (overrides weak stubs in gt86_display.c) */
void gt86_app_on_wot_tile_changed(bool active)
{
    gt86_can_set_wot_mode(active);
    gt86_wot_set_armed(active);
}

void gt86_app_on_wot_manual_toggle(void)
{
    gt86_wot_manual_toggle();
}

void gt86_app_on_wot_auto_toggle(void)
{
    gt86_wot_auto_toggle();
}

void gt86_app_on_wot_wifi_toggle(void)
{
    gt86_wot_request_wifi_toggle();
}

void gt86_app_on_wot_logs_refresh(void)
{
    gt86_wot_request_list_refresh();
}

void gt86_app_on_wot_log_delete(const char *filename)
{
    gt86_wot_request_log_delete(filename);
}

void gt86_app_on_wifi_auto_off_changed(uint8_t mode)
{
    gt86_wifi_web_set_auto_off_mode(mode);
}

void gt86_app_on_usb_disk_toggle(void)
{
    gt86_wot_request_usb_msc_toggle();
}

void gt86_app_on_sniffer_enter(void)
{
    gt86_can_sniffer_request_enter();
}

void gt86_app_on_sniffer_exit(void)
{
    gt86_can_sniffer_request_exit();
}

void gt86_app_on_sniffer_rec_toggle(void)
{
    gt86_can_sniffer_request_toggle_log();
}

void gt86_app_on_sniffer_filter_changed(uint8_t mode)
{
    gt86_can_sniffer_set_filter(mode);
}

void gt86_app_on_sniffer_format_changed(uint8_t mode)
{
    gt86_can_sniffer_set_format(mode);
}

void gt86_app_request_reboot(void)
{
    gt86_wot_request_reboot();
}

void app_main(void)
{
    ESP_LOGI(TAG, "==========================================================");
    ESP_LOGI(TAG, " Toyota 86 Defi ADVANCE FD Logger Firmware (4.3\" 800x480)");
    ESP_LOGI(TAG, " Supported Architectures: ESP32-S3 / ESP32-P4 (ESP-IDF 5.x)");
    ESP_LOGI(TAG, "==========================================================");

    /* 1. Initialize NVS (Non-Volatile Storage for Odometer, Trip & Settings Persistence) */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* 1b. Mount SPIFFS '/storage' partition for DTC Dictionary & Scan History */
    if (gt86_dtc_db_init() != ESP_OK) {
        ESP_LOGW(TAG, "SPIFFS '/storage' mount failed; using built-in DTC dictionary only");
    }

    /* 2. Initialize Dual-Mode Backlight & Settings Subsystem (NVS namespace "gt86_cfg") */
    ESP_ERROR_CHECK(gt86_settings_init());
    {
        uint8_t car_model = gt86_settings_get_car_model();
        gt86_can_set_vehicle_profile((gt86_vehicle_profile_t)car_model);
        ESP_LOGI(TAG, "Active Vehicle Profile: %s",
                 (car_model == 1U) ? "GR86 (ZN8)" : "GT86 (ZN6)");
    }

    /* 3. Initialize Telemetry State Hub */
    gt86_hub_init();

    /* 4. Initialize Engine Telemetry Domain (Default Thresholds & Peak/Min Safety) */
    ESP_ERROR_CHECK(gt86_engine_init(NULL));

    /* 5. Initialize Trip Computer & Fuel Economy Domain (Restores NVS Tripmeter) */
    ESP_ERROR_CHECK(gt86_trip_fuel_init(NULL));
    {
        uint8_t trip_rst_mode = gt86_settings_get_trip_auto_reset();
        gt86_trip_set_auto_reset_mode((gt86_trip_auto_reset_mode_t)trip_rst_mode);
        if (trip_rst_mode == GT86_TRIP_AUTO_RESET_ON_IGN) {
            gt86_trip_reset(GT86_TRIP_A);
            ESP_LOGI(TAG, "Auto-reset Trip A on ignition ON");
        }
    }

    /* 6. Initialize 4.3" 800x480 RGB LCD & LVGL Display Driver (Task on Core 1) */
    gt86_display_init();

    /* 6b. Initialize WOT High-Speed Logger, Passive CAN Sniffer & MicroSD/SPIFFS Storage (after CH422G init) */
    gt86_usb_msc_register_prepare_cb(on_usb_msc_prepare);
    if (gt86_wot_init() != ESP_OK) {
        ESP_LOGW(TAG, "WOT logger initialization warning (check MicroSD/PSRAM)");
    }
    if (gt86_can_sniffer_init() != ESP_OK) {
        ESP_LOGW(TAG, "CAN sniffer worker initialization warning");
    }
    gt86_wifi_web_set_auto_off_mode(gt86_settings_get_wifi_auto_off());
    
    /* Apply initial persistent NVS brightness (Day: 85%, Night: 35% default) */
    uint8_t boot_brightness = gt86_settings_get_current_brightness();
    gt86_display_set_backlight(boot_brightness);

    /* 6. Initialize TWAI (CAN) Hardware Driver (Waveshare 4.3B: dedicated GPIO 15/16) */
    gt86_can_config_t can_cfg = GT86_CAN_CONFIG_DEFAULT();
    can_cfg.tx_io_num = CONFIG_GT86_CAN_TX_GPIO;
    can_cfg.rx_io_num = CONFIG_GT86_CAN_RX_GPIO;
    ESP_ERROR_CHECK(gt86_can_init(&can_cfg));

    /* Register Ingestion Callback */
    gt86_can_register_rx_callback(on_can_frame_received, NULL);

    /* Start TWAI bus */
    ESP_ERROR_CHECK(gt86_can_start());

    /* 7. Initialize & Start RaceChrono DIY BLE Telemetry Service (Core 0) */
    gt86_ble_config_t ble_cfg = GT86_BLE_CONFIG_DEFAULT();
    ble_cfg.task_core = 0;
    ESP_ERROR_CHECK(gt86_ble_init(&ble_cfg));

    gt86_drivetrain_cfg_t dt_cfg;
    gt86_settings_get_drivetrain(&dt_cfg);
    gt86_ble_set_drivetrain_config(dt_cfg.gear_ratio_m, dt_cfg.final_drive_m,
                                   dt_cfg.tire_width_mm, dt_cfg.tire_aspect_pct,
                                   dt_cfg.tire_rim_in);

    gt86_ble_set_enabled(gt86_settings_get_ble_enabled() != 0);
    ESP_ERROR_CHECK(gt86_ble_start());

    /* 8. Start Internal Real-Time CAN Simulator (Desk Simulation Mode) or Enable OBD-II Polling */
#if !defined(CONFIG_GT86_PRODUCTION_BUILD)
    bool sim_en = (gt86_settings_get_sim_enabled() != 0);
    gt86_can_set_obd_poll_enabled(!sim_en);
    if (sim_en) {
        ESP_LOGW(TAG, "Starting GT86 CAN Bus Demo Simulator Task");
        gt86_trip_fuel_set_demo_freeze(true);
        gt86_can_sim_start(NULL);
        gt86_can_sim_set_auto_cycle(true, 15000);
    }
#else
    gt86_can_set_obd_poll_enabled(true);
#endif

    /* 9. Launch Main Telemetry Ingestion Task on Core 0 (UI runs on Core 1) */
    xTaskCreatePinnedToCore(
        gt86_telemetry_task,
        "gt86_telem",
        6144,
        NULL,
        6,
        NULL,
        0 /* Core 0 */
    );

    /* 10. Launch USB-Serial/JTAG PC CAN Injector & ELM327 Task on Core 0 (low priority) */
    xTaskCreatePinnedToCore(
        gt86_usb_can_rx_task,
        "gt86_usb_can",
        4096,
        NULL,
        3,
        NULL,
        0 /* Core 0 */
    );

    ESP_LOGI(TAG, "GT86 Logger system startup complete!");
}

#else /* LVGL_LIVE_PREVIEW / __EMSCRIPTEN__ */

#define GT86_PREVIEW_INCLUDED_FROM_MAIN 1
#include "../components/gt86_display/gt86_defi_ui_43.c"

void lvgl_live_preview_init(void)
{
    gt86_ui_43_live_preview_start();
}

#endif /* !LVGL_LIVE_PREVIEW */
