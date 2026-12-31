/**
 * @file gt86_sd.c
 * @brief Waveshare ESP32-S3-Touch-LCD-4.3B MicroSD (SPI2 + CH422G EXIO4) & SPIFFS fallback
 */

#include "gt86_wot.h"
#include "gt86_display.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/unistd.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_vfs_fat.h"
#include "esp_spiffs.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "driver/gpio.h"

static const char *TAG = "GT86_SD";

/* Waveshare ESP32-S3-Touch-LCD-4.3B onboard MicroSD SPI2 pins */
#define GT86_SD_PIN_MOSI    GPIO_NUM_11
#define GT86_SD_PIN_CLK     GPIO_NUM_12
#define GT86_SD_PIN_MISO    GPIO_NUM_13
#define GT86_SD_MOUNT_PT    "/sdcard"
#define GT86_SD_WOT_DIR     "/sdcard/wot"
#define GT86_SPIFFS_PT      "/storage"

static SemaphoreHandle_t s_sd_mutex       = NULL;
static SemaphoreHandle_t s_mode_arb_mutex = NULL;
static bool          s_spi_bus_ready  = false;
static bool          s_sd_mounted     = false;
static bool          s_spiffs_mounted = false;
static bool          s_sd_msc_locked  = false;
static sdmmc_card_t *s_sd_card        = NULL;
static sdmmc_card_t *s_msc_sd_card    = NULL;
static sdspi_dev_handle_t s_msc_sd_handle = -1;
static uint32_t      s_sd_total_mb    = 0;
static int64_t       s_last_sd_fail_ms = 0;

#define GT86_SD_REMOUNT_COOLDOWN_MS 10000LL

static esp_err_t mount_sd_internal(void)
{
    if (s_sd_mounted) {
        return ESP_OK;
    }

    if (!s_spi_bus_ready) {
        spi_bus_config_t bus_cfg = {
            .mosi_io_num     = GT86_SD_PIN_MOSI,
            .miso_io_num     = GT86_SD_PIN_MISO,
            .sclk_io_num     = GT86_SD_PIN_CLK,
            .quadwp_io_num   = -1,
            .quadhd_io_num   = -1,
            .max_transfer_sz = 16384,
        };
        esp_err_t bus_err = spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
        if (bus_err != ESP_OK && bus_err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "SPI2 bus init failed: %s", esp_err_to_name(bus_err));
            return bus_err;
        }
        s_spi_bus_ready = true;
    }

    /* Assert CH422G EXIO4 (SD_CS) LOW. SD card is the sole device on SPI2. */
    (void)gt86_display_set_sd_cs(false);

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    host.max_freq_khz = 10000; /* 10 MHz conservative for rock-solid reliability */

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = GPIO_NUM_NC; /* Controlled via CH422G EXIO4 */
    slot_cfg.host_id = host.slot;

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 6,
        .allocation_unit_size   = 16 * 1024,
    };

    esp_err_t err = esp_vfs_fat_sdspi_mount(GT86_SD_MOUNT_PT, &host, &slot_cfg, &mount_cfg, &s_sd_card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "MicroSD not detected or mount failed (%s) - will use SPIFFS fallback",
                 esp_err_to_name(err));
        (void)gt86_display_set_sd_cs(true);
        s_sd_card = NULL;
        s_last_sd_fail_ms = esp_timer_get_time() / 1000LL;
        return err;
    }

    s_last_sd_fail_ms = 0;
    s_sd_mounted = true;
    struct stat st = {0};
    if (stat(GT86_SD_WOT_DIR, &st) != 0) {
        mkdir(GT86_SD_WOT_DIR, 0775);
    }

    uint64_t card_mb = ((uint64_t)s_sd_card->csd.capacity * s_sd_card->csd.sector_size) / (1024ULL * 1024ULL);
    s_sd_total_mb = (uint32_t)card_mb;
    ESP_LOGI(TAG, "MicroSD mounted at %s (%llu MB)", GT86_SD_MOUNT_PT, (unsigned long long)card_mb);
    return ESP_OK;
}

static esp_err_t mount_spiffs_fallback(void)
{
    if (s_spiffs_mounted) {
        return ESP_OK;
    }
    /* Partition "storage" is normally already mounted at "/storage" by gt86_dtc_db_init(). */
    size_t total = 0, used = 0;
    if (esp_spiffs_info("storage", &total, &used) == ESP_OK) {
        s_spiffs_mounted = true;
        ESP_LOGI(TAG, "Using existing SPIFFS '/storage' fallback (%u / %u KB used)",
                 (unsigned)(used / 1024U), (unsigned)(total / 1024U));
        return ESP_OK;
    }
    esp_vfs_spiffs_conf_t conf = {
        .base_path              = GT86_SPIFFS_PT,
        .partition_label        = "storage",
        .max_files              = 5,
        .format_if_mount_failed = true,
    };
    esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err == ESP_OK) {
        s_spiffs_mounted = true;
        if (esp_spiffs_info("storage", &total, &used) == ESP_OK) {
            ESP_LOGI(TAG, "SPIFFS fallback mounted at %s (%u / %u KB used)",
                     GT86_SPIFFS_PT, (unsigned)(used / 1024U), (unsigned)(total / 1024U));
        }
    } else {
        ESP_LOGE(TAG, "SPIFFS mount failed: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t gt86_storage_init(void)
{
    if (!s_sd_mutex) {
        s_sd_mutex = xSemaphoreCreateMutex();
    }
    if (!s_mode_arb_mutex) {
        s_mode_arb_mutex = xSemaphoreCreateMutex();
    }
    esp_err_t ret = ESP_FAIL;
    if (s_sd_mutex && xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        ret = mount_sd_internal();
        if (ret != ESP_OK) {
            ret = mount_spiffs_fallback();
        }
        xSemaphoreGive(s_sd_mutex);
    }
    return ret;
}

static esp_err_t remount_sd_impl(bool force)
{
    if (s_sd_msc_locked) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_sd_mounted) {
        return ESP_OK;
    }
    esp_err_t ret = ESP_FAIL;
    if (s_sd_mutex && xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        if (s_sd_msc_locked) {
            ret = ESP_ERR_INVALID_STATE;
        } else if (s_sd_mounted) {
            ret = ESP_OK;
        } else if (!force && s_last_sd_fail_ms > 0 &&
                   ((esp_timer_get_time() / 1000LL) - s_last_sd_fail_ms) < GT86_SD_REMOUNT_COOLDOWN_MS) {
            ret = ESP_ERR_NOT_FOUND;
        } else {
            ret = mount_sd_internal();
        }
        xSemaphoreGive(s_sd_mutex);
    }
    return ret;
}

esp_err_t gt86_storage_remount_sd(void)
{
    return remount_sd_impl(false);
}

esp_err_t gt86_storage_remount_sd_force(void)
{
    return remount_sd_impl(true);
}

esp_err_t gt86_storage_acquire_sd_for_msc(sdmmc_card_t **out_card)
{
    if (!out_card) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_card = NULL;

    if (!s_sd_mutex) {
        s_sd_mutex = xSemaphoreCreateMutex();
        if (!s_sd_mutex) {
            return ESP_ERR_NO_MEM;
        }
    }

    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    if (s_sd_msc_locked && s_msc_sd_card != NULL) {
        *out_card = s_msc_sd_card;
        xSemaphoreGive(s_sd_mutex);
        return ESP_OK;
    }

    /* 1. Unmount FatFs cleanly so the PC host has exclusive block-level ownership */
    if (s_sd_mounted && s_sd_card != NULL) {
        esp_vfs_fat_sdcard_unmount(GT86_SD_MOUNT_PT, s_sd_card);
        s_sd_card = NULL;
        s_sd_mounted = false;
    }

    /* 2. Ensure SPI2 bus and CH422G EXIO4 (SD CS LOW) are ready */
    if (!s_spi_bus_ready) {
        spi_bus_config_t bus_cfg = {
            .mosi_io_num     = GT86_SD_PIN_MOSI,
            .miso_io_num     = GT86_SD_PIN_MISO,
            .sclk_io_num     = GT86_SD_PIN_CLK,
            .quadwp_io_num   = -1,
            .quadhd_io_num   = -1,
            .max_transfer_sz = 16384,
        };
        esp_err_t bus_err = spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
        if (bus_err != ESP_OK && bus_err != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "SPI2 bus init failed for MSC: %s", esp_err_to_name(bus_err));
            xSemaphoreGive(s_sd_mutex);
            return bus_err;
        }
        s_spi_bus_ready = true;
    }

    (void)gt86_display_set_sd_cs(false);

    esp_err_t err = sdspi_host_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "sdspi_host_init failed: %s", esp_err_to_name(err));
        (void)gt86_display_set_sd_cs(true);
        xSemaphoreGive(s_sd_mutex);
        return err;
    }

    sdspi_device_config_t slot_cfg = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_cfg.gpio_cs = GPIO_NUM_NC; /* Controlled via CH422G EXIO4 */
    slot_cfg.host_id = SPI2_HOST;

    sdspi_dev_handle_t dev_hdl = -1;
    err = sdspi_host_init_device(&slot_cfg, &dev_hdl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "sdspi_host_init_device failed: %s", esp_err_to_name(err));
        (void)gt86_display_set_sd_cs(true);
        xSemaphoreGive(s_sd_mutex);
        return err;
    }

    sdmmc_card_t *card = (sdmmc_card_t *)calloc(1, sizeof(sdmmc_card_t));
    if (!card) {
        sdspi_host_remove_device(dev_hdl);
        (void)gt86_display_set_sd_cs(true);
        xSemaphoreGive(s_sd_mutex);
        return ESP_ERR_NO_MEM;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = dev_hdl;
    host.max_freq_khz = 10000;

    err = sdmmc_card_init(&host, card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "MicroSD not detected for USB Disk mode (%s)", esp_err_to_name(err));
        free(card);
        sdspi_host_remove_device(dev_hdl);
        (void)gt86_display_set_sd_cs(true);
        xSemaphoreGive(s_sd_mutex);
        return ESP_ERR_NOT_FOUND;
    }

    s_msc_sd_handle = dev_hdl;
    s_msc_sd_card   = card;
    s_sd_msc_locked = true;
    *out_card       = card;
    ESP_LOGI(TAG, "MicroSD acquired for USB MSC (%llu MB)",
             (unsigned long long)(((uint64_t)card->csd.capacity * card->csd.sector_size) / (1024ULL * 1024ULL)));
    xSemaphoreGive(s_sd_mutex);
    return ESP_OK;
}

void gt86_storage_release_sd_from_msc(void)
{
    if (!s_sd_mutex) {
        return;
    }
    if (xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return;
    }

    if (s_msc_sd_card != NULL) {
        free(s_msc_sd_card);
        s_msc_sd_card = NULL;
    }
    if (s_msc_sd_handle >= 0) {
        sdspi_host_remove_device(s_msc_sd_handle);
        s_msc_sd_handle = -1;
    }
    s_sd_msc_locked = false;
    (void)gt86_display_set_sd_cs(true);

    /* Remount FatFs for local WOT logging & Web UI (bypass cooldown on MSC exit) */
    s_last_sd_fail_ms = 0;
    (void)mount_sd_internal();
    xSemaphoreGive(s_sd_mutex);
}

bool gt86_wot_mode_lock(uint32_t timeout_ms)
{
    if (!s_mode_arb_mutex) {
        s_mode_arb_mutex = xSemaphoreCreateMutex();
        if (!s_mode_arb_mutex) {
            return false;
        }
    }
    return xSemaphoreTake(s_mode_arb_mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void gt86_wot_mode_unlock(void)
{
    if (s_mode_arb_mutex) {
        xSemaphoreGive(s_mode_arb_mutex);
    }
}

bool gt86_storage_is_ready(void)
{
    return s_sd_mounted || s_spiffs_mounted;
}

bool gt86_storage_is_sd(void)
{
    return s_sd_mounted;
}

const char *gt86_storage_dir(void)
{
    return s_sd_mounted ? GT86_SD_WOT_DIR : GT86_SPIFFS_PT;
}

uint32_t gt86_storage_count_logs(void)
{
    if (!s_sd_mutex || xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return 0;
    }
    if (!s_sd_mounted && !s_spiffs_mounted) {
        xSemaphoreGive(s_sd_mutex);
        return 0;
    }
    if (s_sd_msc_locked && !s_spiffs_mounted) {
        xSemaphoreGive(s_sd_mutex);
        return 0;
    }
    const char *dir_path = (s_sd_mounted && !s_sd_msc_locked) ? GT86_SD_WOT_DIR : GT86_SPIFFS_PT;
    DIR *dir = opendir(dir_path);
    if (!dir) {
        xSemaphoreGive(s_sd_mutex);
        return 0;
    }
    uint32_t count = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        size_t len = strlen(ent->d_name);
        if (len > 4 && strcasecmp(ent->d_name + len - 4, ".csv") == 0) {
            count++;
        }
    }
    closedir(dir);
    xSemaphoreGive(s_sd_mutex);
    return count;
}

uint32_t gt86_storage_free_mb(void)
{
    if (!s_sd_mutex || xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return 0;
    }
    uint32_t free_mb = 0;
    if (s_sd_mounted && !s_sd_msc_locked) {
        /* Avoid esp_vfs_fat_info() full FAT32 cluster scan on 16GB+ SD cards over SPI */
        free_mb = s_sd_total_mb;
    } else if (s_spiffs_mounted) {
        size_t total = 0, used = 0;
        if (esp_spiffs_info("storage", &total, &used) == ESP_OK && total >= used) {
            free_mb = (uint32_t)((total - used) / (1024U * 1024U));
        }
    }
    xSemaphoreGive(s_sd_mutex);
    return free_mb;
}

static bool sd_is_safe_csv(const char *name)
{
    if (!name || name[0] == '\0' || strlen(name) > 47) return false;
    if (strstr(name, "..") != NULL) return false;
    for (const char *p = name; *p; p++) {
        char c = *p;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
            return false;
        }
    }
    size_t len = strlen(name);
    return (len > 4 && strcasecmp(name + len - 4, ".csv") == 0);
}

uint32_t gt86_storage_list_logs(gt86_wot_file_entry_t *out, uint32_t max_entries)
{
    if (!out || max_entries == 0) {
        return 0;
    }
    if (!s_sd_mutex || xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return 0;
    }
    if ((!s_sd_mounted && !s_spiffs_mounted) || (s_sd_msc_locked && !s_spiffs_mounted)) {
        xSemaphoreGive(s_sd_mutex);
        return 0;
    }
    const char *dir_path = (s_sd_mounted && !s_sd_msc_locked) ? GT86_SD_WOT_DIR : GT86_SPIFFS_PT;
    DIR *dir = opendir(dir_path);
    if (!dir) {
        xSemaphoreGive(s_sd_mutex);
        return 0;
    }
    uint32_t count = 0;
    struct dirent *ent;
    char full[128];
    while ((ent = readdir(dir)) != NULL && count < max_entries) {
        if (!sd_is_safe_csv(ent->d_name)) continue;
        snprintf(out[count].name, sizeof(out[count].name), "%.47s", ent->d_name);
        snprintf(full, sizeof(full), "%.32s/%.47s", dir_path, ent->d_name);
        struct stat st = {0};
        out[count].size_bytes = (stat(full, &st) == 0 && st.st_size > 0) ? (uint32_t)st.st_size : 0;
        count++;
    }
    closedir(dir);
    xSemaphoreGive(s_sd_mutex);

    /* Sort newest-first (lexicographical descending) */
    for (uint32_t i = 0; i + 1 < count; i++) {
        for (uint32_t j = i + 1; j < count; j++) {
            if (strcmp(out[j].name, out[i].name) > 0) {
                gt86_wot_file_entry_t tmp = out[i];
                out[i] = out[j];
                out[j] = tmp;
            }
        }
    }
    return count;
}

bool gt86_storage_delete_log(const char *filename)
{
    if (!sd_is_safe_csv(filename)) {
        return false;
    }
    if (!s_sd_mutex || xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return false;
    }
    if ((!s_sd_mounted && !s_spiffs_mounted) || (s_sd_msc_locked && !s_spiffs_mounted)) {
        xSemaphoreGive(s_sd_mutex);
        return false;
    }
    const char *dir_path = (s_sd_mounted && !s_sd_msc_locked) ? GT86_SD_WOT_DIR : GT86_SPIFFS_PT;
    char full[128];
    snprintf(full, sizeof(full), "%.32s/%.47s", dir_path, filename);
    bool ok = (unlink(full) == 0);
    xSemaphoreGive(s_sd_mutex);
    return ok;
}
