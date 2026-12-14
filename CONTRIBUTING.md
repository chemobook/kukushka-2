# Contributing

## Branches and commits

- Keep `main` buildable and its CI checks passing.
- Use short, imperative commit messages, such as `add alarm snooze` or `fix panel gap`.
- Make one logical change per commit. Commit generated fonts and translation tables with their sources.

## Local build

Run these commands from the repository root. Replace `/dev/ttyACM0` with your StickS3 serial port.

```sh
source tools/idf-env.sh
idf.py -C firmware set-target esp32s3
idf.py -C firmware build
idf.py -C firmware -p /dev/ttyACM0 flash monitor
```

For a custom ESP-IDF installation, set `IDF_PATH` before sourcing the environment script.

## Tests

```sh
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure

python3 tools/gen_i18n.py
python3 tools/validate_i18n.py
```

## Code conventions

- Use `kk_i18n_get()` for on-device interface text and the web locale catalog for web interface text.
- Read the firmware version through `kk_version()`.
- Store credentials in NVS. Keep them out of source control, logs and screenshots.
- Hold `kk_display_lock()` when using LVGL outside its display task.
- Add services as components under `firmware/components/`. Keep service wiring in `firmware/main/`.
- Keep wake-word detection, digit glow, MTProto and Telegram channel reading outside the current firmware scope.

## Fonts

```sh
tools/fetch_fonts.sh  # Fetch Noto Sans SC if needed.
./tools/gen_fonts.sh
```

Commit the generated C sources so building the firmware does not require the font-generation tools or network access for fonts.

## Documentation

Update the documentation when behavior changes. See the [first implementation plan](docs/PLAN_SLICE_1.md), [web API reference](docs/API_WEB.md) and [architecture decision](docs/adr/ADR-0001-architecture.md).
