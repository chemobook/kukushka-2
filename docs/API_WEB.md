# Web API v1 (срез 1)

Локальный HTTP API на устройстве. Без облака, без внешних CDN.
Базовый префикс: `/api/v1`. Все тела — JSON UTF-8, кроме `/screen`.
Ошибки: `{"error":"code","message":"human readable"}` + HTTP 4xx/5xx.

**Host:** `http://192.168.4.1` в AP-режиме, `http://kukushka.local` в домашней сети.

---

## Авторизация

API закрыт по умолчанию. Каждый запрос к `/api/v1/*` требует HTTP Basic auth:
имя пользователя любое (игнорируется), пароль — **пароль администратора**.
При неверном или отсутствующем пароле API возвращает `401`. Клиенты API
передают заголовок `Authorization` сразу, а веб-страница открывает форму ввода пароля.

```http
HTTP/1.1 401 Unauthorized

{"error":"unauthorized","message":"admin password required"}
```

```bash
curl -u admin:ПАРОЛЬ http://kukushka.local/api/v1/status
```

При первом включении устройство само генерирует случайный пароль администратора
(8 символов) и сохраняет его в NVS. Чтобы увидеть пароль, на экране времени
зажмите боковую кнопку примерно на секунду, чтобы открыть «Настройку».
Пароль никогда не пишется в лог и не отдаётся в анонимных ответах. Сменить его
можно через `POST /api/v1/admin/password`.

**Режим AP не освобождает от авторизации.** WPA2-ключ точки доступа знают все
рядом, поэтому API в AP-режиме защищён так же, как в домашней сети.

### Публичные и bootstrap-маршруты

| Маршрут | Доступ |
|---|---|
| `GET /api/v1/health` | публично |
| `GET /api/v1/version` | публично |
| `GET /api/v1/setup` | bootstrap: только пока `!setup_done` и режим AP/offline; без секретов |
| `POST /api/v1/wifi/scan` | bootstrap: только в том же окне |
| `POST /api/v1/setup/complete` | bootstrap: только в том же окне |
| все остальные `/api/v1/*` | Basic auth всегда, включая AP-режим |

Статика (`/`, `/setup`, `/app.js`, `/style.css`, `/clock_fonts.css`, `/display`,
`/favicon.ico`) публична. Bootstrap-окно нужно, чтобы мастер первого запуска
успел подключить домашнюю сеть до ввода пароля; оно закрывается навсегда после
`setup/complete`, после чего эти три маршрута тоже требуют пароль.

Секреты (`ap_password`, пароли Wi-Fi) не отдаются без авторизации: в анонимном
ответе `GET /api/v1/setup` поля `ap_password` нет, в `GET /api/v1/status` его
тоже нет (анонимный status вообще запрещён). `GET /api/v1/screen` защищён, чтобы
кадр экрана с паролем настройки нельзя было снять без входа.

Веб-интерфейс сам показывает диалог пароля при `401`, хранит пароль в
`sessionStorage` (только эта вкладка, до закрытия) и отправляет
`Authorization: Basic ...` в каждом запросе. Кнопка **Sign out** в шапке
очищает пароль; **Change password** на странице System меняет его на устройстве.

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
  "heap_free": 7944000,
  "heap_internal": 35000,       // свободная внутренняя RAM (не PSRAM)
  "psram_free": 7918000,
  "temp_c": 57.8,               // температура кристалла, °C, или null
  "wifi": {
    "mode": "apsta",              // "ap" | "sta" | "apsta"
    "state": "connecting",        // "ap" | "connecting" | "connected" | "offline"
    "ssid": "Home",               // текущая STA-сеть или null
    "ip": "192.168.1.50",         // STA IP или null
    "rssi": -62,                  // или null
    "ap_ssid": "Kukushka-1A2B",
    "ap_ip": "192.168.4.1",
    "ap_password": "a1b2c3d4",    // WPA2 AP-пароль; только при авторизации, иначе поля нет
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
  "brightness": 40,
  "theme": "crimson",
  "clock_format": 24,
  "clock_font": 3,
  "show_seconds": false,
  "show_date": true,
  "chime_enabled": true,
  "chime_volume": 45,
  "chime_sound": "six-pips",
  "ap_always": false
}
```
### `PATCH /api/v1/config`
Любое подмножество полей. Валидация: `lang` ∈ языки, `tz` ∈ список, `brightness` 0–100,
`theme` ∈ `crimson|amber|matrix|ice|red-led|mono`, `clock_format` ∈ `12|24`,
`chime_enabled` — bool, `chime_volume` 0–100. `chime_sound` пока только для чтения
(`six-pips`). Возвращает полный config.
Невалидное значение → `400 {"error":"invalid_value","message":"..."}`.
Смена `lang` применяется к устройству сразу.

`clock_font`: 0 — PT Sans Narrow, 1 — PT Sans, 2 — Roboto Condensed,
3 — Barlow Condensed. Яркость 0 выключает подсветку, 100 задаёт максимальный
уровень. Между ними прошивка применяет нелинейную шкалу для плавной регулировки
на низких значениях.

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
→ `{"ok":true,"state":"connecting"}`. Точка доступа остаётся доступной во время проверки.
В `GET /api/v1/status` поле `wifi.join_pending` показывает, что попытка продолжается.
Часы сохраняют новую сеть после получения IP-адреса. При отказе `wifi.join_error`
содержит причину, а часы возвращаются к ранее сохранённой сети, если она есть.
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

## Ежечасный сигнал

Шесть пипов BBC: 1000 Гц, пять по 100 мс и последний 500 мс, шаг 1 с.
Старт в `:00:00` локального времени; весь сигнал 5,5 с.

- `GET /api/v1/config` → `chime_enabled`, `chime_volume`, `chime_sound`
- `PATCH /api/v1/config` `{"chime_enabled":false}` или `{"chime_volume":60}`
- `POST /api/v1/chime/test` → `{"ok":true,"sound":"six-pips"}` — проиграть сейчас.
  Если аудио занято будильником или не инициализировано:
  `503 {"error":"audio_unavailable","message":"..."}`.

Выключенный сигнал не влияет на будильник. Громкость сигнала — отдельный gain
сэмплов; громкость будильника не меняется.

---

## Время

### `POST /api/v1/clock`
```json
{"epoch": 1765500000}
```
Устанавливает время вручную (AP-режим без интернета). → `{"ok":true}`.

---

## Калибровка экрана

### `GET /api/v1/display`
```json
{"mode":0,"invert":true,"bgr":false,"byte_swap":true,"gap_x":40,"gap_y":53}
```
`mode` 0…3 — четыре ориентации панели (MV+MX, MV+MY, MV, MV+MX+MY).
### `PATCH /api/v1/display`
Любое подмножество полей, применяется сразу и сохраняется в NVS.
`gap_x/gap_y` 0…100. Страница калибровки: `GET /display`. Маршрут защищён
паролем администратора; страница `/display` спрашивает его сама (пароль
хранится в `sessionStorage` вкладки).

## Telegram

### `GET /api/v1/telegram`
```json
{
  "enabled": true,
  "token_set": true,
  "token_hint": "…abcd",          // последние 4 символа, сам токен не отдаётся
  "allow": "example_user",
  "bg": "#1E9BD7",                // цвет поля сообщения
  "fg": "#FFFFFF",                // цвет текста сообщения
  "sound": true,                  // звук при новом сообщении
  "melody": 0,                    // 0 Telegram, 1 Gentle, 2 Ping
  "volume": 60,                   // 0..100
  "passes": 1,                    // 1..5 проходов сообщения
  "speed_pct": 100,               // 50..200% от стандартной быстрой прокрутки
  "text_px": 48,                  // размер текста 23, 36, 48 или 64 px
  "quiet_start": 0,               // час 0..23; равен quiet_end — тихие часы выключены
  "quiet_end": 0,
  "running": true,
  "connected": true,
  "bot": "example_clock_bot",
  "error": "",
  "unread": 2,
  "last": { "sender": "Demo", "text": "…", "epoch": 1797115980, "chat": 123456789 },
  "ignored": { "sender": "", "chat": 0 }
}
```
`connected` — последний `getMe`/`getUpdates` прошёл; по нему на часах горит значок.
`unread` — сколько сообщений лежит в очереди часов (до 10). Значок мигает, пока очередь не пуста.
`ignored` — последнее сообщение, отброшенное белым списком: его `chat` нужно добавить в `allow`.

### `PATCH /api/v1/telegram`
Любое подмножество `{"token", "clear_token", "allow", "enabled", "bg", "fg", "sound", "melody", "volume", "passes", "speed_pct", "text_px", "quiet_start", "quiet_end"}`.
`clear_token: true` стирает сохранённый токен (после этого можно вставить новый).
Токен сохраняется в NVS; в ответе только `token_hint`. Пустой `allow` игнорирует все сообщения.
Элементы списка — `@username` или числовой chat id. Цвета — строки `#RRGGBB`; тихие часы задаются
часами 0..23 и могут переходить через полночь (например, 22 → 8).

### `POST /api/v1/telegram/test`
Просит задачу опроса переподключиться сейчас; результат появляется в `GET /api/v1/telegram`.

### `POST /api/v1/telegram/sound`
Проигрывает выбранную мелодию уведомления на часах (кнопка **Test sound**). Мелодии — короткие
тоны с фиксированной частотой: `0` Telegram (880→1175 Гц), `1` Gentle (660→880 Гц), `2` Ping (1320 Гц).

### `POST /api/v1/telegram/message`
`{"sender": "Анна", "text": "Привет"}` — проиграть сообщение на часах без сохранения в очереди
(проверка вёрстки без ожидания настоящего сообщения).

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
Если устройство занято — ответ может задержаться до 100 мс. Это разовый снимок, а не видео:
веб-панель запрашивает кадр при открытии страницы, после сохранения настроек и по кнопке
**Refresh**. Не опрашивайте эндпоинт в цикле — каждый кадр это 64,8 КБ по Wi-Fi, копия
фреймбуфера и лишний нагрев платы.

---

## Мастер первого запуска

### `GET /api/v1/setup`
```json
{
  "needed": true,
  "completed": false,
  "ap_ssid": "Kukushka-1A2B",
  "ap_password": "a1b2c3d4",   // только при авторизации; в анонимном bootstrap-ответе поля нет
  "ap_ip": "192.168.4.1",
  "url": "http://192.168.4.1/setup",
  "steps": ["language","device","wifi","timezone"]
}
```
Доступ: bootstrap — только пока `!setup_done` и режим AP/offline; после настройки
и во всех остальных случаях требуется Basic auth.
### `POST /api/v1/setup/complete`
`{"lang":"en","device_name":"Kukushka","tz":"Europe/Moscow","wifi":{"ssid":"...","password":"..."}}`
Сохраняет параметры часов и запускает подключение к выбранной сети.
Ответ `{"ok":true,"state":"connecting","ip":null}` подтверждает начало попытки.
Поле `setup.completed` в `GET /api/v1/status` меняется после получения IP-адреса
и сохранения сети. Если Wi-Fi пропущен, мастер завершается сразу и возвращает
`{"ok":true,"state":"ap","ip":null}`.
Алиас `POST /api/v1/setup` вызывает тот же обработчик и имеет такой же доступ:
bootstrap-окно без пароля до завершения мастера, дальше — только с авторизацией.

---

## Система

- `GET /api/v1/health` → `{"ok":true}` (публично)
- `POST /api/v1/reboot` → `{"ok":true}` (перезагрузка через 300 мс)
- `POST /api/v1/factory_reset` → `{"ok":true}` (стирает NVS и перезагружается;
  после перезагрузки генерируется новый пароль администратора)
- `GET /api/v1/version` → `{"fw":"2.0.0","build":"2026-12-12","idf":"5.5.6","generation":"2.0"}` (публично)

### `POST /api/v1/admin/password`

Требует Basic auth. Меняет пароль администратора (он же пароль API).

```json
{"current": "старый-пароль", "new": "новый-пароль"}
```

- `current` должен совпадать с текущим паролем, иначе
  `403 {"error":"wrong_password","message":"current password is wrong"}`;
- `new` — 8…16 печатных ASCII-символов, иначе
  `400 {"error":"invalid_value",...}`;
- успех → `200 {"ok":true}`. Пароль не возвращается и не логируется.
  Другие устройства и вкладки продолжат использовать старый пароль, пока в них
  не введут новый.

---

## Коды ошибок

| code | HTTP | Значение |
|---|---|---|
| `unauthorized` | 401 | нет или неверный пароль администратора |
| `wrong_password` | 403 | неверный `current` при смене пароля |
| `bad_json` | 400 | тело не JSON |
| `invalid_value` | 400 | поле вне диапазона |
| `not_found` | 404 | нет ресурса |
| `wifi_scan_busy` | 409 | скан уже идёт |
| `wifi_connect_failed` | 400 | не удалось подключиться |
| `alarm_limit` | 409 | больше 16 будильников |
| `busy` | 503 | устройство занято |
| `internal` | 500 | внутренняя ошибка |

---

## Контент: новости, погода, валюты (срез 2)

### `GET /api/v1/content`
Текущий кэш и состояние фоновой загрузки.
```json
{
  "busy": false,
  "http_error": "",
  "news": {
    "updated": 1765500000,
    "error": null,
    "items": [
      {"title": "Headline text", "source": "hnrss.org", "link": "https://…", "published": 1765500000}
    ]
  },
  "weather": {
    "valid": true,
    "city": "Tbilisi",
    "lat": 41.6934,
    "lon": 44.8015,
    "units": "metric",
    "temp": 5.2,
    "feels": 3.1,
    "humidity": 81,
    "wind_kmh": 12.0,
    "code": 3,
    "updated": 1765500000,
    "daily": [
      {"date": "2026-12-12", "code": 3, "tmax": 7.0, "tmin": 1.0}
    ]
  },
  "fx": {
    "valid": true,
    "base": "USD",
    "updated": 1765500000,
    "rates": [
      {"pair": "USD/EUR", "rate": 0.9212, "change": 0.0012}
    ]
  }
}
```
`weather.valid=false` и `fx.valid=false` означают «данных ещё нет»; поля
`temp`, `rates` могут отсутствовать. `error` — последняя ошибка новостей.

### `GET /api/v1/content/config`
```json
{
  "news": {
    "profile": "en",
    "feeds": [{"url": "https://feeds.bbci.co.uk/news/world/rss.xml", "enabled": true}],
    "keywords": "",
    "stopwords": "",
    "interval_min": 48
  },
  "weather": {
    "city": "Tbilisi",
    "lat": 41.6934,
    "lon": 44.8015,
    "units": "metric",
    "interval_min": 30
  },
  "fx": {"base": "USD", "pairs": ["EUR", "CNY", "GEL"], "interval_min": 60},
  "ticker": {"enabled": true, "speed": 65, "first_speed": 130, "passes": 2, "gap_s": 0}
}
```

### Языки новостей и бегущая строка

Ответ `GET /content/config` содержит активный `news.profile` и доступные
`news.profiles`. Каждый профиль содержит до пяти слотов `feeds`. Поля
`preset_name` и `preset_url` указывают исходный вариант для восстановления.

При `PATCH /content/config` поле `news.profile` выбирает язык на часах.
Массив `news.feeds` обновляет только этот профиль. Каждый слот содержит `url`
и `enabled`. Пустой URL означает пустой слот. При обновлении со старой прошивки
сохранённые ленты доступны как `existing`.

В `ticker` поле `passes` задаёт от 1 до 5 проходов заголовка.
`first_speed` задаёт скорость первого прохода (10–240 px/с), `speed` задаёт
скорость следующих (10–120 px/с), `gap_s` задаёт паузу между заголовками
от 0 до 60 секунд. Действует общий лимит 30 заголовков за любые 24 часа.

| Язык | Ленты по умолчанию |
| --- | --- |
| English | [BBC News](https://feeds.bbci.co.uk/news/world/rss.xml), [The Guardian](https://www.theguardian.com/world/rss), [NPR](https://feeds.npr.org/1001/rss.xml), [Al Jazeera](https://www.aljazeera.com/xml/rss/all.xml), [ABC News](https://abcnews.com/abcnews/topstories) |
| Русский | [Lenta.ru](https://lenta.ru/rss), [Интерфакс](https://www.interfax.ru/rss), [Коммерсантъ — Главное](https://www.kommersant.ru/rss/main.xml), [Meduza — Новости](https://meduza.io/rss/news), [РИА Новости](https://ria.ru/export/rss2/archive/index.xml) |
| 中文 | [BBC 新闻中文](https://feeds.bbci.co.uk/zhongwen/trad/rss.xml), [纽约时报中文网](https://cn.nytimes.com/rss/), [RFI 法广](https://www.rfi.fr/cn/rss), [中国新闻网](https://www.chinanews.com.cn/rss/scroll-news.xml), [中央社 CNA](https://rss.cna.com.tw/rsscna/rss/intworld.xml) |
| Deutsch | [tagesschau](https://www.tagesschau.de/index~rss2.xml), [DER SPIEGEL](https://www.spiegel.de/schlagzeilen/index.rss), [DW Deutsch](https://rss.dw.com/rdf/rss-de-all), [ZEIT ONLINE](https://newsfeed.zeit.de/index), [Deutschlandfunk](https://www.deutschlandfunk.de/nachrichten-100.rss) |
| Filipino | [Bandera](https://bandera.inquirer.net/feed), [Bulgar](https://www.bulgaronline.com/blog-feed.xml), [Saksi Ngayon](https://saksingayon.com/feed/), [Radyo Pilipinas](https://radyopilipinas.ph/feed/), [Pinoy Weekly](https://pinoyweekly.org/feed/) |

### `PATCH /api/v1/content/config`
Любое подмножество. Возвращает полный конфиг.
Ограничения: до 5 лент на язык, URL `http(s)://…` ≤ 190 символов; `keywords/stopwords`
≤ 96 символов; `lat` −90…90, `lon` −180…180; `units` `metric|imperial`;
интервалы 5…1440 мин; `base` и `pairs` — 3 заглавные латинские буквы, до 6 пар;
`speed` 10…120 px/s. Невалидное значение → `400 invalid_value`.

### `POST /api/v1/content/refresh`
```json
{"what": "all"}
```
`what`: `all` | `news` | `weather` | `fx`. Ответ `{"ok":true}` сразу; загрузка
идёт в фоне, прогресс виден в `GET /api/v1/content` (`busy`).

---

## Статика и captive portal

- `/` → SPA (routes: `#/overview`, `#/setup`, `#/clock`, `#/alarms`, `#/network`, `#/system`).
- `/setup` → тот же SPA, открытый на мастере.
- Любой неизвестный путь в AP-режиме → `302` на `/setup` (captive portal).
- `/api/*` никогда не редиректится.
- Статика отдаётся предварительно сжатой: `Content-Encoding: gzip` и
  `Vary: Accept-Encoding`. Файлы сжимаются на этапе сборки прошивки
  (`gzip -9 -n`), поэтому в flash лежит только сжатая форма. Браузеры
  распаковывают автоматически; для `curl` нужен `--compressed` (иначе тело
  будет gzip-потоком). Ассеты публичны: авторизация нужна только для
  `/api/v1/*`.
