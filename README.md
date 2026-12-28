# bicoqueEVSE

**English** | [Français](README.fr.md)

Local and remote control of a [simpleEVSE](https://www.evracing.cz/en/evse-wallbox/) charging station with an ESP8266, an LCD screen, a physical button and a WiFi interface.

## Required hardware

| Part | Detail |
|------|--------|
| ESP8266 | NodeMCU recommended |
| LCD screen | 20x4 with I2C interface (address 0x27) |
| Push button | Local control |
| Relay | Optional - hardware reset of the EVSE |
| simpleEVSE | [evracing.cz](https://www.evracing.cz/en/evse-wallbox/) |

## Wiring

| Function | GPIO | NodeMCU pin |
|----------|------|-------------|
| Button | GPIO12 | D6 |
| Relay | GPIO14 | D5 |
| I2C SDA (LCD) | GPIO4 | D2 |
| I2C SCL (LCD) | GPIO5 | D1 |
| Modbus TX (SoftwareSerial) | GPIO15 | D8 |
| Modbus RX (SoftwareSerial) | GPIO13 | D7 |

![Wiring diagram](docs/wiring.png)

Diagram details:

- **simpleEVSE**: EVSE `Tx` to `D7` (ESP RX), EVSE `Rx` to `D8` (ESP TX), and common `GND`.
- **I2C LCD screen**: `SCL` on `D1`, `SDA` on `D2`, powered with 5 V from `Vin` and `GND`.
- **Button**: between `D6` and `GND` (internal pull-up, active low).
- **Relay** (optional): powered from `3V3` / `GND`, driven by `D5`. It opens the control pilot (CP) wire between the EVSE (`COM` terminal) and the car (`NC` terminal) for 1 s to reset the link when the EVSE is re-enabled.
- The hardware serial port (`TX`/`RX`, USB) stays free for debug traces at 115200 baud.

## Features

- **Local control**: start/stop charging, set the amperage, enable autostart with the button and the LCD screen
- **Web interface**: full dashboard available on the local network (port 80)
- **REST API**: drive the station from any HTTP client (home automation, scripts, etc.)
- **Consumption tracking**: live, per session and total consumption, saved on SPIFFS
- **Multi-WiFi**: up to 3 configured WiFi networks with priority and automatic failover
- **WiFi reconnection**: if no configured network is visible (at boot or after a loss), a scan runs every 30 s and the station reconnects as soon as a known SSID is back; the "bicoqueEVSE" access point stays open meanwhile
- **OTA**: automatic firmware update from the remote server, at boot then every hour (never during a charge)
- **Web pages on SPIFFS**: downloaded automatically from the server, see [Web pages on SPIFFS](#web-pages-on-spiffs)
- **Modbus RTU**: serial communication with the simpleEVSE controller (9600 baud)

## EVSE status

| Code | Status |
|------|--------|
| 0 | N/A |
| 1 | Waiting Car |
| 2 | Car Connected |
| 3 | Charging |
| 4 | Charging |
| 5 | Error |

---

## API Reference

The ESP runs an HTTP server on **port 80**. All JSON answers use `Content-Type: application/json`.

### Web pages

| Endpoint | Description |
|----------|-------------|
| `GET /` | Main dashboard (file `/web/index.html` on SPIFFS) |
| `GET /config` | Configuration page (file `/web/config.html` on SPIFFS) |
| `GET /debug` | Debug page with all Modbus registers and write forms |
| `GET /wifi` | List of visible networks and WiFi configuration form |
| `GET /setting?ssid=<ssid>&pass=<password>` | Saves a WiFi network, which becomes the preferred one |

### JSON API

#### `GET /jsonInfo`

Returns the full state of the station.

```json
{
  "version": "1.5.18",
  "powerHardwareLimit": 32,
  "powerOn": 16,
  "currentLimit": 10,
  "consumptionLastCharge": 4500,
  "consumptionLastTime": 3600,
  "consumptionCounter": 12,
  "consumptions": 150000,
  "consumptionActual": 2300,
  "wifiSignal": -45,
  "wifiPower": 20,
  "uptime": 86400,
  "time": 1712534400,
  "statusName": "Charging",
  "enable": 1,
  "status": 3
}
```

#### `GET /api/status`

Returns the current state of the station.

```json
{
  "value": "on",
  "statusCar": "Charging"
}
```

#### `POST /api/status`

Enables or disables the station.

**Body:**
```json
{ "action": "on" }
```

**Answer:**
```json
{
  "msg": "Write on/off done : on",
  "action": "on"
}
```

| Value | Effect |
|-------|--------|
| `on` | Enables charging |
| `off` | Disables charging |

#### `GET /api/power`

Returns the current amperage limit.

```json
{
  "status": 16
}
```

#### `POST /api/power`

Changes the amperage limit. Can be changed **while charging**.

Accepted values: `0` (no current) or from `5` to the hardware limit of the EVSE (`powerHardwareLimit`). Any other value, or a body without `action`, returns an HTTP 400 error and nothing is written to the EVSE.

**Body:**
```json
{ "action": 16 }
```

**Answer:**
```json
{
  "action": 16
}
```

#### `GET /api/config`

Returns the full configuration as JSON (WiFi, EVSE, etc.).

### Commands through `/write`

Multi-purpose endpoint driven by query parameters:

| Parameter | Value | Description |
|-----------|-------|-------------|
| `chargeon` | `yes` | Start charging |
| `chargeoff` | `yes` | Stop charging |
| `amperage` | `0` or `5` to hardware limit | Set the amperage (invalid value ignored) |
| `modbus` | `0` / `1` | Enable/disable Modbus |
| `status` | `0-5` | Force an EVSE status |
| `register` | `<reg>&value=<val>` | Direct write to a Modbus register |
| `autostart` | `0` / `1` | Auto-start at power on |
| `wifienable` | `0` / `1` | Enable/disable WiFi |
| `relay` | `on` / `off` / `toggle` | Relay control |
| `clearall` | `yes` | Reset statistics |
| `setConsumption` | `<value>` | Set the total consumption counter, in Wh |

Examples:
```
GET /write?chargeon=yes
GET /write?amperage=16
GET /write?relay=toggle
```

### File system (SPIFFS)

| Endpoint | Description |
|----------|-------------|
| `GET /fs/dir?directory=<path>` | List the content of a directory |
| `GET /fs/read?file=<path>` | Read the content of a file |
| `GET /fs/del?file=<path>` | Delete a file |
| `GET /fs/download?file=<path>` | Download a file from the remote server (answers `done` or `error`) |
| `GET /fs/webupdate` | Force the download of all web pages |
| `GET /fs/config` | Raw `config.json` file |

### Web pages on SPIFFS

The `/` and `/config` pages are no longer inside the firmware: they are the files of the `web/` directory of this repository (`index.html`, `config.html`, `style.css`), stored in `/web/` on the SPIFFS of the station.

- The station downloads them from `http://esp.bicoque.com/bicoqueEVSE/web/` when they are missing, and downloads them again after each firmware version change (checked at boot, when WiFi comes back and every hour).
- A file is replaced only when the download is complete (HTTP 200 and matching size).
- While the files are not there (first start without Internet), `/` and `/config` show a fallback page with links to `/wifi` and `/fs/webupdate`.
- To publish a new page: put it on the server, then call `/fs/webupdate` on the station (or wait for the next firmware version).

### Others

| Endpoint | Description |
|----------|-------------|
| `GET /reload` | Reload Modbus data |
| `GET /reboot` | Restart the ESP8266 |
| `GET /lcdtest` | LCD screen diagnostic: pull-up test on D1/D2, I2C scan (normal wires, swapped wires, then neighbour pins D3/D4), backlight blink and test text. Text report (written in French); `?hold=<s>` sets how long each test stays on screen (8 s by default) |

---

## Configuration

The configuration is stored in `/config.json` on SPIFFS:

- **WiFi**: up to 3 networks (SSID, password, enabled/disabled, priority)
- **EVSE**: autostart
- **System**: software name, version

At first boot, the ESP creates a **"bicoqueEVSE"** WiFi access point for the initial configuration.

## How it works

### WiFi

- At boot, the station scans the networks and connects to the visible configured network (preferred one first).
- If no configured network is visible, it opens the **"bicoqueEVSE"** access point (no password) and scans again every 30 s; as soon as a known SSID is back, it connects to it and closes the access point.
- After a WiFi loss: 30 s are left to the automatic reconnection, then the same mechanism applies.
- A hidden SSID is not found by the scan.
- If WiFi is disabled in the configuration, it stays on for 10 minutes after boot and is then switched off.

### Consumption

- Consumption is **estimated**: current limit x 230 V x duration. It is not a measurement of the real current; a car drawing less than the limit is over-counted.
- The total and the last charge are saved to `/consumption.json` every 10 minutes while charging and at the end of the charge.
- Files are written to a temporary file and then swapped, so nothing is lost on a power cut.

### Firmware update (OTA)

- The station queries `http://esp.bicoque.com/bicoqueEVSE/update.php` with its version, at boot then every hour. If the server offers a binary, the station flashes it and restarts.
- No check during a charge: it is postponed to the next hour.
- `GET /reboot` therefore forces an immediate check.
- The server also hosts `log.php` (log of the events sent by the stations) and the `web/` directory.

### Releasing a version

1. Change `SOFT_VERSION` and `SOFT_DATE` in `bicoqueEVSE.ino`.
2. Build (see below) and copy the result as `bicoqueEVSE.ino.nodemcu.bin` at the root of the repository.
3. If pages have changed, first put the files of `web/` on the server, in `bicoqueEVSE/web/`.
4. Push to `master` and make the binary available to the update server. From then on, the stations update themselves at their next check.
5. At the first boot on the new version, each station downloads the web pages again.

### Security

The firmware has **no authentication**: any machine on the network can control charging, write a Modbus register, read the configuration (WiFi passwords in clear text) or restart the station. The fallback access point is open, and the update runs over HTTP without verification. Use it on a trusted network only.

## Build

Built with `arduino-cli` (or the Arduino IDE), board `esp8266:esp8266:nodemcuv2`.

| Parameter | Value |
|-----------|-------|
| Board | NodeMCU 1.0 (ESP-12E) |
| ESP8266 Arduino core | 2.7.4 (the code uses APIs removed in 3.0: it does not build with a 3.x core) |
| Espressif SDK | NONOS 2.2.2-dev(38a443e) |
| Flash size | 4 MB |
| Flash mode | DIO |
| Flash frequency | 40 MHz |
| File system | SPIFFS |
| Serial speed (debug) | 115200 baud |

Required libraries:

- ESP8266 core: `ESP8266WiFi`, `ESP8266WebServer`, `ESP8266httpUpdate`, `EEPROM`, `FS` (SPIFFS), `Wire`, `SoftwareSerial`
- `ArduinoJson` 6.x (6.21.5; do not use 7.x)
- `NTPClient` (3.2.1)
- `LiquidCrystal I2C` (1.1.2)
- `ModbusMaster232` and `SoftwareSerial`: the `ModBusMaster232` and `SoftwareSerial` folders of the [Trialcommand/ESP8266-Modbus-RTU-Master](https://github.com/Trialcommand/ESP8266-Modbus-RTU-Master) repository, copied as they are into the `libraries` folder (they are not in the Arduino library manager). **This** `SoftwareSerial` is required, not the one from the core: the Modbus library uses its 4-argument constructor. Modbus RTU on RX = GPIO13 (D7), TX = GPIO15 (D8), 9600 baud.

```bash
arduino-cli core install esp8266:esp8266@2.7.4 \
  --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli lib install "ArduinoJson@6.21.5" "NTPClient" "LiquidCrystal I2C"
arduino-cli compile -b esp8266:esp8266:nodemcuv2 .
```

## Repository layout

| Path | Content |
|------|---------|
| `bicoqueEVSE.ino` | Firmware (LCD menus, Modbus, WiFi, web server, API) |
| `lib/storage.h` | Reading / writing files on SPIFFS |
| `lib/wifi.h` | WiFi stack (network list, access point, scan and reconnection), shared with the other bicoque firmwares: the file must stay identical in every project |
| `web/` | Pages served by the station: `index.html`, `config.html`, `style.css` |
| `docs/wiring.png` | Wiring diagram |
| `bicoqueEVSE.ino.nodemcu.bin` | Latest built binary |

The other files of `web/` (Bootstrap, jQuery, FontAwesome) come from a first attempt and are no longer referenced by the pages.

## LCD screen troubleshooting

Screen backlit but empty: open `http://<station>/lcdtest` (not while charging, the test takes about 30 s). The report tells:

- whether each data wire reaches a powered module (a line staying at 0 = wire cut or badly plugged);
- which I2C addresses answer, and on which pins (address other than `0x27`, swapped SDA/SCL wires, wrong pins);
- if the module answers, a backlight blink and a test text to look at: good link but nothing readable = contrast to adjust (potentiometer on the back of the module).

## Known limits

- No authentication (see Security).
- Consumption is estimated, not measured.
- Failed Modbus reads are not told apart from a value of 0.
- While the LCD menu is open, the web server does not answer.
- The remote log (`log.php`) is sent in a blocking way: a slow server freezes the station for a few seconds.
- Each amperage change also writes the "power on" value of the EVSE (register 2000), which wears its EEPROM when settings change very often.
- The web page offers 6 to 32 A, the LCD menu 5 to 30 A.
- The firmware does not build with the ESP8266 core 3.x.

## Integration examples

### curl

```bash
# Station status
curl http://192.168.1.x/api/status

# Enable charging
curl -X POST http://192.168.1.x/api/status -d '{"action":"on"}'

# Set to 16A
curl -X POST http://192.168.1.x/api/power -d '{"action":16}'

# Full information
curl http://192.168.1.x/jsonInfo
```

### Home Assistant (rest_command)

```yaml
rest_command:
  evse_on:
    url: "http://192.168.1.x/api/status"
    method: POST
    content_type: "application/json"
    payload: '{"action": "on"}'

  evse_set_power:
    url: "http://192.168.1.x/api/power"
    method: POST
    content_type: "application/json"
    payload: '{"action": {{ amperage }}}'
```

## License

GNU General Public License v3.0 - see [LICENSE](LICENSE).
