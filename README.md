# Кукушка (Kukushka)

Настольные часы, RSS-ридер, погода, будильник и голосовой терминал на M5Stack StickS3. GitHub-репозиторий: [chemobook/kukushka-2](https://github.com/chemobook/kukushka-2).

> **Статус:** вертикальный срез 1 реализован — `boot → часы 23:57 → AP/веб-настройка → будильник`.
> Прошивка собирается, host-тесты зелёные. Проверка на реальном StickS3 ещё не проводилась
> (нет устройства в окружении) — см. [отчёт среза](docs/SLICE-1-REPORT.md).

## Быстрый старт

```bash
# 1. ESP-IDF 5.5.x
source tools/idf-env.sh

# 2. Сборка
cd firmware
idf.py set-target esp32s3     # один раз
idf.py build

# 3. Прошивка и монитор
idf.py -p /dev/tty.usbmodem* flash monitor
```

Тесты и каталоги строк:

```bash
cmake -S tests/host -B build/host && cmake --build build/host && ./build/host/kk_tests
python3 tools/gen_i18n.py && python3 tools/validate_i18n.py
```

Требования: ESP-IDF ≥ 5.5, Python 3.10+, Node.js только для пересборки шрифтов и
локального мока веб-интерфейса. Сгенерированные шрифты лежат в репозитории.

## Что уже работает

| Блок | Срез 1 |
|---|---|
| Экран | ST7789P3 240×135 landscape, PM1 power, PWM-подсветка |
| Boot | `Kukushka 2.0` / `Кукушка 2.0`, версия из сборки, линия по ширине текста, 2 с |
| Часы | 4 цифры 88 px PT Sans Narrow 700, 4bpp, без тени; дата, день недели, ближайший будильник, 12/24, секунды (опция) |
| Время | SNTP, POSIX TZ, 16 часовых поясов, снимок epoch в NVS |
| Сеть | SoftAP `Kukushka-XXXX` (WPA2), STA, scan, reconnect, mDNS `kukushka.local`, captive DNS |
| Веб | мастер первого запуска, статус, живое превью 240×135, типографика, будильники, сеть, система |
| Будильники | до 16, дни недели, метки, вкл/выкл, snooze, одноразовые, NVS |
| Звук | ES8311 + I2S, тон с нарастанием громкости |
| Языки | en (default), ru, de, zh-Hans, es, fil; CJK-подмножество шрифта |
| Тесты | host-тесты логики будильника, валидация 6 каталогов, CI |

![Часы 23:57](docs/assets/clock-240x135.png)

*Референс-рендер 240×135 (×3): те же шрифты, цвета и сетка, что в прошивке.
Реальный экран использует LVGL 4bpp.*

![Boot](docs/assets/boot-240x135.png)

## Веб-интерфейс

![Веб: обзор](docs/assets/web-desktop-overview.png)

![Веб: будильники](docs/assets/web-desktop-alarms.png)

Мобильный мастер:

<img src="docs/assets/web-mobile-setup.png" alt="Веб: мастер настройки" width="320">

## Структура репозитория

```
.
├── firmware/                  ESP-IDF проект
│   ├── main/                  app_main, порядок запуска сервисов
│   ├── components/
│   │   ├── kk_board/          пины StickS3, PM1, ST7789P3, подсветка, кнопки
│   │   ├── kk_display/        порт LVGL, flush, lock, shadow-фреймбуфер
│   │   ├── kk_settings/       NVS-настройки
│   │   ├── kk_i18n/           каталог строк + сгенерированные таблицы
│   │   ├── kk_fonts/          сгенерированные 4bpp шрифты
│   │   ├── kk_clock/          время, TZ, SNTP, форматирование
│   │   ├── kk_alarm/          модель, расписание, snooze
│   │   ├── kk_net/            AP/STA, scan, mDNS, captive DNS
│   │   ├── kk_web/            HTTP, REST API, встроенная статика
│   │   ├── kk_ui/             boot, clock, alarms, setup, ring overlay
│   │   ├── kk_audio/          ES8311/I2S, тон будильника
│   │   └── kk_version/        версия и дата сборки
│   ├── web/                   SPA (встраивается через target_add_binary_data)
│   ├── i18n/                  JSON-каталоги строк (источник правды)
│   └── fonts/                 TTF (OFL) + сгенерированные шрифты
├── docs/                      ТЗ, планы, API, ADR, отчёт
├── mockups/                   эскизы 240×135
├── tests/host/                нативные тесты логики
├── tools/                     gen_fonts.sh, gen_i18n.py, mock-сервер, превью
└── .github/workflows/ci.yml   сборка + тесты
```

## Документы

- [План среза 1](docs/PLAN_SLICE_1.md) — работы, решения, отклонения.
- [Отчёт среза 1](docs/SLICE-1-REPORT.md) — что проверено и что осталось.
- [API веб-интерфейса](docs/API_WEB.md) — REST v1.
- [ADR-0001](docs/adr/ADR-0001-architecture.md) — почему ESP-IDF 5.5 + LVGL 8.3.
- [Сводное ТЗ](docs/PRODUCT_REQUIREMENTS.md) — требования и ID.
- [Карта функций](docs/FEATURE_MAP.md) — полный состав.
- [Handoff](docs/HANDOFF.md) — точка входа для новой сессии.
- [Бэклог](docs/TASK_BACKLOG.md) — задачи M0–M10.
- [Типографика](docs/TYPOGRAPHY.md), [локализация](docs/LOCALIZATION.md).
- [XiaoZhi](docs/XIAOZHI_INTEGRATION.md), [Telegram](docs/TELEGRAM_DIRECT_MODE.md), [BYOB](docs/BYOB_SETUP.md).

## Эскизы

- [Все экраны StickS3](mockups/01-screens.png) — 9 состояний.
- [Веб-интерфейс, desktop](mockups/02-web-desktop.png), [mobile](mockups/03-web-mobile.png).
- [Гладкие цифры](mockups/06-smooth-type.png), [веб: типографика](mockups/07-web-typography.png).
- [Boot](mockups/08-boot.png), [QR/привязка](mockups/09-pairing.png).

## Ограничения среза

- Wake word не используется — только PTT (в срезе 1 голосового цикла ещё нет).
- Telegram — только личка и `/say`, позже; MTProto и чтение каналов не входят.
- Оплаты нет.
- TODO следующего этапа: RSS/погода/валюты, TTS и «ку-ку», Telegram, XiaoZhi как
  voice/MCP-модуль, OTA, QR на экране.

## Лицензия

MIT — см. [LICENSE](LICENSE). Шрифты — SIL OFL 1.1, см. `firmware/fonts/src/OFL-*.txt`.
