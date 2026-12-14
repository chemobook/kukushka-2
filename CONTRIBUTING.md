# Участие в проекте

## Ветки и коммиты

- `main` — рабочая ветка, CI должен быть зелёным.
- Коммит: короткое императивное сообщение (`add alarm snooze`, `fix panel gap`).
- Один коммит — одна логическая правка; сгенерированные шрифты и каталоги
  строк коммитятся вместе с источником.

## Локальная сборка

```bash
source tools/idf-env.sh          # ESP-IDF 5.5.x
cd firmware
idf.py set-target esp32s3        # один раз
idf.py build
idf.py -p /dev/tty.usbmodem* flash monitor
```

Если IDF установлен в нестандартном месте — задайте `IDF_PATH` или
поправьте `tools/idf-env.sh`.

## Тесты

```bash
cmake -S tests/host -B build/host
cmake --build build/host
./build/host/kk_tests
./build/host/kk_content_backoff_tests
./build/host/kk_cache_policy_tests

python3 tools/gen_i18n.py
python3 tools/validate_i18n.py
```

## Правила кода

- Строки UI — только через `kk_i18n_get()`; хардкод запрещён.
- Версия прошивки — `kk_version()`, не литерал.
- Секреты — только NVS, никогда в git и логах.
- LVGL трогаем только под `kk_display_lock()`.
- Новый сервис — отдельный компонент в `firmware/components/`; `main`
  только связывает сервисы.
- Не включать wake word, тень/glow цифр, MTProto и чтение Telegram-каналов.

## Шрифты

```bash
tools/fetch_fonts.sh   # Noto Sans SC, если его нет
./tools/gen_fonts.sh   # пересобрать 4bpp шрифты
```

Сгенерированные `.c` коммитятся: сборка не должна зависеть от node и сети.

## Документация

Изменение поведения = изменение docs. Срез 1 описан в
[docs/PLAN_SLICE_1.md](docs/PLAN_SLICE_1.md), API — в
[docs/API_WEB.md](docs/API_WEB.md), архитектура — в
[docs/adr/ADR-0001-architecture.md](docs/adr/ADR-0001-architecture.md).
