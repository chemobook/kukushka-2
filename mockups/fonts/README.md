# Шрифты для макетов

Скачаны с Google Fonts, лицензия **SIL Open Font License 1.1**.

| Файл | Семейство | Начертание | Источник |
|---|---|---|---|
| `PTSansNarrow-Regular.ttf` | PT Sans Narrow | 400 | https://fonts.google.com/specimen/PT+Sans+Narrow |
| `PTSansNarrow-Bold.ttf` | PT Sans Narrow | 700 | https://fonts.google.com/specimen/PT+Sans+Narrow |
| `RobotoCondensed-Regular.ttf` | Roboto Condensed | 400 | https://fonts.google.com/specimen/Roboto+Condensed |
| `RobotoCondensed-SemiBold.ttf` | Roboto Condensed | 600 | https://fonts.google.com/specimen/Roboto+Condensed |
| `FiraSansCondensed-Regular.ttf` | Fira Sans Condensed | 400 | https://fonts.google.com/specimen/Fira+Sans+Condensed |
| `FiraSansCondensed-SemiBold.ttf` | Fira Sans Condensed | 600 | https://fonts.google.com/specimen/Fira+Sans+Condensed |

Лицензии: `OFL-*.txt`.

## Для прошивки

- Конвертировать в LVGL через `lv_font_conv`.
- Часы: только `0-9`, `:` — минимальный subset, 4bpp.
- Тикер: кириллица + латиница + нужная пунктуация.
- Китайский: отдельный CJK fallback (не эти файлы).
- Не грузить все шрифты одновременно: держать выбранный в PSRAM, остальные — во flash.
