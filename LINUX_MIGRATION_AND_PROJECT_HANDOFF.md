# Toyota 86 (ZN6) / GR86 (ZN8) ESP32-S3 4.3" 로거 — 프로젝트 인수인계 및 Linux 마이그레이션 가이드

- **작성일:** 2026-12-15
- **프로젝트 루트 (Windows):** `c:\Users\Jingeun-Cho\Desktop\86\project\86_logger`
- **메인 펌웨어 디렉토리:** `esp32_gt86_logger43/`
- **타겟 보드:** Waveshare **ESP32-S3-Touch-LCD-4.3B** (`800×480` RGB565, 16MB Flash, 8MB Octal PSRAM, 온보드 TJA1051 CAN, GT911 정전식 터치, CH422G I/O 확장기, MicroSD 슬롯)
- **타겟 차량:** Toyota 86 ZN6 (ECU ROM `ZA1JA02E` / 튜닝맵 `sp2_v2.3.6T.bin` 분석 반영) + GR86 ZN8 듀얼 프로파일 지원
- **펌웨어 스택:** ESP-IDF `v5.5.6` / LVGL `9.6.0~1` / NimBLE BLE / LwIP + `esp_http_server` / FatFs(MicroSD) + SPIFFS

---

## 1. 하드웨어 핀맵 및 시스템 리소스 구조

### 1.1 Waveshare ESP32-S3-Touch-LCD-4.3B 핵심 핀맵
| 주변장치 | 인터페이스 | 핀 / 설정 | 비고 |
|---|---|---|---|
| **RGB LCD (ST7262)** | 16-bit RGB565 | 800×480 @ 14 MHz PCLK | 단일 PSRAM FB + Bounce Buffer(`800×10`), Core 1 초기화 |
| **터치 (GT911) & 확장기 (CH422G)** | I2C (`driver/i2c_master.h`) | 공유 I2C 버스 (`s_i2c_mutex`) | 백라이트 제어, 터치 리셋, SD CS(`EXIO4`) 제어 |
| **온보드 CAN (TJA1051)** | TWAI 500 kbps | **TX = GPIO 15, RX = GPIO 16** | `CONFIG_GT86_CAN_TX_GPIO=15`, `RX=16` |
| **MicroSD 카드 슬롯** | SPI2 (FSPI) | **MOSI=11, CLK=12, MISO=13, CS=CH422G EXIO4** | 16 GB FAT32 장착 (`/sdcard/wot`), 미장착 시 `/storage` 폴백 |
| **USB-Serial/JTAG** | 내장 USB PHY | Windows: `COM7` / Linux: `/dev/ttyACM0` | 플래싱(460800), 로그/시뮬레이터/ELM327(115200) |
| **BLE / Wi-Fi** | 2.4 GHz 공존 | NimBLE (상시/설정 가능) + Wi-Fi (On-Demand) | Wi-Fi OFF 시 드라이버 완전 `deinit`으로 DRAM 회수 |

### 1.2 Flash 파티션 테이블 (`esp32_gt86_logger43/partitions.csv`, 16 MB)
| Name | Type | SubType | Offset | Size | 용도 |
|---|---|---|---|---|---|
| `nvs` | data | nvs | `0x9000` | `24 KB` (`0x6000`) | 설정, 트립 A/B, WOT 시퀀스, Wi-Fi STA 자격증명 |
| `otadata` | data | ota | `0xF000` | `8 KB` (`0x2000`) | OTA 부팅 슬롯 선택 |
| `phy_init` | data | phy | `0x11000` | `4 KB` (`0x1000`) | RF 캘리브레이션 |
| `ota_0` | app | ota_0 | `0x20000` | `6 MB` | 메인 펌웨어 슬롯 A (현재 바이너리 ~2.29 MB) |
| `ota_1` | app | ota_1 | `0x620000` | `6 MB` | OTA 업데이트 슬롯 B |
| `storage` | data | spiffs | `0xC20000` | `3.875 MB` (`0x3E0000`) | DTC 한글/영문 사전, 팬 프로브/DTC 이력, SD 미장착 시 WOT 폴백 |

### 1.3 듀얼 코어 태스크 및 메모리 배치 원칙
- **Core 1 (UI 전용):** `gt86_lvgl` 태스크 (LVGL 9.6 렌더링 + GT911 터치 입력). **절대 블로킹 I/O(SD, NVS, Wi-Fi init)를 직접 수행하지 않음.**
- **Core 0 (통신/로깅/시스템):**
  - `gt86_can_rx` (prio 9): TWAI 500kbps 수신, OBD/SSM 응답 파싱.
  - `gt86_telem` (prio 6, 50 Hz): 텔레메트리 통합, 허브 갱신, BLE/ELM327 스냅샷, 10초 주기 `RES_MON` & `MCU_TEMP` 출력.
  - `wot_saver` (prio 3, 8192 B Internal DRAM 스택): SD CSV 저장, SD 리마운트, 로그 목록/삭제, Wi-Fi ON/OFF 토글/자동끄기 전담.
  - `gt86_usb_can` (prio 3): USB-Serial/JTAG PC CAN 인젝터, 진단 명령어 및 USB ELM327 에뮬레이터.
  - LwIP `tcpip_thread` & `httpd` (Core 0 고정).
- **[CRITICAL 설계 제약 — 절대 변경 금지]:**
  - `gt86_lvgl` 및 `wot_saver` 태스크의 스택은 **반드시 Internal DRAM에 유지**해야 합니다 (`xTaskCreatePinnedToCore` 사용). ESP-IDF v5.5.6에서 `nvs_commit()` / SPIFFS 쓰기 시 Flash Cache가 비활성화되므로, PSRAM 스택 태스크가 NVS/SPIFFS를 호출하면 `assert(esp_task_stack_is_sane_cache_disabled())` 패닉이 발생합니다.

---

## 2. 지금까지 완료된 전체 작업 내역

### 2.1 Display & LVGL 9.6 UI (`components/gt86_display/`)
- **LVGL 9.6 포팅 및 드라이버 (`gt86_display.c`, `gt86_display.h`)**:
  - RGB 패널 `bounce_buffer_size_px = 800 * 10`, LVGL 단일 부분 드로우 버퍼(`buf1` PSRAM 배치)로 Internal DRAM 확보.
  - `driver/i2c_master.h` 신규 드라이버 전환, 주간/야간 백라이트 밝기 NVS 저장 및 소프트웨어 디머 최적화.
  - AE86 아날로그 바늘 계기판 화면 제거 완료 (ESP32-S3 프레임 특성 고려).
- **Tile (0,1) 메인 게이지 화면 (`gt86_defi_ui_43.c`) — 최종 확정 레이아웃**:
  - **좌측 메인 영역 (`240px`) + 중앙 Trip 영역 + 우측 게이지/3×2 영역** 구성.
  - **속도 & 기어**: Regular(400) 커스텀 폰트 (`lv_font_speed_72.c`, `lv_font_gear_56.c`), 기어 영역 우측에 **VDC 모드 (`TRC OFF / TRACK / OFF`, 주황색)** 및 **크루즈 컨트롤 (`Ready / ON`, 초록색)** 분할 배치.
  - **하단 보조 슬롯**: `IAT`(좌 절반) + **주차 브레이크 아이콘(표준 차량 심볼) & 도어 잠금 상태**(우 절반).
  - **Trip 영역**: `RANGE`를 최상단으로 이동하고 `TRIP DIST`(9999.9 표시), `AVG FUEL`, `INST FUEL` 배치. 폰트 `36px`, 단위는 라벨 우측 정렬 소형 표기. **Trip A/B 단일 토글 버튼** (Trip B 선택 시 흰색 테두리/배경색/흰색 텍스트) + `Reset Trip` 버튼.
  - **우측 상단 3×2 그리드**: `IAT / C.AFR / R.AFR` 순서 정리 + **`FLKC` / `FBKC`** 실시간 표시 (외기온도 제거).
  - **우측 하단 4종 수직 바 게이지**: `Water.T`, `Oil.T` (**저온 설정값~75°C 노란 구간 점진적 축소 효과** 적용), `Oil.P`, `Fuel`.
- **Tile (1,1) WOT (Virtual Dyno) 화면 & CSV 로그 매니저**:
  - 실시간 `C.AFR`, `R.AFR`, `MAF (g/s)`, `MAF Voltage`, `FLKC`, `FBKC`, `IAT`, `RPM`, 스로틀 바, 상태 배너 표시.
  - **`LOGS (N)` 버튼**: 부팅 시 사전 생성된 800×480 오버레이(`s_wot_logs_overlay`)로 SD 카드 CSV 목록 조회, 개별 삭제, 용량 표시, `Wi-Fi` ON/OFF 토글 지원.
- **Tile (0,0) 설정 & Tile (0,3) 차량 제어 설정 & Tile (0,2) DTC 진단**:
  - `CAN 대상 차량 모드 (GT86 / GR86)`를 `차량 제어 설정` 타일로 이동 (기본값 `GT86`).
  - 설정 화면 빈 자리에 `데이터 초기화` 및 **`Wi-Fi 자동 끄기 (OFF / 1분 / 5분)`** 설정 추가.
  - 서브 화면에서 설정 화면으로 복귀하는 `뒤로가기` 버튼 추가.
  - **한글 폰트 재생성 완료**: `lv_font_noto_kr_{12,14,18,20}.c` 4종 모두 263 글리프로 재생성 (`차속 연동 잠금/해제` 등 한글 깨짐 완전 해결).

### 2.2 CAN / OBD-II / SSM 고속 폴링 (`components/gt86_can/`)
- **차량 프로파일**: GT86 (ZN6) / GR86 (ZN8) 런타임 전환 지원.
- **실차 CAN 디코딩**: RPM, 속도, 스로틀, 유온/수온, 연료, 배터리, 브레이크압, 조향각, 요레이트, 4륜 휠속도, 슬립률, VDC/TRC 모드, **크루즈 컨트롤(Ready/ON 실차 검증 완료)**, 주차 브레이크.
- **`ZA1JA02E` (`sp2_v2.3.6T.bin`) ROM 기반 SSM 고속 폴링**:
  - OBD-II (`0x10` MAF, `0x0E` 점화시기, `0x34` R.AFR, `0x44` C.AFR, `0x0F` IAT 등) + Subaru SSM `0xA8` 멀티바이트 배치 요청으로 `FLKC`, `FBKC`, `IAM`, `MAF Voltage`, `VVT Intake/Exhaust R/L` 동시 수집.
  - Tile (1,1) 진입 시 **WOT 고속 폴링 모드(20~25 Hz)** 자동 전환.
- **데모 시뮬레이터**: 주행거리/평균연비 오염 방지 (`gt86_trip_fuel_set_demo_freeze`) 적용, 실차 CAN 감지 시 시뮬레이터 자동 정지.

### 2.3 WOT 고속 CSV 로거, MicroSD & Wi-Fi Web UI (`components/gt86_wot/`)
- **MicroSD 스토리지 (`gt86_sd.c`)**:
  - SPI2 + CH422G `EXIO4` CS 드라이버, 16 GB FAT32 (`/sdcard/wot`) 마운트 및 `/storage` SPIFFS 폴백.
  - 16 GB FAT32 `esp_vfs_fat_info()` 전체 클러스터 스캔으로 인한 랙/리부트 방지를 위해 총 용량 캐싱(`s_sd_total_mb`) 적용.
- **WOT CSV 로거 (`gt86_wot_logger.c`)**:
  - **자동 트리거**: `TPS >= 85% && RPM >= 3000 && Speed >= 30 km/h` (중립 공회전 오트리거 방지).
  - **버퍼링**: PSRAM 2초 프리트리거 링버퍼(50행) + 3,000행 더블버퍼(`s_rec_buf` ↔ `s_save_buf`), `TPS < 50%` 하락 시 마지막 WOT 시점 기준 `+3.0s` 테일 기록 후 자동 저장.
  - **CSV 포맷**: OFTv2 / `datazap.me` / Virtual Dyno 호환 3라인 헤더 + **24채널** (`Time[s], Engine Speed, Throttle, MAF Voltage, Engine Load, Knock Corr., Intake Air T(°C), Ignition adv, AFR, ST/LT Fuel Trim, Adv Multiplier, FLKC, Command AFR, MAF, FBKC, Oil Temp, Coolant Temp, Vehicle Speed, Gear, Accel Pedal, VVT Int R/L, VVT Exh R/L`).
  - **파일명**: 브라우저 시계 동기화 전 `WOT_NNN_XG_XXXXrpm.csv`, 동기화 후 `YYMMDD_HHMMSS_WNNN_XG.csv`.
- **On-Demand Wi-Fi Web UI (`gt86_wifi_web.c`)**:
  - **AP 모드**: `GT86_LOGGER` / `86868686` (`http://192.168.4.1`).
  - **STA 모드**: 기존 공유기/핫스팟 SSID/비밀번호를 NVS에 저장해 AP+STA 동시 구동 및 재부팅/재활성화 시 자동 접속.
  - **Web UI 기능**: 모바일 다크모드, CSV 목록/용량 확인, 다운로드(`/download`), **파일명 변경(`POST /api/rename`)**, 삭제(`DELETE /api/files`), 접속 시 브라우저 시간 자동 동기화(`POST /api/time`), 우측 상단 **`Wi-Fi 설정` 모달** 및 실시간 STA 연결 상태 반영.
  - **Wi-Fi 자동 끄기**: 클라이언트 미연결 상태 지속 시 설정(`OFF / 1분 / 5분`)에 따라 자동 종료.

### 2.4 최신 성능·발열·메모리 최적화 및 5분 실측 검증 (2026-12-14 완료)
- **적용된 최적화**:
  1. **UI Diff-Guard**: `render_wot_tile_43()` 및 `wot_logs_update_wifi_ui()` 양자화 diff-guard (변화 없을 시 LVGL 무효화 0회).
  2. **Wi-Fi DRAM 완전 회수**: OFF 시 `esp_wifi_stop()` + `esp_wifi_deinit()` + `esp_netif_destroy_default_wifi()` + 에러 경로 정리.
  3. **Wi-Fi 발열/부하 억제**: TX 출력 `13 dBm`(52) 제한, `httpd` Core 0 고정, `CONFIG_LWIP_TCPIP_TASK_AFFINITY_CPU0=y`, `CONFIG_LWIP_IPV6=n`, `CONFIG_ESP_WIFI_STATIC_TX_BUFFER=y (6)` + `CACHE=16`.
  4. **WOT 무중단 저장**: `finish_recording_locked()` O(1) 포인터 스왑(312 KB PSRAM `memcpy` 제거), `nvs_commit()`/`build_filename()` 뮤텍스 밖 이관, 8 KB PSRAM `setvbuf()` + 64행마다 `vTaskDelay(1)`.
  5. **워커 오프로드**: `LOGS` 조회/삭제 및 Wi-Fi 자동 끄기를 prio-6 `gt86_telem`에서 prio-3 `wot_saver`로 이관.
  6. **리소스/발열 모니터링**: `main.c`에서 10초마다 `RES_MON` (Internal DRAM 여유/최저 워터마크, PSRAM 여유, MCU 온도, WOT/Wi-Fi 상태) 로그 출력.
- **5분(300초) `COM7` 통합 스트레스 테스트 실측 결과** (WOT 2회 + SD CSV 저장 + Wi-Fi ON/OFF + `WOTLIST`):
  - **에러 / 리부트 / WDT / OOM:** **0건**
  - **Internal DRAM 여유:** 부팅 `65,003 B` → Wi-Fi ON `15,411 B` (최저 워터마크 `13,432 B`) → Wi-Fi OFF **`54,699 B` (+39.2 KB 즉시 회수, 이후 90초간 0 B 누수)**
  - **PSRAM 여유:** `4,618,408 B` → Wi-Fi ON `4,572,648 B` → Wi-Fi OFF **`4,617,792 B` (+45.2 KB 회수)**
  - **MCU 온도:** 유휴 `38.6°C` → Wi-Fi ON 피크 `45.6°C` → Wi-Fi OFF 후 **`39.6°C` 안정화** (실차 주행 시 최근 41°C 확인됨)

---

## 3. 앞으로 해야 할 작업 (Remaining TODOs)

1. **실차 BIU 도어 잠금 상태 CAN 비트 캡처 (`main/main.c` `hub_state.door_lock_state = 0`)**
   - 현재 UI 슬롯(하단 우측 도어 잠금 아이콘)은 준비되어 있으나, 실차 BIU CAN 프레임에서 도어 잠금 비트를 캡처(`CANDUMP 1` 활용)해 `gt86_can.c` 파서에 매핑해야 합니다.
2. **실차 WOT 풀가속 로그 수집 & 외부 툴 호환성 실검증**
   - 실제 86 주행 중 Tile (1,1) 진입 → 3단 WOT 풀가속 자동 기록 → MicroSD 저장된 CSV를 Wi-Fi Web UI로 다운로드하여 **`datazap.me`** 및 **Virtual Dyno**에 업로드 후 24개 채널(특히 `FLKC`, `FBKC`, `VVT`, `Command AFR`, `MAF Voltage`, `Intake Air T °C`) 수치 정확도 및 실제 샘플링 주기(20~25 Hz) 검증.
3. **실차 환경 Wi-Fi STA(스마트폰 핫스팟) 자동 재연결 & 자동 끄기 검증**
   - Web UI `Wi-Fi 설정` 모달에서 스마트폰 핫스팟 등록 후, 재부팅/Wi-Fi 토글 시 자동 접속 여부 및 `1분`/`5분` 자동 끄기 타이머 동작 확인.
4. **차량 제어 설정 (`Tile 0,3`) 실차 기능 검증**
   - 차속 연동 잠금/해제 등 차량 제어 CAN 송신 기능의 실차 반응 확인.
5. **(선택) OTA 업데이트 또는 USB 릴리즈 워크플로우 정비**
   - `partitions.csv`에 `ota_0`(6MB)/`ota_1`(6MB) 슬롯이 이미 확보되어 있으므로, 추후 Web UI를 통한 무선 펌웨어 업데이트(`.bin` 업로드 OTA) 추가 가능.
6. **(선택) 데스크/하계 장기 발열 확인**
   - 여름철 실내 고온(35°C+) 환경에서 MCU 온도 추이 확인(현재 20°C 실내 기준 실주행 ~41°C).

---

## 4. 기존 Windows 개발 환경 상세 정리

### 4.1 설치된 소프트웨어 및 경로
| 항목 | 버전 / 경로 (Windows) | 비고 |
|---|---|---|
| **OS** | Windows 10/11 (PowerShell `pwsh`) | — |
| **ESP-IDF** | **`v5.5.6`** (`C:\esp\v5.5.6\esp-idf`) | 반드시 동일 `v5.5.6` 권장 |
| **IDF Tools** | `C:\Espressif\tools` | Xtensa GCC (`xtensa-esp32s3-elf`), CMake, Ninja, `ccache` |
| **PowerShell 활성화 스크립트** | `C:\Espressif\tools\Microsoft.v5.5.6.PowerShell_profile.ps1` | 매 세션 `. "..."`로 로드 |
| **Python Venv** | **`Python 3.11.15`** (`C:\Espressif\tools\python\v5.5.6\venv`) | `esptool v4.13.0`, `pyserial`, `idf-component-manager` 포함 |
| **LVGL (Component Manager)** | **`lvgl/lvgl` `9.6.0~1`** | `esp32_gt86_logger43/dependencies.lock` 고정 |
| **Node.js / npm** | `C:\Program Files\nodejs\` | 한글 폰트 변환(`npx lv_font_conv@1.5.3`) 시 사용 |
| **Git** | `C:\Program Files\Git\cmd\git.exe` | 현재 프로젝트 루트는 `.git` 미초기화 상태 |
| **시리얼 포트** | **`COM7`** (ESP32-S3 내장 USB-Serial/JTAG) | MAC `44:bd:8d:f3:39:5c`, Flash `460800`, Monitor `115200` |

### 4.2 기존 Windows 빌드/플래시 명령어
```powershell
. "C:\Espressif\tools\Microsoft.v5.5.6.PowerShell_profile.ps1"
Set-Location "c:\Users\Jingeun-Cho\Desktop\86\project\86_logger\esp32_gt86_logger43"

# 일반 증분 빌드 & 플래시
idf.py -p COM7 flash

# sdkconfig.defaults 변경 시 완전 재생성 빌드
Remove-Item -Force sdkconfig
idf.py -p COM7 flash

# 시리얼 모니터
idf.py -p COM7 monitor
```

### 4.3 프로젝트 디렉토리 및 주요 컴포넌트 구조
```text
86_logger/
├── LINUX_MIGRATION_AND_PROJECT_HANDOFF.md   # 본 문서
├── SESSION_HANDOFF.md                       # 과거 LVGL 9.6 초기 이관 기록
├── lv_conf.h / .lvgl-live-preview.json      # 호스트 LVGL 라이브 프리뷰 설정
├── *.svg / defi_gauge_preview.html          # 초기 UI 시안 파일들
└── esp32_gt86_logger43/                     # ★ 핵심 ESP-IDF 펌웨어 프로젝트
    ├── CMakeLists.txt
    ├── partitions.csv                       # 16MB 커스텀 파티션 (ota_0/ota_1 6MB, storage SPIFFS)
    ├── sdkconfig.defaults                   # ★ 모든 성능/메모리/LVGL/Wi-Fi/BLE 기본 설정 원본
    ├── dependencies.lock                    # idf 5.5.6 + lvgl 9.6.0~1 버전 잠금
    ├── main/
    │   ├── main.c                           # app_main, gt86_telemetry_task, USB CAN/ELM327, RES_MON
    │   └── Kconfig.projbuild                # GT86 CAN 핀, 프로덕션 빌드 옵션
    ├── components/
    │   ├── gt86_display/                    # RGB LCD, GT911, CH422G, LVGL UI, 커스텀 폰트(fonts/)
    │   ├── gt86_can/                        # TWAI 500k, GT86/GR86 파서, OBD/SSM 고속 폴링, 시뮬레이터
    │   ├── gt86_wot/                        # MicroSD SPI2(gt86_sd.c), WOT 로거, Wi-Fi Web UI
    │   ├── gt86_engine/                     # 엔진 온도/유압 피크 및 경고 로직
    │   ├── gt86_trip_fuel/                  # 트립 A/B, 순간/평균 연비, 주행가능거리, NVS 영구 저장
    │   └── gt86_ble/                        # RaceChrono DIY BLE & ELM327 에뮬레이터
    └── tools/                               # PC CAN 시뮬레이터 및 RaceChrono 프로파일(.rcp)
```

### 4.4 USB-Serial/JTAG (`115200 baud`) 내장 디버그/테스트 명령어 (`main/main.c`)
| 명령어 | 동작 |
|---|---|
| `CAN <HEX_ID> <HEX_BYTES>` | PC에서 임의 CAN 프레임 주입 (예: `CAN 140 F200B81B00000000`) |
| `WOTARM` / `WOTDISARM` | WOT 로거 수동 Arm / Disarm (Tile 1,1 진입/이탈 시뮬레이션) |
| `WOTWIFI` | Wi-Fi AP/STA Web UI 토글 |
| `WOTLIST` | MicroSD/SPIFFS CSV 목록 강제 갱신 |
| `WOTSTAT` | WOT 로거 현재 상태, 피크 RPM/MAF, Hz, 저장 파일 수 출력 |
| `WOTHEAD <filename.csv>` | 저장된 CSV 파일 상위 12줄 출력 |
| `CANDUMP <0\|1>` | CAN 수신 프레임 시리얼 덤프 ON/OFF (BIU 비트 캡처용) |
| `TX7E0 <HEX_BYTES>` | 진단 요청 프레임 수동 송신 |
| `DTCLOG` / `FANLOG` | SPIFFS 저장 DTC/팬 프로브 로그 출력 |
| `AT...` | USB ELM327 모드 자동 진입 (ESP 로그 자동 음소거) |

### 4.5 `esp32_gt86_logger43/tools/` 포함 유틸리티 및 테스트 스크립트 (이관 완료)
기존 Windows `scratch/`에서 사용하던 폰트 재생성 및 5분 리소스 검증 스크립트도 모두 `esp32_gt86_logger43/tools/`로 복사하고 **Windows/Linux 공용 상대경로**로 변환해 두었습니다.

| 파일명 (`esp32_gt86_logger43/tools/`) | 용도 | Linux 실행 예시 |
|---|---|---|
| `regen_kr_fonts.py` | UI 소스 내 모든 한글 글리프 자동 추출 및 `lv_font_noto_kr_{12,14,18,20}.c` 재생성 | `python3 tools/regen_kr_fonts.py` |
| `NotoSansKR-Regular.otf` | 한글 폰트 생성 원본 OTF (16.4 MB) | `regen_kr_fonts.py`가 자동 참조 |
| `wot_5min_res_test.py` | 5분 WOT 2회 + Wi-Fi ON/OFF + `RES_MON` 리소스/누수/발열 자동 검증 (인자: `[포트] [초]`) | `python3 tools/wot_5min_res_test.py /dev/ttyACM0 300` |
| `wot_5min_res_report.json` | 2026-12-14 최적화 후 5분 검증 베이스라인 JSON 리포트 | 비교 기준선 |
| `gt86_can_pc_sim.py` / `pc_can_sim.py` | PC → USB-Serial CAN 프레임 주입 시뮬레이터 | `python3 tools/gt86_can_pc_sim.py` |
| `gt86_racechrono_profile.rcp` / `.md` | RaceChrono DIY BLE 차량 프로파일 및 가이드 | 스마트폰 RaceChrono 임포트용 |
| `test_backlight_sim.py` / `verify_backlight_nvs.py` | 주간/야간 백라이트 및 NVS 저장 검증 스크립트 | `python3 tools/verify_backlight_nvs.py` |

---

## 5. Linux 서버 마이그레이션 단계별 가이드

### 5.1 파일 전송 시 포함 / 제외 목록
- **반드시 복사할 항목:**
  - `esp32_gt86_logger43/CMakeLists.txt`
  - `esp32_gt86_logger43/partitions.csv`
  - `esp32_gt86_logger43/sdkconfig.defaults`
  - `esp32_gt86_logger43/dependencies.lock`
  - `esp32_gt86_logger43/main/`
  - `esp32_gt86_logger43/components/` (내부 `fonts/*.c` 포함)
  - `esp32_gt86_logger43/tools/`
  - 루트 문서 및 참조 파일 (`LINUX_MIGRATION_AND_PROJECT_HANDOFF.md`, `lv_conf.h` 등)
- **제외해야 할 항목 (Windows 경로가 하드코딩되어 있어 Linux에서 충돌 발생):**
  - `esp32_gt86_logger43/build/` (**필수 제외** — Linux에서 새로 빌드)
  - `esp32_gt86_logger43/sdkconfig` (**제외 권장** — `sdkconfig.defaults`에서 자동 재생성)
  - `esp32_gt86_logger43/managed_components/` (제외해도 `dependencies.lock` 기반으로 자동 다운로드됨; 오프라인 서버라면 복사 가능)

예시 (`rsync` 또는 `tar` 사용 시):
```bash
# Windows(Git Bash/WSL) -> Linux 서버 전송 예시
rsync -avz --progress \
  --exclude 'esp32_gt86_logger43/build/' \
  --exclude 'esp32_gt86_logger43/sdkconfig' \
  --exclude 'esp32_gt86_logger43/managed_components/' \
  /c/Users/Jingeun-Cho/Desktop/86/project/86_logger/ \
  user@linux-server:~/projects/86_logger/
```

### 5.2 Linux 서버 필수 패키지 및 ESP-IDF `v5.5.6` 설치 (Ubuntu / Debian 기준)
```bash
# 1. 시스템 빌드 의존성 설치
sudo apt-get update
sudo apt-get install -y git wget flex bison gperf python3 python3-pip python3-venv \
  cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0

# 2. ESP-IDF v5.5.6 클론 (Windows 환경과 동일 버전 고정)
mkdir -p ~/esp
cd ~/esp
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git esp-idf-v5.5.6

# 3. ESP32-S3 툴체인 및 Python venv 설치
cd ~/esp/esp-idf-v5.5.6
./install.sh esp32s3

# 4. (선택) ~/.bashrc에 단축 명령 등록
echo 'alias get_idf="source $HOME/esp/esp-idf-v5.5.6/export.sh"' >> ~/.bashrc
source ~/.bashrc
```

### 5.3 Linux 서버에서 첫 클린 빌드 검증
```bash
get_idf
cd ~/projects/86_logger/esp32_gt86_logger43

# 1. Windows에서 넘어온 줄바꿈(CRLF)이 있다면 정리 (선택)
# sudo apt-get install -y dos2unix
# find main components -type f \( -name "*.c" -o -name "*.h" -o -name "*.txt" \) -exec dos2unix {} +

# 2. 타겟 설정 및 클린 빌드 (sdkconfig.defaults 자동 적용, lvgl 9.6.0~1 자동 다운로드)
rm -f sdkconfig
idf.py set-target esp32s3
idf.py build
```
> **확인 포인트:** 빌드 완료 후 `build/gt86_logger_43.bin` (~2.29 MB)이 생성되고, `sdkconfig`에 `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=160`, `CONFIG_FATFS_FS_LOCK=4`, `CONFIG_ESP_WIFI_STATIC_TX_BUFFER=y`, `CONFIG_LWIP_IPV6=n` 등이 정상 반영되었는지 확인합니다.

### 5.4 USB-Serial/JTAG 플래싱 및 시리얼 권한 설정 (Linux)
- **보드 직접 연결 시 (Linux 로컬 또는 USB 패스스루 서버):**
  ```bash
  # 현재 사용자를 dialout 그룹에 추가 (재로그인 필요)
  sudo usermod -aG dialout $USER

  # 장치 포트 확인 (보통 /dev/ttyACM0)
  ls -l /dev/ttyACM*

  # 플래시 및 모니터
  idf.py -p /dev/ttyACM0 flash
  idf.py -p /dev/ttyACM0 monitor
  ```
- **원격 헤드리스 Linux 서버에서 빌드하고 Windows PC에서 플래시할 경우:**
  - Linux 서버에서 단일 병합 바이너리 생성:
    ```bash
    cd ~/projects/86_logger/esp32_gt86_logger43
    idf.py merge-bin -o build/gt86_merged.bin
    ```
  - Windows PC로 `gt86_merged.bin` 다운로드 후:
    ```powershell
    esptool.py --chip esp32s3 -p COM7 -b 460800 write_flash 0x0 gt86_merged.bin
    ```

### 5.5 한글 폰트 재생성 및 5분 리소스 회귀 테스트 (Linux)
```bash
# 1. 한글 폰트 재생성 (UI 한글 문구 추가 시)
sudo apt-get install -y nodejs npm
sudo npm install -g lv_font_conv@1.5.3
cd ~/projects/86_logger/esp32_gt86_logger43
python3 tools/regen_kr_fonts.py

# 2. 5분 WOT/Wi-Fi 리소스 회귀 테스트 (ESP-IDF venv 활성 상태)
python3 tools/wot_5min_res_test.py /dev/ttyACM0 300
```

### 5.6 이관 후 권장 사항 (Git 초기화)
현재 Windows 작업 폴더에는 `.git` 저장소가 초기화되어 있지 않습니다. Linux 서버로 옮긴 직후 첫 커밋을 남겨 두면 향후 수정/롤백 관리가 훨씬 안전합니다.
```bash
cd ~/projects/86_logger
cat << 'EOF' > .gitignore
esp32_gt86_logger43/build/
esp32_gt86_logger43/managed_components/
esp32_gt86_logger43/sdkconfig
esp32_gt86_logger43/sdkconfig.old
*.log
__pycache__/
EOF
git init
git add .
git commit -m "Initial Linux migration baseline (ESP-IDF v5.5.6, LVGL 9.6, WOT+Wi-Fi optimized)"
```
