# GT86 / GR86 ESP32-S3 4.3" Data Display & WOT Logger

ESP-IDF `v5.5.6` / LVGL `9.6` 기반 **Toyota 86 (ZN6/ZC6) & GR86 (ZN8/ZD8) 전용 4.3인치 CAN 데이터 디스플레이, OBD-II/SSM 진단기 및 WOT(Virtual Dyno) 고속 로거 펌웨어**입니다.

- **타겟 보드**: Waveshare **ESP32-S3-Touch-LCD-4.3B** (`800×480` RGB565, 16 MB Flash, 8 MB Octal PSRAM, 온보드 TJA1051 CAN, GT911 정전식 터치, CH422G I/O 확장기, MicroSD 슬롯)
- **타겟 차량**: Toyota 86 ZN6 (ECU ROM `ZA1JA01G` / `ZA1JA02E` SSM 주소 반영) + GR86 ZN8 듀얼 프로파일 런타임 전환 지원
- **펌웨어 스택**: ESP-IDF `v5.5.6` · LVGL `9.6.0~1` · NimBLE BLE · LwIP + `esp_http_server` · FatFs (MicroSD) + SPIFFS

---

## 1. 하드웨어 사양 및 핀맵

| 주변장치 | 인터페이스 | 핀 / 설정 | 비고 |
|---|---|---|---|
| **MCU** | ESP32-S3 (Xtensa LX7) | 160 MHz 고정, 16 MB QIO Flash, 8 MB Octal PSRAM | 발열·전력·RGB LCD 안정성 최적화 |
| **RGB LCD (ST7262)** | 16-bit RGB565 | `800×480` @ 14 MHz PCLK | 단일 PSRAM FB + Bounce Buffer (`800×10`), Core 1 초기화 |
| **터치 (GT911) / 확장기 (CH422G)** | I2C (`driver/i2c_master.h`) | 공유 I2C 버스 (`s_i2c_mutex`) | 백라이트, 터치 리셋, SD CS(`EXIO4`) 제어 |
| **온보드 CAN (TJA1051)** | TWAI 500 kbps | **TX = GPIO 15, RX = GPIO 16** | `CONFIG_GT86_CAN_TX_GPIO=15`, `RX=16` |
| **MicroSD 슬롯** | SPI2 (FSPI) | **MOSI=11, CLK=12, MISO=13, CS=CH422G EXIO4** | FAT32 (`/sdcard/wot`), 미장착 시 SPIFFS (`/storage`) 폴백 |
| **USB-Serial/JTAG** | 내장 USB PHY | Linux `/dev/ttyACM0` · Windows `COM7` | 플래시 `460800`, 모니터/시뮬레이터/ELM327 `115200` |
| **무선 통신** | 2.4 GHz 공존 | NimBLE BLE + On-Demand Wi-Fi (AP/STA) | Wi-Fi OFF 시 드라이버 완전 `deinit`으로 Internal DRAM 회수 |

### 16 MB 커스텀 Flash 파티션 (`esp32_gt86_logger43/partitions.csv`)

| Name | Type / SubType | Offset | Size | 용도 |
|---|---|---|---|---|
| `nvs` | `data / nvs` | `0x9000` | 24 KB | 설정, 트립 A/B, WOT 시퀀스, Wi-Fi STA 정보 |
| `otadata` | `data / ota` | `0xF000` | 8 KB | OTA 부팅 슬롯 선택 |
| `phy_init` | `data / phy` | `0x11000` | 4 KB | RF 캘리브레이션 |
| `ota_0` | `app / ota_0` | `0x20000` | 6 MB | 메인 펌웨어 슬롯 A (현재 바이너리 ~2.29 MB, 64% 여유) |
| `ota_1` | `app / ota_1` | `0x620000` | 6 MB | OTA 업데이트 슬롯 B |
| `storage` | `data / spiffs` | `0xC20000` | 3.875 MB | DTC 사전/이력, 팬 프로브 로그, SD 미장착 시 WOT 폴백 |

---

## 2. 주요 구현 기능

### 2.1 LVGL 9.6 터치 UI (`components/gt86_display/`)
- **Tile (0,1) 메인 게이지 화면 (`gt86_defi_ui_43.c`)**:
  - **좌측 메인 영역**: 커스텀 폰트 속도(`72px`) & 기어(`56px`), **VDC 모드(`TRC OFF / TRACK / OFF`)**, **크루즈 컨트롤(`Ready / ON`)**, 하단 `IAT` · 주차 브레이크 심볼 · 도어 잠금 슬롯
  - **중앙 Trip 영역**: `RANGE`, `TRIP DIST`(9999.9 km), `AVG FUEL`, `INST FUEL` (`36px`), Trip A/B 토글 & `Reset Trip` 버튼 (NVS 영구 저장)
  - **우측 상단 3×2 보조 그리드**: `IAT`, `C.AFR`, `R.AFR`, `FLKC`, `FBKC` 실시간 표시
  - **우측 하단 4종 수직 바 게이지**: `Water.T`, `Oil.T`(저온~75°C 노란 구간 점진 축소), `Oil.P`, `Fuel` 및 3단계 경고
- **Tile (1,1) WOT (Virtual Dyno) & 로그 매니저**:
  - 실시간 `C.AFR`, `R.AFR`, `MAF (g/s)`, `MAF Voltage`, `FLKC`, `FBKC`, `IAT`, `RPM`, 스로틀 바 표시
  - `LOGS (N)` 오버레이: CSV 목록 조회, 개별 삭제, 저장소 여유 용량 확인, On-Demand `Wi-Fi` 토글
- **Tile (0,0) 설정 · Tile (0,2) DTC 진단 · Tile (0,3) 차량 제어 설정**:
  - GT86(ZN6) / GR86(ZN8) 차량 프로파일 전환, 주간/야간 백라이트 소프트웨어 디머, `Wi-Fi 자동 끄기 (OFF / 1분 / 5분)`, 데이터 초기화
  - 좌하단 `시스템 / 연결` 카드: 실시간 CAN 진단 + **On-Demand `USB 디스크 모드` (TinyUSB MSC)** 토글 버튼 (PC 연결 시 MicroSD 이동식 디스크로 노출, 해제/안전 제거 시 `/sdcard` 및 `USB-Serial/JTAG` 자동 복구)
  - 다중 모듈 ISO-TP DTC 읽기/삭제 및 한글/영문 설명 표시
  - 차속 연동 자동 도어 잠금/해제 및 라디에이터 팬 제어 테스트
  - NotoSansKR 한글 폰트 4종(`12/14/18/20px`, 263 글리프) 내장 및 자동 재생성 스크립트 포함

### 2.2 CAN / OBD-II / Subaru SSM 고속 폴링 (`components/gt86_can/`)
- **Passive CAN (500 kbps)**: RPM, 차속, 스로틀, 수온/유온, 연료, 배터리, 브레이크압, 조향각, 요레이트, 4륜 휠속도/슬립률, VDC/TRC 모드, 크루즈 컨트롤, 주차 브레이크
- **OBD-II Mode `01` + Subaru SSM `0xA8`**:
  - OBD-II: `0x06` STFT, `0x07` LTFT, `0x0E` 점화시기, `0x0F` IAT, `0x10` MAF (g/s), `0x24`/`0x34` Actual AFR, `0x44` Commanded AFR
  - SSM `0xA8` (ZN6 `ZA1JA01G`/`ZA1JA02E`): `FLKC` (`0xFFF8B048`), `FBKC` (`0xFFF8AFAC`), `IAM` (`0xFFF8119C`, `iam_valid` 기반으로 `0.0`도 정확히 기록), 표준 SSM2 배치 (`MAF Voltage`, `Knock Corr.`, `VVT Intake/Exhaust R/L`)
  - Tile (1,1) 진입 시 **WOT 적응형 고속 폴링 모드(20~25 Hz)** 자동 전환
- **BLE & USB 인터페이스 (`components/gt86_ble/`, `main/main.c`)**:
  - RaceChrono DIY BLE 텔레메트리 스트리밍 (`tools/gt86_racechrono_profile.rcp` 포함)
  - USB-Serial/JTAG ELM327 에뮬레이터 및 PC CAN 프레임 주입 시뮬레이터 지원

### 2.3 WOT (Virtual Dyno) 고속 CSV 로거 & On-Demand Wi-Fi Web UI (`components/gt86_wot/`)
- **자동 트리거 & 무중단 PSRAM 버퍼링**:
  - 조건: `TPS >= 85% && RPM >= 3000 && Speed >= 30 km/h` (수동 녹화 토글도 지원)
  - PSRAM 2초 프리트리거 링버퍼(50행) + 3,000행 더블버퍼 O(1) 포인터 스왑, `TPS < 50%` 이후 `+3.0s` 테일 기록 후 백그라운드 저장
- **OFTv2 / `datazap.me` / Virtual Dyno 호환 27채널 CSV**:
  - 3라인 헤더 (`Procede Data Log` / `OpenFlash Data File 1` / `27`)
  - 컬럼: `Time[s]`, `Engine Speed`, `Throttle`, `MAF Voltage`, `Engine Load` (`MAF*60/RPM` g/rev), `Knock Corr.`, `Intake Air T`, `Ignition adv`, `AFR`, `ST Fuel Trim`, `LT Fuel Trim`, `Adv Multiplier` (IAM), `FLKC`, `Command AFR`, `MAF`, `FBKC`, `Oil Temp`, `Coolant Temp`, `Vehicle Speed`, `Gear`, `Accel Pedal`, `VVT Int R/L`, `VVT Exh R/L`, `Intake Air T (F)`, `Oil Temp (F)`, `Coolant Temp (F)`
- **On-Demand Wi-Fi Web UI & USB 디스크 모드**:
  - SoftAP (`GT86_LOGGER` / `86868686`, `http://192.168.4.1`) 및 NVS 저장 STA 자동 재연결
  - 모바일 다크모드 웹에서 CSV 다운로드, 파일명 변경, 삭제, 브라우저 시계 자동 동기화, Wi-Fi STA 설정 지원
  - 설정 화면 `USB 디스크 모드` ON 시 MicroSD를 PC 이동식 디스크(`GT86 SD Logger`, Core 0 TinyUSB MSC)로 노출하여 USB 케이블로 직접 CSV 복사 가능

### 2.4 듀얼 코어 아키텍처 & 안정성 검증
- **Core 1 (UI 전용)**: `gt86_lvgl` (LVGL 렌더링·터치, 블로킹 I/O 금지)
- **Core 0 (통신/저장/네트워크)**: `gt86_can_rx` (prio 9), `gt86_telem` (prio 6, 50 Hz), `wot_saver` (prio 3, SD/NVS/Wi-Fi 전담), `gt86_usb_can` (prio 3), LwIP `tcpip_thread` & `httpd`
- **필수 설계 제약**: `gt86_lvgl` 및 `wot_saver` 태스크 스택은 반드시 **Internal DRAM**에 배치해야 합니다 (ESP-IDF v5.5.6 NVS/SPIFFS 쓰기 시 Flash Cache 비활성화 패닉 방지).
- **5분 통합 스트레스 테스트 실측 결과** (WOT 2회 + SD CSV 저장 + Wi-Fi ON/OFF): 에러/리부트/WDT 0건, Wi-Fi OFF 시 Internal DRAM +39.2 KB 즉시 회수(누수 0 B), MCU 온도 유휴 `38.6°C` / 실차 주행 `~41°C`.

---

## 3. 프로젝트 구조

```text
GT86_Display/
├── README.md                                # 프로젝트 개요 및 빌드 가이드 (본 문서)
├── LINUX_MIGRATION_AND_PROJECT_HANDOFF.md   # 상세 인수인계 및 Linux 마이그레이션 가이드
├── SESSION_HANDOFF.md                       # LVGL 9.6 UI 리디자인 이관 기록
├── lv_conf.h / .lvgl-live-preview.json      # 호스트 LVGL 프리뷰 설정
├── *.svg / defi_gauge_preview.html          # 초기 UI 레이아웃 시안
└── esp32_gt86_logger43/                     # 메인 ESP-IDF v5.5.6 펌웨어 프로젝트
    ├── CMakeLists.txt
    ├── partitions.csv                       # 16 MB 커스텀 파티션 테이블
    ├── sdkconfig.defaults                   # CPU/PSRAM/LVGL/BLE/Wi-Fi 기본 설정 원본
    ├── dependencies.lock                    # ESP-IDF 5.5.6 + LVGL 9.6.0~1 버전 잠금
    ├── main/                                # app_main, 텔레메트리 허브, USB CAN/ELM327, RES_MON
    ├── components/
    │   ├── gt86_display/                    # RGB LCD, GT911, CH422G, LVGL UI, 커스텀/한글 폰트
    │   ├── gt86_can/                        # TWAI 500k, ZN6/ZN8 파서, OBD-II/SSM 폴링, 시뮬레이터
    │   ├── gt86_wot/                        # MicroSD SPI2, WOT CSV 로거, On-Demand Wi-Fi Web UI
    │   ├── gt86_engine/                     # 수온/유온/유압 피크 및 3단계 경고
    │   ├── gt86_trip_fuel/                  # 트립 A/B, 순간/평균 연비, 주행가능거리, NVS 저장
    │   └── gt86_ble/                        # RaceChrono DIY BLE & ELM327
    └── tools/                               # 한글 폰트 재생성, 5분 리소스 테스트, CAN 시뮬레이터, .rcp
```

---

## 4. 빌드 및 플래시 가이드

### 4.1 Linux 환경 (ESP-IDF `v5.5.6`, Rocky Linux / Ubuntu)

```bash
# 1. ESP-IDF 환경 활성화 (예: /home/tools/esp/env.sh)
source /home/tools/esp/env.sh
cd esp32_gt86_logger43

# 2. Windows build/ 및 sdkconfig와 분리하여 Linux 빌드 (권장)
idf.py -B build_linux -D SDKCONFIG=$PWD/sdkconfig.linux set-target esp32s3
idf.py -B build_linux -D SDKCONFIG=$PWD/sdkconfig.linux build

# 3. 보드 직접 연결 시 플래시 및 모니터 (dialout 그룹 권한 필요)
idf.py -B build_linux -p /dev/ttyACM0 flash monitor
```

- **병렬 스레드 제한**: `export IDF_PY_BUILD_JOBS=6` 및 `export IDF_CCACHE_ENABLE=1` 설정 권장
- **원격 Linux 빌드 → Windows PC 플래시**:
  ```bash
  # Linux에서 단일 병합 바이너리 생성
  idf.py -B build_linux -D SDKCONFIG=$PWD/sdkconfig.linux merge-bin -o build_linux/gt86_merged.bin
  ```
  ```powershell
  # Windows에서 플래시
  esptool.py --chip esp32s3 -p COM7 -b 460800 write_flash 0x0 gt86_merged.bin
  ```

### 4.2 Windows 환경 (ESP-IDF `v5.5.6` PowerShell)

```powershell
cd esp32_gt86_logger43
idf.py -p COM7 flash
idf.py -p COM7 monitor
```

### 4.3 유틸리티 스크립트 (`esp32_gt86_logger43/tools/`)

| 스크립트 | 용도 |
|---|---|
| `regen_kr_fonts.py` | UI 소스 내 한글 글리프 자동 추출 및 `lv_font_noto_kr_{12,14,18,20}.c` 재생성 (`lv_font_conv@1.5.3` 필요) |
| `wot_5min_res_test.py` | 5분 WOT 2회 + Wi-Fi ON/OFF + `RES_MON` 메모리/발열 회귀 테스트 |
| `gt86_can_pc_sim.py` / `pc_can_sim.py` | PC → USB-Serial CAN 프레임 주입 시뮬레이터 |
| `gt86_racechrono_profile.rcp` | RaceChrono DIY BLE 차량 프로파일 |

---

## 5. USB-Serial (`115200 baud`) 내장 진단 명령어

- `CAN <HEX_ID> <HEX_BYTES>`: 임의 CAN 프레임 주입
- `WOTARM` / `WOTDISARM` / `WOTSTAT` / `WOTLIST` / `WOTHEAD <file.csv>`: WOT 로거 제어 및 CSV 확인
- `WOTWIFI`: On-Demand Wi-Fi Web UI 토글
- `CANDUMP <0|1|2>`: CAN 프레임 실시간 덤프 (BIU 비트 캡처용)
- `DTCLOG` / `FANLOG`: SPIFFS 저장 진단 로그 출력

---

## 6. 향후 작업 (TODO)

- [ ] 실차 BIU CAN 프레임에서 도어 잠금 상태 비트 캡처 및 `gt86_can.c` 파서 매핑
- [ ] 실차 WOT 풀가속 CSV 수집 후 `datazap.me` 및 Virtual Dyno 24채널 실검증
- [ ] 실차 환경 Wi-Fi STA(스마트폰 핫스팟) 자동 재연결 및 자동 끄기 타이머 검증
- [ ] 차량 제어 설정(`Tile 0,3` 차속 연동 도어 잠금/해제) 실차 동작 검증
- [ ] (선택) Web UI 기반 무선 OTA 업데이트(`.bin` 업로드) 추가
