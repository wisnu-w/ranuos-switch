# RanuOS Switch

Custom **Zigbee Router / EndDevice** firmware for Tuya Telink (`TLSR8258`) switches under the **RanuOS** ecosystem, built automatically with **GitHub Actions** and updated wirelessly via **Zigbee2MQTT OTA**.

## Supported Devices
| Board | Model Stok | Manufacturer Stok | Brand RanuOS | Mode |
| :--- | :--- | :--- | :--- | :--- |
| `RANUOS_SW2_TS0012` | `TS0012` | `_TZ3000_zmlunnhy` | `RanuOS` / `RanuOS-SW2` | Router & EndDevice |

## Build Firmware (GitHub Actions)
Jalankan workflow **Build RanuOS Switch Firmware** (`.github/workflows/build.yml`) dari tab **Actions** di GitHub. Workflow hanya mengunduh toolchain **Telink** dan mem-build target yang terdaftar di `device_db.yaml`.

## Konfigurasi Zigbee2MQTT (`v2.x`)

### 1. External Converters
Di folder `data/` Zigbee2MQTT (selevel dengan `configuration.yaml`):
```bash
mkdir -p external_converters
curl -L -o external_converters/tuya_with_ota.js \
  https://raw.githubusercontent.com/wisnu-w/ranuos-switch/refs/heads/main/zigbee2mqtt/converters/tuya_with_ota.js
curl -L -o external_converters/switch_custom.js \
  https://raw.githubusercontent.com/wisnu-w/ranuos-switch/refs/heads/main/zigbee2mqtt/converters/switch_custom.js
```

### 2. Custom OTA Index (`configuration.yaml`)
```yaml
ota:
  zigbee_ota_override_index_location: >-
    https://raw.githubusercontent.com/wisnu-w/ranuos-switch/refs/heads/main/zigbee2mqtt/ota/index_router.json
  default_maximum_data_size: 50
  image_block_response_delay: 250
```

Aktifkan **External JS** di UI Zigbee2MQTT (`Settings` → `Main` / `Advanced`), lalu restart Zigbee2MQTT.

## Langkah OTA (Stok Tuya → RanuOS Router)
1. Pastikan kabel netral (`N`) terpasang stabil (atau beban bohlam non-smart `> 8W` jika L-only).
2. Di tab **OTA** Zigbee2MQTT, klik **Check for new updates** → **Update**.
3. Jangan matikan listrik/MCB selama proses update.
4. Setelah selesai (LED berkedip), aktifkan **Permit join (All)** → klik **Interview (`i`)** → **Reconfigure**.
5. Verifikasi `Type` berubah menjadi **`Router`** dan Model **`RanuOS-SW2`**.

## Kredit Upstream
Berbasis [romasku/tuya-zigbee-switch](https://github.com/romasku/tuya-zigbee-switch).
