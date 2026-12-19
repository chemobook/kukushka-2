# Kukushka 2.0

Kukushka is desk-clock firmware for the **M5Stack StickS3**. It shows the time, alarms, RSS headlines, weather, exchange rates and Telegram messages. The clock serves its own settings page over Wi-Fi.

**[Install firmware 2.0.24 over USB](https://chemobook.github.io/kukushka-2/)** · [Release downloads](https://github.com/chemobook/kukushka-2/releases/latest) · [Screenshots](docs/assets/en/)

![Clock face in English on the M5Stack StickS3](docs/assets/en/device-clock.png)

*Captured on a StickS3 running Kukushka 2.0.24. See the [full device gallery](docs/assets/en/).*

**Web interface:** [Display settings](docs/assets/en/web-display.png) · [Feeds](docs/assets/en/web-feeds.png) · [Telegram](docs/assets/en/web-telegram.png)

## Getting started

1. Open the [USB installer](https://chemobook.github.io/kukushka-2/) in desktop Chrome or Edge. Connect your StickS3 with a USB-C data cable and follow the installation prompts.
2. Use the network name, password or QR code shown on the clock to join its setup Wi-Fi. Open `http://192.168.4.1`. The clock shows the admin password on its Setup screen: from the time screen, hold the side button to open Setup, then press the front button to move to the password page.
3. Choose your home Wi-Fi and time zone. After setup, open `http://kukushka.local` or the IP address shown on the clock.

The clock and web interface start in English. In the web interface, choose **System → Language settings → Русский** to switch both to Russian.

## Features

| Feature | What you can configure |
| --- | --- |
| Clock | Six display themes, four typefaces, 12/24-hour time, date, optional seconds and battery status. |
| Alarms | Up to 16 alarms with one-time and recurring schedules, labels and snooze. An optional hourly signal plays six pips. |
| RSS/Atom | Edit and enable feeds by language, filter headlines, and adjust ticker speed, repeats and pauses. The ticker shows up to 30 new headlines in a rolling 24-hour window. |
| Weather and rates | Current conditions, a three-day forecast, currency rates and selected cryptocurrency pairs. |
| Telegram | Connect your own bot and choose allowed senders, message speed, repeats, text size, colors, sound and quiet hours. Messages scroll across the clock, then the regular display returns. |
| Local setup | Wi-Fi setup by QR code, password-protected web settings, on-demand display snapshots and a display calibration page at `/display`. |

The side button cycles through the device screens. The front button advances pages on screens such as setup and rates. After one minute without input, the device returns to the clock.

## Battery and power

The StickS3 has a small built-in battery, so Kukushka is designed as a desk clock that lives on USB power. On battery it saves power in three ways:

- **Screen sleep.** After one minute without a button press, the backlight turns off and the panel sleeps. Any button wakes it; that press does nothing else. Alarms, Telegram messages, settings saves and plugging in USB also wake the screen. On USB power the screen stays on.
- **Audio off when silent.** The codec, I2S bus and speaker amplifier only power up while a sound plays. This also lets the CPU drop to 80 MHz between frames.
- **Setup network closes.** The setup Wi-Fi closes two minutes after the clock joins your home network, so the radio can use modem sleep. It comes back automatically if the home network is lost. To keep it open, send `PATCH /api/v1/config` with `{"ap_always": true}` (see [API](docs/API_WEB.md)).

Expect several hours on battery with the screen asleep, not days. Wi-Fi stays connected for Telegram and the web page, and that is the largest remaining load.

## Build and test

Use ESP-IDF **5.5.6**. Activate it with its `export.sh`, or use `source tools/idf-env.sh` with a supported local installation. Replace `/dev/ttyACM0` with your StickS3 serial port.

```sh
idf.py -C firmware build
idf.py -C firmware -p /dev/ttyACM0 flash monitor
```

To flash from the release USB archive, extract it and run this command from its directory:

```sh
esptool.py --chip esp32s3 --port /dev/ttyACM0 write_flash @flash_args
```

```sh
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
python3 tools/gen_i18n.py
python3 tools/validate_i18n.py
```

## Project layout

- [`firmware/`](firmware/) — ESP-IDF firmware, LVGL screens, fonts, translation catalogs and the embedded web interface.
- [`site/`](site/) — GitHub Pages USB installer.
- [`tests/host/`](tests/host/) — native logic tests.
- [`docs/`](docs/) — API reference, architecture decisions and hardware verification notes. Some development notes are in Russian.

## License

The project is [MIT-licensed](LICENSE). Bundled fonts are distributed under the SIL Open Font License. See the license files in [`firmware/fonts/src/`](firmware/fonts/src/).
