/**
 * @file gt86_wifi_web.c
 * @brief On-Demand Wi-Fi AP/APSTA + Mobile Web UI for WOT CSV Logs & STA Wi-Fi Config
 *
 * Stays completely OFF during normal driving (0 mW radio draw).
 * Activated only when user taps "Wi-Fi LOGS" on Tile (1,1).
 * - If STA credentials are saved in NVS ("gt86_wot"), runs WIFI_MODE_APSTA to join the
 *   user's router/hotspot and obtain a DHCP IP (displayed on Tile 1,1) while keeping
 *   GT86_LOGGER AP (192.168.4.1) available as fallback.
 * - Automatically syncs ESP32 clock from the connected phone/PC browser on page load.
 */

#include "gt86_wot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "nvs.h"

static const char *TAG = "GT86_WIFI";

#define GT86_WIFI_SSID      "GT86_LOGGER"
#define GT86_WIFI_PASS      "86868686"
#define GT86_WIFI_CHANNEL   6
#define GT86_WIFI_MAX_CONN  2

#define WIFI_NVS_NS         "gt86_wot"
#define WIFI_NVS_KEY_SSID   "sta_ssid"
#define WIFI_NVS_KEY_PASS   "sta_pass"

static SemaphoreHandle_t          s_wifi_mutex           = NULL;
static SemaphoreHandle_t          s_wifi_lifecycle_mutex = NULL;
static bool                       s_netif_inited  = false;
static bool                       s_wifi_inited   = false;
static esp_netif_t               *s_ap_netif      = NULL;
static esp_netif_t               *s_sta_netif     = NULL;
static esp_event_handler_instance_t s_ip_ev_inst     = NULL;
static esp_event_handler_instance_t s_wifi_ev_inst   = NULL;
static esp_event_handler_instance_t s_sta_start_inst = NULL;
static esp_event_handler_instance_t s_ap_conn_inst   = NULL;
static esp_event_handler_instance_t s_ap_disc_inst   = NULL;
static httpd_handle_t             s_httpd         = NULL;
static volatile bool              s_running       = false;
static volatile int32_t           s_ap_sta_count  = 0;
static char                       s_sta_ssid[33]  = {0};
static char                       s_sta_pass[65]  = {0};
static char                       s_sta_ip[20]    = {0};
static char                       s_last_err[40]  = {0};
static bool                       s_sta_connected = false;
static uint8_t                    s_sta_retries   = 0;
static uint8_t                    s_auto_off_mode = 0; /* 0=OFF, 1=60s, 2=300s */
static int64_t                    s_last_active_ms = 0;

static void json_escape_str(const char *src, char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) return;
    size_t o = 0;
    for (size_t i = 0; src && src[i] && o + 2 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c < 0x20U) continue;
        if (c == '"' || c == '\\') {
            dst[o++] = '\\';
        }
        dst[o++] = (char)c;
    }
    dst[o] = '\0';
}

static void load_sta_creds(char *ssid_out, size_t ssid_sz, char *pass_out, size_t pass_sz)
{
    if (ssid_out && ssid_sz > 0) ssid_out[0] = '\0';
    if (pass_out && pass_sz > 0) pass_out[0] = '\0';
    nvs_handle_t h;
    if (nvs_open(WIFI_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t sl = ssid_sz;
        size_t pl = pass_sz;
        if (ssid_out && ssid_sz > 0) (void)nvs_get_str(h, WIFI_NVS_KEY_SSID, ssid_out, &sl);
        if (pass_out && pass_sz > 0) (void)nvs_get_str(h, WIFI_NVS_KEY_PASS, pass_out, &pl);
        nvs_close(h);
    }
}

void gt86_wifi_web_init(void)
{
    if (!s_wifi_mutex) {
        s_wifi_mutex = xSemaphoreCreateMutex();
    }
    if (!s_wifi_lifecycle_mutex) {
        s_wifi_lifecycle_mutex = xSemaphoreCreateMutex();
    }
}

static void save_sta_creds_nvs(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    if (nvs_open(WIFI_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        (void)nvs_set_str(h, WIFI_NVS_KEY_SSID, ssid ? ssid : "");
        (void)nvs_set_str(h, WIFI_NVS_KEY_PASS, pass ? pass : "");
        (void)nvs_commit(h);
        nvs_close(h);
    }
}

static void wifi_teardown_driver_and_netifs(bool stop_wifi)
{
    if (stop_wifi) {
        (void)esp_wifi_stop();
    }
    if (s_wifi_inited) {
        (void)esp_wifi_deinit();
        s_wifi_inited = false;
    }
    if (s_ap_netif) {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
    if (s_sta_netif) {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        __atomic_add_fetch(&s_ap_sta_count, 1, __ATOMIC_ACQ_REL);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        int32_t cur = __atomic_sub_fetch(&s_ap_sta_count, 1, __ATOMIC_ACQ_REL);
        if (cur < 0) __atomic_store_n(&s_ap_sta_count, 0, __ATOMIC_RELEASE);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        bool do_conn = false;
        if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            do_conn = (__atomic_load_n(&s_running, __ATOMIC_ACQUIRE) && s_sta_ssid[0] != '\0');
            xSemaphoreGive(s_wifi_mutex);
        }
        if (do_conn) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        bool retry = false;
        if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_sta_connected = false;
            s_sta_ip[0] = '\0';
            if (__atomic_load_n(&s_running, __ATOMIC_ACQUIRE) && s_sta_ssid[0] != '\0' && s_sta_retries < 5) {
                s_sta_retries++;
                retry = true;
            }
            xSemaphoreGive(s_wifi_mutex);
        }
        if (retry) {
            esp_wifi_connect();
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        char ip_tmp[20];
        char ssid_tmp[33] = {0};
        snprintf(ip_tmp, sizeof(ip_tmp), IPSTR, IP2STR(&ev->ip_info.ip));
        if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            memcpy(s_sta_ip, ip_tmp, sizeof(s_sta_ip));
            memcpy(ssid_tmp, s_sta_ssid, sizeof(ssid_tmp));
            s_sta_connected = true;
            s_sta_retries = 0;
            xSemaphoreGive(s_wifi_mutex);
        }
        ESP_LOGI(TAG, "STA connected to '%s' -> http://%s", ssid_tmp, ip_tmp);
    }
}

static bool is_safe_csv_name(const char *name)
{
    if (!name || name[0] == '\0' || strlen(name) > 60) return false;
    for (const char *p = name; *p; p++) {
        char c = *p;
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    if (strstr(name, "..") != NULL) return false;
    size_t len = strlen(name);
    return (len > 4 && strcasecmp(name + len - 4, ".csv") == 0);
}

static bool extract_query_param(httpd_req_t *req, const char *key, char *out, size_t out_sz)
{
    size_t qlen = httpd_req_get_url_query_len(req);
    if (qlen == 0 || qlen > 128) return false;
    char qbuf[132];
    if (httpd_req_get_url_query_str(req, qbuf, sizeof(qbuf)) != ESP_OK) return false;
    return (httpd_query_key_value(qbuf, key, out, out_sz) == ESP_OK);
}

/* Minimal JSON string field extractor (handles simple flat JSON strings) */
static bool extract_json_str(const char *json, const char *key, char *out, size_t out_sz)
{
    char pat[40];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < out_sz) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

static const char INDEX_HTML[] =
"<!DOCTYPE html><html lang='ko'><head><meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>GT86 WOT Logs</title><style>"
"*{box-sizing:border-box}"
"body{margin:0;padding:16px;background:#090c11;color:#e8eef5;font-family:-apple-system,sans-serif;max-width:640px;margin:0 auto}"
".top{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:10px}"
"h1{margin:0;font-size:19px;color:#00d4ff}"
".meta{font-size:12px;color:#8e97a4;margin-bottom:14px;display:flex;gap:8px;flex-wrap:wrap}"
".badge{padding:4px 9px;border-radius:4px;background:#141a24;border:1px solid #283344;color:#cbd5e1}"
".ok{color:#00e676;border-color:#00e676}"
".sec{background:#10151e;border:1px solid #242e3d;border-radius:8px;padding:12px;margin-bottom:14px}"
".sec h2{margin:0 0 10px;font-size:14px;color:#94a3b8;display:flex;justify-content:space-between;align-items:center}"
".card{background:#0c1017;border:1px solid #222c3a;border-radius:6px;padding:10px 12px;margin-bottom:8px;"
"display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap}"
".fn{font-family:monospace;font-size:13px;color:#fff;word-break:break-all}"
".sz{font-size:11px;color:#8e97a4;margin-top:2px}"
".btns{display:flex;gap:8px;flex-wrap:wrap}"
"a.btn,button.btn{padding:6px 11px;border-radius:5px;font-size:12px;font-weight:600;text-decoration:none;cursor:pointer;border:1px solid}"
".dl{background:#092a38;border-color:#00d4ff;color:#00d4ff}"
".del{background:#2a0b12;border-color:#ff2244;color:#ff4466}"
".save{background:#082b1c;border-color:#00e676;color:#00e676}"
".ren{background:#231b08;border-color:#ffb800;color:#ffb800}"
".cls{background:#161c26;border-color:#3b4659;color:#cbd5e1}"
".row{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:10px}"
"input{flex:1;min-width:120px;padding:9px 10px;border-radius:5px;border:1px solid #2d384a;background:#090c11;color:#fff;font-size:13px}"
".empty{text-align:center;padding:24px;color:#64748b;font-size:13px}"
".msg{font-size:12px;color:#00e676;margin-top:8px;min-height:16px}"
".mbg{position:fixed;inset:0;background:rgba(0,0,0,.75);display:none;align-items:center;justify-content:center;padding:16px;z-index:99}"
".mbg.open{display:flex}"
".mbox{width:100%;max-width:420px;background:#10151e;border:1px solid #2e3b4e;border-radius:10px;padding:16px}"
".mhdr{display:flex;justify-content:space-between;align-items:center;margin-bottom:10px}"
".mhdr h2{margin:0;font-size:15px;color:#fff}"
".mst{font-size:12px;color:#00d4ff;margin-bottom:10px}"
"</style></head><body>"
"<div class='top'><h1>GT86 WOT / Virtual Dyno</h1>"
"<button class='btn dl' onclick='openWifi()'>Wi-Fi 설정</button></div>"
"<div class='meta' id='meta'><span class='badge'>Loading...</span></div>"
"<div class='sec'><h2><span>WOT CSV 로그 파일</span><span id='cnt'>0</span></h2><div id='list'></div></div>"
"<div class='mbg' id='wmodal' onclick=\"if(event.target===this)closeWifi()\">"
"<div class='mbox'><div class='mhdr'><h2>Wi-Fi 설정 (기존 AP/핫스팟)</h2>"
"<button class='btn cls' onclick='closeWifi()'>닫기</button></div>"
"<div class='mst' id='sta-st'>미연결</div>"
"<div class='row'><input id='ssid' placeholder='Wi-Fi 이름 (SSID)'><input id='pass' type='password' placeholder='비밀번호'></div>"
"<div class='btns'><button class='btn save' onclick='saveWifi()'>저장 및 연결</button>"
"<button class='btn del' onclick='clearWifi()'>연결 해제(AP만 사용)</button></div>"
"<div class='msg' id='wmsg'></div></div></div>"
"<script>"
"function openWifi(){document.getElementById('wmodal').classList.add('open');}"
"function closeWifi(){document.getElementById('wmodal').classList.remove('open');}"
"async function syncTime(){"
" const e=Math.floor(Date.now()/1000),tz=-new Date().getTimezoneOffset();"
" try{await fetch('/api/time',{method:'POST',headers:{'Content-Type':'application/json'},"
" body:JSON.stringify({epoch:e,tz:tz})});}catch(x){}"
"}"
"async function load(){"
" const r=await fetch('/api/files');const d=await r.json();"
" document.getElementById('meta').innerHTML="
"  `<span class='badge'>${d.storage} (${d.free_mb} MB)</span>`"
"  +`<span class='badge ${d.synced?'ok':''}'>Clock: ${d.synced?'Synced':'Offline'}</span>`"
"  +`<span class='badge ${d.sta_ip?'ok':''}'>${d.sta_ip?'STA: '+d.sta_ip:'AP: 192.168.4.1'}</span>`;"
" document.getElementById('cnt').textContent=d.files.length+' files';"
" if(d.sta_ssid)document.getElementById('ssid').value=d.sta_ssid;"
" document.getElementById('sta-st').textContent=d.sta_ip?('연결됨: http://'+d.sta_ip):'미연결 (AP: 192.168.4.1)';"
" if(d.sta_ip){document.getElementById('wmsg').textContent='연결 완료: http://'+d.sta_ip;}"
" const el=document.getElementById('list');"
" if(!d.files.length){el.innerHTML=\"<div class='empty'>저장된 WOT CSV 로그가 없습니다.</div>\";return !!d.sta_ip;}"
" d.files.sort((a,b)=>b.name.localeCompare(a.name));"
" el.innerHTML=d.files.map(f=>`<div class='card'><div><div class='fn'>${f.name}</div>`"
"  +`<div class='sz'>${(f.size/1024).toFixed(1)} KB</div></div>`"
"  +`<div class='btns'><a class='btn dl' href='/download?f=${encodeURIComponent(f.name)}'>Download</a>`"
"  +`<button class='btn ren' onclick=\"renFile('${f.name}')\">Rename</button>`"
"  +`<button class='btn del' onclick=\"delFile('${f.name}')\">Delete</button></div></div>`).join('');"
" return !!d.sta_ip;"
"}"
"async function renFile(oldName){"
" const nn=prompt('새 파일명 입력 (.csv 자동 추가, 영문/숫자/_/-)',oldName.replace(/\\.csv$/i,''));"
" if(!nn||!nn.trim())return;"
" const r=await fetch('/api/rename',{method:'POST',headers:{'Content-Type':'application/json'},"
"  body:JSON.stringify({old:oldName,new:nn.trim()})});"
" if(!r.ok){alert('이름 변경 실패 (영문/숫자/_/- 만 허용, 중복 불가)');return;}"
" load();"
"}"
"async function delFile(n){if(!confirm(n+' 삭제할까요?'))return;"
" await fetch('/api/files?f='+encodeURIComponent(n),{method:'DELETE'});load();}"
"async function saveWifi(){"
" const ssid=document.getElementById('ssid').value.trim(),pass=document.getElementById('pass').value;"
" if(!ssid){alert('SSID를 입력하세요');return;}"
" document.getElementById('wmsg').textContent='연결 시도 중...';"
" await fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid,pass})});"
" for(let i=0;i<6;i++){await new Promise(r=>setTimeout(r,2000));try{if(await load())return;}catch(x){}}"
"}"
"async function clearWifi(){"
" await fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid:'',pass:''})});"
" document.getElementById('ssid').value='';document.getElementById('pass').value='';"
" document.getElementById('wmsg').textContent='STA 설정이 초기화되었습니다.';load();"
"}"
"syncTime().then(load);"
"</script></body></html>";

static esp_err_t handle_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_api_files_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    char ssid_raw[33] = {0};
    char ssid_esc[68] = {0};
    char ip_copy[20]  = {0};
    if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        memcpy(ssid_raw, s_sta_ssid, sizeof(ssid_raw));
        if (s_sta_connected) {
            memcpy(ip_copy, s_sta_ip, sizeof(ip_copy));
        }
        xSemaphoreGive(s_wifi_mutex);
    }
    json_escape_str(ssid_raw, ssid_esc, sizeof(ssid_esc));

    char hdr[260];
    snprintf(hdr, sizeof(hdr),
             "{\"storage\":\"%s\",\"free_mb\":%lu,\"synced\":%s,\"sta_ssid\":\"%s\",\"sta_ip\":\"%s\",\"files\":[",
             gt86_storage_is_sd() ? "MicroSD" : "Internal Flash",
             (unsigned long)gt86_storage_free_mb(),
             gt86_wot_is_time_synced() ? "true" : "false",
             ssid_esc,
             ip_copy);
    httpd_resp_sendstr_chunk(req, hdr);

    DIR *dir = opendir(gt86_storage_dir());
    bool first = true;
    if (dir) {
        struct dirent *ent;
        char full[128];
        char item[160];
        while ((ent = readdir(dir)) != NULL) {
            if (!is_safe_csv_name(ent->d_name)) continue;
            snprintf(full, sizeof(full), "%.32s/%.60s", gt86_storage_dir(), ent->d_name);
            struct stat st = {0};
            long fsz = (stat(full, &st) == 0) ? (long)st.st_size : 0;
            snprintf(item, sizeof(item), "%s{\"name\":\"%.60s\",\"size\":%ld}",
                     first ? "" : ",", ent->d_name, fsz);
            httpd_resp_sendstr_chunk(req, item);
            first = false;
        }
        closedir(dir);
    }

    httpd_resp_sendstr_chunk(req, "]}");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t handle_api_files_delete(httpd_req_t *req)
{
    char fname[64] = {0};
    if (!extract_query_param(req, "f", fname, sizeof(fname)) || !is_safe_csv_name(fname)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid filename");
    }
    char path[128];
    snprintf(path, sizeof(path), "%.32s/%.60s", gt86_storage_dir(), fname);
    if (unlink(path) == 0) {
        ESP_LOGI(TAG, "Deleted WOT log via Web UI: %s", path);
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File not found");
}

static esp_err_t handle_download(httpd_req_t *req)
{
    char fname[64] = {0};
    if (!extract_query_param(req, "f", fname, sizeof(fname)) || !is_safe_csv_name(fname)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid filename");
    }
    char path[128];
    snprintf(path, sizeof(path), "%.32s/%.60s", gt86_storage_dir(), fname);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File not found");
    }

    char disp[96];
    snprintf(disp, sizeof(disp), "attachment; filename=\"%.60s\"", fname);
    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Content-Disposition", disp);

    char *buf = (char *)malloc(2048);
    if (!buf) {
        fclose(fp);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OOM");
    }
    size_t n;
    while ((n = fread(buf, 1, 2048, fp)) > 0) {
        if (httpd_resp_send_chunk(req, buf, (ssize_t)n) != ESP_OK) {
            break;
        }
    }
    free(buf);
    fclose(fp);
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t handle_api_rename(httpd_req_t *req)
{
    char body[192] = {0};
    int len = req->content_len;
    if (len <= 0 || len >= (int)sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid body");
    }
    int r = httpd_req_recv(req, body, len);
    if (r <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Read error");
    }
    body[r] = '\0';

    char old_name[64] = {0};
    char new_name[64] = {0};
    if (!extract_json_str(body, "old", old_name, sizeof(old_name)) ||
        !extract_json_str(body, "new", new_name, sizeof(new_name))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing old/new");
    }

    /* Auto-append .csv if omitted */
    size_t nlen = strlen(new_name);
    if (nlen > 0 && (nlen <= 4 || strcasecmp(new_name + nlen - 4, ".csv") != 0)) {
        if (nlen + 4 < sizeof(new_name)) {
            strcat(new_name, ".csv");
            nlen += 4;
        }
    }

    size_t max_len = gt86_storage_is_sd() ? 47U : 28U;
    if (!is_safe_csv_name(old_name) || !is_safe_csv_name(new_name) || strlen(new_name) > max_len) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid filename");
    }
    if (strcmp(old_name, new_name) == 0) {
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }

    char old_path[128], new_path[128];
    snprintf(old_path, sizeof(old_path), "%.32s/%.60s", gt86_storage_dir(), old_name);
    snprintf(new_path, sizeof(new_path), "%.32s/%.60s", gt86_storage_dir(), new_name);

    struct stat st = {0};
    if (stat(new_path, &st) == 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Target already exists");
    }
    if (rename(old_path, new_path) != 0) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Rename failed");
    }

    ESP_LOGI(TAG, "Renamed WOT CSV: %s -> %s", old_name, new_name);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_api_time(httpd_req_t *req)
{
    char body[96] = {0};
    int len = req->content_len;
    if (len <= 0 || len >= (int)sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid body");
    }
    int r = httpd_req_recv(req, body, len);
    if (r <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Read error");
    }
    body[r] = '\0';

    long long epoch = 0;
    int tz = 540;
    const char *pe = strstr(body, "\"epoch\"");
    if (pe) {
        const char *c = strchr(pe, ':');
        if (c) epoch = atoll(c + 1);
    }
    const char *pt = strstr(body, "\"tz\"");
    if (pt) {
        const char *c = strchr(pt, ':');
        if (c) tz = atoi(c + 1);
    }

    if (epoch > 1700000000LL) {
        gt86_wot_set_time_synced((int64_t)epoch, tz);
    }

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_api_wifi(httpd_req_t *req)
{
    char body[160] = {0};
    int len = req->content_len;
    if (len <= 0 || len >= (int)sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid body");
    }
    int r = httpd_req_recv(req, body, len);
    if (r <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Read error");
    }
    body[r] = '\0';

    char ssid[33] = {0};
    char pass[65] = {0};
    extract_json_str(body, "ssid", ssid, sizeof(ssid));
    extract_json_str(body, "pass", pass, sizeof(pass));

    /* Persist NVS OUTSIDE s_wifi_mutex to prevent priority inversion with 50Hz telemetry */
    save_sta_creds_nvs(ssid, pass);
    if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        snprintf(s_sta_ssid, sizeof(s_sta_ssid), "%s", ssid);
        snprintf(s_sta_pass, sizeof(s_sta_pass), "%s", pass);
        s_sta_connected = false;
        s_sta_ip[0] = '\0';
        s_last_err[0] = '\0';
        s_sta_retries = 0;
        xSemaphoreGive(s_wifi_mutex);
    }

    /* Send HTTP response BEFORE switching/scanning radio so SoftAP client reliably receives it */
    httpd_resp_set_type(req, "application/json");
    esp_err_t resp_err = httpd_resp_sendstr(req, "{\"ok\":true}");

    if (ssid[0] != '\0') {
        wifi_config_t sta_cfg = {0};
        memcpy(sta_cfg.sta.ssid, ssid, sizeof(sta_cfg.sta.ssid) - 1);
        memcpy(sta_cfg.sta.password, pass, sizeof(sta_cfg.sta.password) - 1);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
        esp_wifi_disconnect();
        esp_wifi_connect();
        ESP_LOGI(TAG, "STA connecting to saved SSID '%s'...", ssid);
    } else {
        esp_wifi_disconnect();
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(WIFI_MODE_AP));
        ESP_LOGI(TAG, "STA cleared; AP-only mode active");
    }

    return resp_err;
}

esp_err_t gt86_wifi_web_start(void)
{
    gt86_wifi_web_init();
    if (!s_wifi_mutex || !s_wifi_lifecycle_mutex) {
        return ESP_ERR_NO_MEM;
    }

    if (xSemaphoreTake(s_wifi_lifecycle_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    if (__atomic_load_n(&s_running, __ATOMIC_ACQUIRE)) {
        xSemaphoreGive(s_wifi_lifecycle_mutex);
        return ESP_OK;
    }

    /* Read STA credentials from NVS outside s_wifi_mutex (inside s_wifi_lifecycle_mutex)
     * so 50 Hz gt86_wifi_web_get_ip() readers never block on NVS flash I/O */
    char ssid_local[33] = {0};
    char pass_local[65] = {0};
    load_sta_creds(ssid_local, sizeof(ssid_local), pass_local, sizeof(pass_local));

    if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        memcpy(s_sta_ssid, ssid_local, sizeof(s_sta_ssid));
        memcpy(s_sta_pass, pass_local, sizeof(s_sta_pass));
        s_sta_connected = false;
        s_sta_ip[0] = '\0';
        s_last_err[0] = '\0';
        s_sta_retries = 0;
        xSemaphoreGive(s_wifi_mutex);
    }

    if (!s_netif_inited) {
        esp_err_t err = esp_netif_init();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            xSemaphoreGive(s_wifi_lifecycle_mutex);
            return err;
        }
        err = esp_event_loop_create_default();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            xSemaphoreGive(s_wifi_lifecycle_mutex);
            return err;
        }
        esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED,
                                            &wifi_event_handler, NULL, &s_ap_conn_inst);
        esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED,
                                            &wifi_event_handler, NULL, &s_ap_disc_inst);
        esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_START,
                                            &wifi_event_handler, NULL, &s_sta_start_inst);
        esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                            &wifi_event_handler, NULL, &s_wifi_ev_inst);
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                            &wifi_event_handler, NULL, &s_ip_ev_inst);
        s_netif_inited = true;
    }

    if (!s_ap_netif)  s_ap_netif  = esp_netif_create_default_wifi_ap();
    if (!s_sta_netif) s_sta_netif = esp_netif_create_default_wifi_sta();

    if (!s_wifi_inited) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        cfg.static_rx_buf_num  = 4;
        cfg.dynamic_rx_buf_num = 8;
        cfg.tx_buf_type        = 0; /* Matches CONFIG_ESP_WIFI_STATIC_TX_BUFFER=y + SPIRAM cache */
        cfg.static_tx_buf_num  = 6;
        cfg.dynamic_tx_buf_num = 0;
        cfg.cache_tx_buf_num   = 16;
        cfg.ampdu_rx_enable    = 0;
        cfg.ampdu_tx_enable    = 0;
        esp_err_t err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
            wifi_teardown_driver_and_netifs(false);
            if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                snprintf(s_last_err, sizeof(s_last_err), "Wi-Fi ERR: %.24s", esp_err_to_name(err));
                xSemaphoreGive(s_wifi_mutex);
            }
            xSemaphoreGive(s_wifi_lifecycle_mutex);
            return err;
        }
        s_wifi_inited = true;
    }

    wifi_config_t ap_cfg = {
        .ap = {
            .ssid            = GT86_WIFI_SSID,
            .ssid_len        = (uint8_t)strlen(GT86_WIFI_SSID),
            .channel         = GT86_WIFI_CHANNEL,
            .password        = GT86_WIFI_PASS,
            .max_connection  = GT86_WIFI_MAX_CONN,
            .authmode        = WIFI_AUTH_WPA2_PSK,
        },
    };

    bool has_sta = (ssid_local[0] != '\0');
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(has_sta ? WIFI_MODE_APSTA : WIFI_MODE_AP));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));

    if (has_sta) {
        wifi_config_t sta_cfg = {0};
        memcpy(sta_cfg.sta.ssid, ssid_local, sizeof(sta_cfg.sta.ssid) - 1);
        memcpy(sta_cfg.sta.password, pass_local, sizeof(sta_cfg.sta.password) - 1);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    }

    __atomic_store_n(&s_ap_sta_count, 0, __ATOMIC_RELEASE);
    if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        __atomic_store_n(&s_running, true, __ATOMIC_RELEASE);
        s_last_active_ms = esp_timer_get_time() / 1000LL;
        xSemaphoreGive(s_wifi_mutex);
    }

    esp_err_t err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(err));
        if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            __atomic_store_n(&s_running, false, __ATOMIC_RELEASE);
            snprintf(s_last_err, sizeof(s_last_err), "Wi-Fi ERR: %.24s", esp_err_to_name(err));
            xSemaphoreGive(s_wifi_mutex);
        }
        wifi_teardown_driver_and_netifs(false);
        xSemaphoreGive(s_wifi_lifecycle_mutex);
        return err;
    }

    /* Cap Wi-Fi TX power to ~13 dBm (52 * 0.25 dBm) for lower cabin thermal load */
    (void)esp_wifi_set_max_tx_power(52);

    httpd_config_t hcfg = HTTPD_DEFAULT_CONFIG();
    hcfg.stack_size = 6144;
    hcfg.core_id    = 0; /* Keep HTTP server on Core 0 so Core 1 LVGL is never preempted */
    hcfg.max_uri_handlers = 10;
    hcfg.lru_purge_enable = true;

    err = httpd_start(&s_httpd, &hcfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            __atomic_store_n(&s_running, false, __ATOMIC_RELEASE);
            snprintf(s_last_err, sizeof(s_last_err), "Wi-Fi ERR: %.24s", esp_err_to_name(err));
            xSemaphoreGive(s_wifi_mutex);
        }
        wifi_teardown_driver_and_netifs(true);
        xSemaphoreGive(s_wifi_lifecycle_mutex);
        return err;
    }

    const httpd_uri_t uris[] = {
        { .uri = "/",          .method = HTTP_GET,    .handler = handle_index },
        { .uri = "/api/files", .method = HTTP_GET,    .handler = handle_api_files_get },
        { .uri = "/api/files", .method = HTTP_DELETE, .handler = handle_api_files_delete },
        { .uri = "/download",  .method = HTTP_GET,    .handler = handle_download },
        { .uri = "/api/rename",.method = HTTP_POST,   .handler = handle_api_rename },
        { .uri = "/api/time",  .method = HTTP_POST,   .handler = handle_api_time },
        { .uri = "/api/wifi",  .method = HTTP_POST,   .handler = handle_api_wifi },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_httpd, &uris[i]);
    }

    ESP_LOGI(TAG, "Wi-Fi Web UI started: AP=%s (192.168.4.1)%s%s",
             GT86_WIFI_SSID, has_sta ? " + STA=" : "", has_sta ? ssid_local : "");
    xSemaphoreGive(s_wifi_lifecycle_mutex);
    return ESP_OK;
}

void gt86_wifi_web_stop(void)
{
    if (!s_wifi_mutex || !s_wifi_lifecycle_mutex) return;
    if (xSemaphoreTake(s_wifi_lifecycle_mutex, portMAX_DELAY) != pdTRUE) {
        return;
    }
    if (!__atomic_load_n(&s_running, __ATOMIC_ACQUIRE)) {
        xSemaphoreGive(s_wifi_lifecycle_mutex);
        return;
    }
    /* Clear running state unconditionally so teardown proceeds even if s_wifi_mutex times out */
    __atomic_store_n(&s_running, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_ap_sta_count, 0, __ATOMIC_RELEASE);
    if (xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        s_sta_connected = false;
        s_sta_ip[0] = '\0';
        xSemaphoreGive(s_wifi_mutex);
    }
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    if (s_wifi_inited) {
        (void)esp_wifi_stop();
        (void)esp_wifi_deinit();
        s_wifi_inited = false;
    }
    /* Properly destroy default Wi-Fi netifs paired with esp_wifi_deinit() to reclaim ~35-45 KB DRAM */
    if (s_ap_netif) {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
    if (s_sta_netif) {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
    xSemaphoreGive(s_wifi_lifecycle_mutex);
    ESP_LOGI(TAG, "Wi-Fi Web UI stopped & deinitialized (DRAM reclaimed, radio OFF)");
}

bool gt86_wifi_web_is_running(void)
{
    return __atomic_load_n(&s_running, __ATOMIC_ACQUIRE);
}

bool gt86_wifi_web_toggle(void)
{
    if (gt86_wifi_web_is_running()) {
        gt86_wifi_web_stop();
        return false;
    }
    return (gt86_wifi_web_start() == ESP_OK);
}

void gt86_wifi_web_get_ip(char *out, size_t out_sz)
{
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    bool running = __atomic_load_n(&s_running, __ATOMIC_ACQUIRE);
    if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (running && s_sta_connected && s_sta_ip[0] != '\0') {
            snprintf(out, out_sz, "STA: %s", s_sta_ip);
        } else if (running) {
            snprintf(out, out_sz, "AP: GT86_LOGGER / 192.168.4.1");
        } else if (s_last_err[0] != '\0') {
            snprintf(out, out_sz, "%s", s_last_err);
        }
        xSemaphoreGive(s_wifi_mutex);
    }
}

void gt86_wifi_web_set_auto_off_mode(uint8_t mode)
{
    if (mode > 2U) mode = 0U;
    __atomic_store_n(&s_auto_off_mode, mode, __ATOMIC_RELEASE);
}

void gt86_wifi_web_tick(void)
{
    uint8_t mode = __atomic_load_n(&s_auto_off_mode, __ATOMIC_ACQUIRE);
    if (mode == 0U || !__atomic_load_n(&s_running, __ATOMIC_ACQUIRE)) {
        return;
    }

    int64_t now_ms = esp_timer_get_time() / 1000LL;
    bool connected = (__atomic_load_n(&s_ap_sta_count, __ATOMIC_ACQUIRE) > 0);
    bool should_stop = false;
    int64_t timeout_ms = (mode == 1U) ? 60000LL : 300000LL;

    if (s_wifi_mutex && xSemaphoreTake(s_wifi_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (s_sta_connected) connected = true;
        if (connected) {
            s_last_active_ms = now_ms;
        } else if (__atomic_load_n(&s_running, __ATOMIC_ACQUIRE) &&
                   s_last_active_ms > 0 && (now_ms - s_last_active_ms) >= timeout_ms) {
            should_stop = true;
        }
        xSemaphoreGive(s_wifi_mutex);
    }

    if (should_stop) {
        ESP_LOGI(TAG, "Wi-Fi auto-off triggered (no connection for %lld s)",
                 (long long)(timeout_ms / 1000LL));
        gt86_wot_request_wifi_stop();
    }
}
