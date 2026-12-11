# Web API v1 (срез 1)

Локальный HTTP API на устройстве. Без облака, без внешних CDN.
Базовый префикс: `/api/v1`. Все тела — JSON UTF-8, кроме `/screen`.
Ошибки: `{"error":"code","message":"human readable"}` + HTTP 4xx/5xx.

**Host:** `http://192.168.4.1` в AP-режиме, `http://kukushka.local` в домашней сети.
В AP-режиме авторизация не требуется; API отвечает только из доверенных подсетей.

---

## Состояние и конфиг

### `GET /api/v1/status`
```json
{
  "fw": "2.0.0",
  "build": "2026-12-12",
  "generation": "2.0",
  "device_name": "Kukushka",
  "lang": "en",
  "uptime_s": 412,
  "heap_free": 183000,
  "psram_free": 7340000,
  "wifi": {
    "mode": "apsta",              // "ap" | "sta" | "apsta"
    "state": "connecting",        // "ap" | "connecting" | "connected" | "offline"
    "ssid": "Home",               // текущая STA-сеть или null
    "ip": "192.168.1.50",         // STA IP или null
    "rssi": -62,                  // или null
    "ap_ssid": "Kukushka-1A2B",
    "ap_ip": "192.168.4.1",
    "ap_password": "a1b2c3d4",    // WPA2 AP-пароль (для мастера)
    "ap_clients": 0
  },
  "time": {
    "epoch": 1765500000,
    "hhmm": "23:57",
    "hms": "23:57:05",
    "date_iso": "2026-12-12",
    "weekday": 6,                 // 0=Sun .. 6=Sat
    "tz": "Europe/Moscow",
    "synced": true
  },
  "alarms": {
    "count": 2,
    "next": { "id": 1, "hour": 7, "minute": 30, "label": "Wake", "in_s": 3600 }
  },
  "ringing": null,                // или {"alarm_id":1,"label":"Wake","snoozed":false}
  "setup": { "needed": true, "completed": false }
}
```

### `GET /api/v1/config`
```json
{
  "device_name": "Kukushka",
  "lang": "en",
  "tz": "Europe/Moscow",
  "brightness": 70,
  "theme": "crimson",
  "clock_format": 24,
  "show_seconds": false,
  "show_date": true,
  "ap_always": false
}
```
### `PATCH /api/v1/config`
Любое подмножество полей. Валидация: `lang` ∈ языки, `tz` ∈ список, `brightness` 0–100,
`theme` ∈ `crimson|amber|matrix|ice`, `clock_format` ∈ `12|24`. Возвращает полный config.
Невалидное значение → `400 {"error":"invalid_value","message":"..."}`.
Смена `lang` применяется к устройству сразу.

### `GET /api/v1/languages`
```json
{"default":"en","items":[
  {"code":"en","name":"English"},
  {"code":"ru","name":"Русский"},
  {"code":"de","name":"Deutsch"},
  {"code":"zh-Hans","name":"简体中文"},
  {"code":"es","name":"Español"},
  {"code":"fil","name":"Filipino"}
]}
```

### `GET /api/v1/timezones`
```json
{"items":[{"id":"Europe/Moscow","label":"Moscow","offset_min":180,"offset":"UTC+3"}, ...]}
```
Минимум: UTC, Europe/London, Europe/Berlin, Europe/Paris, Europe/Moscow,
Europe/Kyiv, Asia/Tbilisi, Asia/Almaty, Asia/Tokyo, Asia/Shanghai, Asia/Singapore,
Asia/Manila, America/New_York, America/Los_Angeles, America/Sao_Paulo, Australia/Sydney.

---

## Wi-Fi

### `GET /api/v1/wifi/networks`
Результат последнего сканирования (может быть пустым).
### `POST /api/v1/wifi/scan`
Запускает скан (блокирующий, до 6 с), возвращает:
```json
{"networks":[{"ssid":"Home","rssi":-50,"auth":true,"channel":6}, ...]}
```
Сортировка по RSSI убыванию, дубликаты SSID схлопнуты (сильнейший).

### `POST /api/v1/wifi/connect`
```json
{"ssid":"Home","password":"secret"}
```
→ `{"ok":true,"state":"connecting"}`. Устройство подключается, AP остаётся доступным
до успеха. Ошибка → `400 {"error":"wifi_connect_failed","message":"..."}`.
### `POST /api/v1/wifi/disconnect` → `{"ok":true,"state":"ap"}`

---

## Будильники

Модель:
```json
{
  "id": 3,
  "hour": 7,
  "minute": 30,
  "days": [1,2,3,4,5],     // 0=Sun..6=Sat; пустой массив = одноразовый
  "label": "Wake",
  "enabled": true,
  "snooze_min": 5,
  "melody": 0,
  "one_shot": false
}
```

- `GET /api/v1/alarms` → `{"alarms":[...]}` (сортировка по времени)
- `POST /api/v1/alarms` → `201` + созданный будильник (id назначает устройство)
- `PATCH /api/v1/alarms/{id}` → обновлённый будильник
- `DELETE /api/v1/alarms/{id}` → `{"ok":true}`
- `POST /api/v1/alarms/{id}/test` → `{"ok":true}` — позвонить сейчас
- `POST /api/v1/alarms/{id}/snooze` `{"minutes":5}` → `{"ok":true}`
- `POST /api/v1/alarms/{id}/stop` → `{"ok":true}`
- `POST /api/v1/alarms/stop` → остановить любой текущий звонок

Ограничения: максимум 16 будильников, `label` ≤ 24 символов, `hour` 0–23,
`minute` 0–59, `snooze_min` 1–30. `id` — целое 1..255.

---

## Время

### `POST /api/v1/clock`
```json
{"epoch": 1765500000}
```
Устанавливает время вручную (AP-режим без интернета). → `{"ok":true}`.

---

## Экран

### `GET /api/v1/screen`
Сырой кадр текущего экрана: 240×135, **RGB565 little-endian**, 64 800 байт.
Заголовки: `X-Screen-Width: 240`, `X-Screen-Height: 135`, `X-Screen-Format: rgb565le`.
Кэш: `Cache-Control: no-store`.
JS-декодер для canvas:
```js
const d = new Uint16Array(await r.arrayBuffer()); // LE на x86/ARM браузера
const img = ctx.createImageData(240,135);
for (let i=0;i<d.length;i++){
  const v=d[i];
  img.data[i*4+0]=((v>>11)&31)*255/31;
  img.data[i*4+1]=((v>>5)&63)*255/63;
  img.data[i*4+2]=(v&31)*255/31;
  img.data[i*4+3]=255;
}
ctx.putImageData(img,0,0);
```
Если устройство занято — ответ может задержаться до 100 мс; повторный запрос раз в 1 с.

---

## Мастер первого запуска

### `GET /api/v1/setup`
```json
{
  "needed": true,
  "completed": false,
  "ap_ssid": "Kukushka-1A2B",
  "ap_password": "a1b2c3d4",
  "ap_ip": "192.168.4.1",
  "url": "http://192.168.4.1/setup",
  "steps": ["language","device","wifi","timezone"]
}
```
### `POST /api/v1/setup/complete`
`{"lang":"en","device_name":"Kukushka","tz":"Europe/Moscow","wifi":{"ssid":"...","password":"..."}}`
Выполняет шаги атомарно: сохраняет конфиг, подключает Wi-Fi, помечает setup завершённым.
→ `{"ok":true,"state":"connecting","ip":null}`.
Если Wi-Fi не задан — `{"ok":true,"state":"ap"}`.

---

## Система

- `GET /api/v1/health` → `{"ok":true}`
- `POST /api/v1/reboot` → `{"ok":true}` (перезагрузка через 300 мс)
- `POST /api/v1/factory_reset` → `{"ok":true}` (стирает NVS и перезагружается)
- `GET /api/v1/version` → `{"fw":"2.0.0","build":"2026-12-12","idf":"5.5.6","generation":"2.0"}`

---

## Коды ошибок

| code | HTTP | Значение |
|---|---|---|
| `bad_json` | 400 | тело не JSON |
| `invalid_value` | 400 | поле вне диапазона |
| `not_found` | 404 | нет ресурса |
| `wifi_scan_busy` | 409 | скан уже идёт |
| `wifi_connect_failed` | 400 | не удалось подключиться |
| `alarm_limit` | 409 | больше 16 будильников |
| `busy` | 503 | устройство занято |
| `internal` | 500 | внутренняя ошибка |

---

## Статика и captive portal

- `/` → SPA (routes: `#/overview`, `#/setup`, `#/clock`, `#/alarms`, `#/network`, `#/system`).
- `/setup` → тот же SPA, открытый на мастере.
- Любой неизвестный путь в AP-режиме → `302` на `/setup` (captive portal).
- `/api/*` никогда не редиректится.
