/**
 * @file gt86_sd.c
 * @brief Waveshare ESP32-S3-Touch-LCD-4.3B MicroSD (SPI2 + CH422G EXIO4) & SPIFFS fallback
 */

#include "gt86_wot.h"
#include "gt86_display.h"

#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/unistd.h>

#include "esp_log.h"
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

static SemaphoreHandle_t s_sd_mutex   = NULL;
static bool          s_spi_bus_ready  = false;
static bool          s_sd_mounted     = false;
static bool          s_spiffs_mounted = false;
static sdmmc_card_t *s_sd_card        = NULL;
static uint32_t      s_sd_total_mb    = 0;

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
        return err;
    }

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

esp_err_t gt86_storage_remount_sd(void)
{
    if (s_sd_mounted) {
        return ESP_OK;
    }
    esp_err_t ret = ESP_FAIL;
    if (s_sd_mutex && xSemaphoreTake(s_sd_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        ret = mount_sd_internal();
        xSemaphoreGive(s_sd_mutex);
    }
    return ret;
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
    if (!gt86_storage_is_ready()) {
        return 0;
    }
    DIR *dir = opendir(gt86_storage_dir());
    if (!dir) {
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
    return count;
}

uint32_t gt86_storage_free_mb(void)
{
    if (s_sd_mounted) {
        /* Avoid esp_vfs_fat_info() full FAT32 cluster scan on 16GB+ SD cards over SPI */
        return s_sd_total_mb;
    }
    if (s_spiffs_mounted) {
        size_t total = 0, used = 0;
        if (esp_spiffs_info("storage", &total, &used) == ESP_OK && total >= used) {
            return (uint32_t)((total - used) / (1024U * 1024U));
        }
    }
    return 0;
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
    if (!out || max_entries == 0 || !gt86_storage_is_ready()) {
        return 0;
    }
    DIR *dir = opendir(gt86_storage_dir());
    if (!dir) {
        return 0;
    }
    uint32_t count = 0;
    struct dirent *ent;
    char full[128];
    while ((ent = readdir(dir)) != NULL && count < max_entries) {
        if (!sd_is_safe_csv(ent->d_name)) continue;
        snprintf(out[count].name, sizeof(out[count].name), "%.47s", ent->d_name);
        snprintf(full, sizeof(full), "%.32s/%.47s", gt86_storage_dir(), ent->d_name);
        struct stat st = {0};
        out[count].size_bytes = (stat(full, &st) == 0 && st.st_size > 0) ? (uint32_t)st.st_size : 0;
        count++;
    }
    closedir(dir);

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
    if (!sd_is_safe_csv(filename) || !gt86_storage_is_ready()) {
        return false;
    }
    char full[128];
    snprintf(full, sizeof(full), "%.32s/%.47s", gt86_storage_dir(), filename);
    return (unlink(full) == 0);
}
