/**
 * @file gt86_usb_msc.c
 * @brief On-Demand USB Mass Storage (MicroSD Disk Mode) via TinyUSB MSC
 *
 * Keeps USB-Serial/JTAG active during normal driving/flashing (0 B TinyUSB DRAM cost).
 * When the user enables USB Disk Mode in Settings, cleanly hands off MicroSD and the
 * ESP32-S3 internal USB PHY to TinyUSB MSC on Core 0, then restores both on exit.
 */

#include "gt86_wot.h"
#include "gt86_display.h"

#include <string.h>
#include "sdkconfig.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if defined(CONFIG_TINYUSB_MSC_ENABLED) && CONFIG_TINYUSB_MSC_ENABLED
#include "tinyusb.h"
#include "tusb_msc_storage.h"
#include "esp_private/usb_phy.h"
#endif

static const char *TAG = "GT86_USB_MSC";

static volatile bool             s_msc_active = false;
static volatile bool             s_msc_busy   = false;
static gt86_usb_msc_prepare_cb_t s_prepare_cb = NULL;

#if defined(CONFIG_TINYUSB_MSC_ENABLED) && CONFIG_TINYUSB_MSC_ENABLED
static usb_phy_handle_t s_jtag_phy_hdl = NULL;

static void restore_usb_serial_jtag_phy(void)
{
    if (s_jtag_phy_hdl != NULL) {
        return;
    }
    usb_phy_config_t jtag_conf = {
        .controller = USB_PHY_CTRL_SERIAL_JTAG,
        .target     = USB_PHY_TARGET_INT,
    };
    esp_err_t err = usb_new_phy(&jtag_conf, &s_jtag_phy_hdl);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Restore USB-Serial/JTAG PHY returned %s", esp_err_to_name(err));
        s_jtag_phy_hdl = NULL;
    }
}

static void release_usb_serial_jtag_phy(void)
{
    if (s_jtag_phy_hdl != NULL) {
        (void)usb_del_phy(s_jtag_phy_hdl);
        s_jtag_phy_hdl = NULL;
    }
}

static void msc_mount_changed_cb(tinyusb_msc_event_t *event)
{
    if (!event) {
        return;
    }
    if (event->type == TINYUSB_MSC_EVENT_MOUNT_CHANGED) {
        ESP_LOGI(TAG, "USB MSC mount changed: app_mounted=%d",
                 event->mount_changed_data.is_mounted ? 1 : 0);
        if (event->mount_changed_data.is_mounted && s_msc_active) {
            /* PC safely ejected or disconnected USB -> exit USB Disk Mode cleanly on Core 0 worker */
            gt86_wot_request_usb_msc_stop();
        }
    }
}
#endif

void gt86_usb_msc_register_prepare_cb(gt86_usb_msc_prepare_cb_t cb)
{
    s_prepare_cb = cb;
}

bool gt86_usb_msc_is_active(void)
{
    return __atomic_load_n(&s_msc_active, __ATOMIC_ACQUIRE) ||
           __atomic_load_n(&s_msc_busy, __ATOMIC_ACQUIRE);
}

esp_err_t gt86_usb_msc_start(void)
{
#if defined(CONFIG_TINYUSB_MSC_ENABLED) && CONFIG_TINYUSB_MSC_ENABLED
    if (!gt86_wot_mode_lock(2000)) {
        ESP_LOGW(TAG, "USB Disk Mode start timed out waiting for mode arbitration lock");
        return ESP_ERR_TIMEOUT;
    }
    if (__atomic_load_n(&s_msc_active, __ATOMIC_ACQUIRE)) {
        gt86_wot_mode_unlock();
        return ESP_OK;
    }
    if (__atomic_exchange_n(&s_msc_busy, true, __ATOMIC_ACQ_REL)) {
        gt86_wot_mode_unlock();
        return ESP_ERR_INVALID_STATE;
    }

    if (gt86_can_sniffer_is_active()) {
        ESP_LOGW(TAG, "Cannot start USB Disk Mode while Passive CAN Sniffer is active");
        gt86_display_set_usb_disk_state(false, "SNIFFER 활성");
        __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Entering USB Disk Mode (MicroSD -> PC)...");

    /* 1. Stop Wi-Fi Web UI if running so HTTP server cannot access /sdcard concurrently */
    if (gt86_wifi_web_is_running()) {
        gt86_wifi_web_stop();
    }

    /* 2. Acquire raw MicroSD handle (unmounts local FatFs cleanly) */
    sdmmc_card_t *card = NULL;
    esp_err_t err = gt86_storage_acquire_sd_for_msc(&card);
    if (err != ESP_OK || card == NULL) {
        ESP_LOGW(TAG, "Cannot start USB Disk Mode: MicroSD unavailable (%s)", esp_err_to_name(err));
        gt86_display_set_usb_disk_state(false, "SD 없음");
        __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        return (err != ESP_OK) ? err : ESP_ERR_NOT_FOUND;
    }

    /* 3. Pause USB-Serial/JTAG RX task and release any previously restored JTAG PHY handle */
    if (s_prepare_cb) {
        s_prepare_cb(true);
    }
    release_usb_serial_jtag_phy();

    /* 4. Ensure CH422G USB_SEL routes D+/D- to USB-C port */
    gt86_display_set_usb_mode(true);
    vTaskDelay(pdMS_TO_TICKS(20));

    /* 5. Register MicroSD with TinyUSB MSC storage backend */
    const tinyusb_msc_sdmmc_config_t msc_cfg = {
        .card                      = card,
        .callback_mount_changed    = msc_mount_changed_cb,
        .callback_premount_changed = NULL,
        .mount_config = {
            .format_if_mount_failed = false,
            .max_files              = 4,
            .allocation_unit_size   = 16 * 1024,
        },
    };
    err = tinyusb_msc_storage_init_sdmmc(&msc_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_msc_storage_init_sdmmc failed: %s", esp_err_to_name(err));
        gt86_storage_release_sd_from_msc();
        restore_usb_serial_jtag_phy();
        if (s_prepare_cb) {
            s_prepare_cb(false);
        }
        gt86_display_set_usb_disk_state(false, "USB 연결 없음");
        __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        return err;
    }

    /* 6. Install TinyUSB driver (switches internal USB PHY to USB-OTG Device MSC on Core 0) */
    const tinyusb_config_t tusb_cfg = {
        .device_descriptor        = NULL,
        .string_descriptor        = NULL,
        .string_descriptor_count  = 0,
        .external_phy             = false,
        .configuration_descriptor = NULL,
        .self_powered             = false,
        .vbus_monitor_io          = -1,
    };
    err = tinyusb_driver_install(&tusb_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_driver_install failed: %s", esp_err_to_name(err));
        tinyusb_msc_storage_deinit();
        gt86_storage_release_sd_from_msc();
        restore_usb_serial_jtag_phy();
        if (s_prepare_cb) {
            s_prepare_cb(false);
        }
        gt86_display_set_usb_disk_state(false, "USB 연결 없음");
        __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
        gt86_wot_mode_unlock();
        return err;
    }

    __atomic_store_n(&s_msc_active, true, __ATOMIC_RELEASE);
    __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
    gt86_wot_mode_unlock();
    gt86_display_set_usb_disk_state(true, "USB 디스크 활성");
    ESP_LOGI(TAG, "USB Disk Mode ACTIVE (PC removable drive ready)");
    return ESP_OK;
#else
    gt86_display_set_usb_disk_state(false, "USB 연결 없음");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

void gt86_usb_msc_stop(void)
{
#if defined(CONFIG_TINYUSB_MSC_ENABLED) && CONFIG_TINYUSB_MSC_ENABLED
    if (!__atomic_load_n(&s_msc_active, __ATOMIC_ACQUIRE)) {
        return;
    }
    __atomic_store_n(&s_msc_busy, true, __ATOMIC_RELEASE);
    __atomic_store_n(&s_msc_active, false, __ATOMIC_RELEASE);

    ESP_LOGI(TAG, "Exiting USB Disk Mode...");

    /* 1. Tear down TinyUSB stack & OTG PHY (clean USB disconnect on PC host) */
    esp_err_t err = tinyusb_driver_uninstall();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "tinyusb_driver_uninstall returned %s", esp_err_to_name(err));
    }

    /* 2. Ensure TinyUSB VFS mount (if triggered by PC eject) is released before deinit */
    (void)tinyusb_msc_storage_unmount();
    tinyusb_msc_storage_deinit();

    /* 3. Release raw SDSPI handle and remount /sdcard FatFs for WOT logger */
    gt86_storage_release_sd_from_msc();

    /* 4. Restore internal USB PHY back to USB-Serial/JTAG and resume RX task */
    vTaskDelay(pdMS_TO_TICKS(30));
    restore_usb_serial_jtag_phy();
    if (s_prepare_cb) {
        s_prepare_cb(false);
    }

    __atomic_store_n(&s_msc_busy, false, __ATOMIC_RELEASE);
    gt86_display_set_usb_disk_state(false, "USB + CAN READY");
    ESP_LOGI(TAG, "USB Disk Mode stopped; MicroSD & USB-Serial/JTAG restored");
#endif
}
