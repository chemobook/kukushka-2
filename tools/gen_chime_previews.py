#!/usr/bin/env python3
"""Render audition previews for the hourly chime presets.

The clock will replace the cuckoo with a short hourly signal. This script
synthesises the candidate presets with the same pipeline the firmware uses
(24 kHz, 16-bit, mono, sine/piezo-style tones) and writes a small local player
next to the WAV files.

    python3 tools/gen_chime_previews.py

Output: docs/assets/hourly-beeps/
    *.wav             one file per preset, plus 00-all-presets.wav
    player.html       self-contained player (audio embedded as data URIs)
    manifest.json     machine-readable catalog for the firmware/web UI
   00-all-presets.mp3  optional, when ffmpeg is installed

No third-party Python packages are required; ffmpeg is optional.
"""
from __future__ import annotations

import array
import base64
import html
import json
import math
import pathlib
import shutil
import subprocess
import sys
import wave
from dataclasses import dataclass, field

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "assets" / "hourly-beeps"

RATE = 24000
PEAK = 0.85
EDGE_MS = 2.0  # click-free attack/release on every note


@dataclass(frozen=True)
class Note:
    """One sound event. freq == 0 is a rest."""

    freq: float = 0.0
    ms: int = 0
    amp: float = 0.85
    timbre: str = "sine"  # sine | bell
    decay: float = 0.0  # bell only: e-folding time, seconds
    gap_ms: int = 0


@dataclass(frozen=True)
class Preset:
    id: str
    name: str
    name_en: str
    origin: str
    family: str
    pattern: str
    desc: str
    notes: list[Note] = field(default_factory=list)
    recommended: bool = False


def tone(freq, ms, amp=0.85, timbre="sine", decay=0.0, gap_ms=0):
    return Note(freq=freq, ms=ms, amp=amp, timbre=timbre, decay=decay, gap_ms=gap_ms)


def rest(ms):
    return Note(gap_ms=ms)


PRESETS: list[Preset] = [
    Preset(
        id="casio-double",
        name="Casio: двойной писк",
        name_en="Casio double beep",
        origin="Casio F-91W, hourly time signal",
        family="Электронные часы",
        pattern="4096 Гц · 55 мс ×2 · пауза 65 мс",
        desc=(
            "Самый узнаваемый писк электронных часов. Резкий, короткий, "
            "сразу слышно. На маленьком динамике StickS3 4 кГц звучат звонко — "
            "ночью лучше не на полной громкости."
        ),
        notes=[
            tone(4096, 55, 0.9, "sine"),
            rest(65),
            tone(4096, 55, 0.9, "sine"),
        ],
    ),
    Preset(
        id="single-pip",
        name="Один пип",
        name_en="Single pip",
        origin="Timex/Citizen digital, типовой hourly chime",
        family="Электронные часы",
        pattern="1760 Гц · 130 мс",
        desc=(
            "Минимальный сигнал: одно короткое касание, не привлекает "
            "внимания. Хорош, если часы стоят на рабочем столе."
        ),
        notes=[tone(1760, 130, 0.9)],
    ),
    Preset(
        id="double-soft",
        name="Двойной мягкий",
        name_en="Soft double beep",
        origin="Типовой цифровой hourly chime",
        family="Электронные часы",
        pattern="1760 Гц · 90 мс ×2 · пауза 120 мс",
        desc=(
            "Два мягких писка ниже по частоте: слышно, но не режет слух. "
            "Самый безопасный кандидат на сигнал по умолчанию."
        ),
        notes=[
            tone(1760, 90, 0.9),
            rest(120),
            tone(1760, 90, 0.9),
        ],
    ),
    Preset(
        id="triple-beep",
        name="Тройной писк",
        name_en="Triple beep",
        origin="Спортивные часы и фитнес-трекеры",
        family="Электронные часы",
        pattern="2637 Гц · 55 мс ×3 · пауза 65 мс",
        desc=(
            "Энергичное «бип-бип-бип», как у Garmin/Polar. Заметно, "
            "но весь сигнал короче секунды."
        ),
        notes=[
            tone(2637, 55, 0.9),
            rest(65),
            tone(2637, 55, 0.9),
            rest(65),
            tone(2637, 55, 0.9),
        ],
    ),
    Preset(
        id="rising-triad",
        name="Восходящий",
        name_en="Rising triad",
        origin="Уведомления современных гаджетов",
        family="Уведомление",
        pattern="C6–E6–G6 (1047/1319/1568 Гц) · 95 мс ×3",
        desc=(
            "Три ноты вверх — дружелюбно и не похоже на будильник. "
            "Хорошо для дневного сигнала, но заметнее простого пипа."
        ),
        notes=[
            tone(1046.5, 95, 0.85),
            rest(30),
            tone(1318.5, 95, 0.85),
            rest(30),
            tone(1568.0, 110, 0.85),
        ],
    ),
    Preset(
        id="counting",
        name="Счётный: N писков",
        name_en="Counting pips",
        origin="По мотивам кукушки и ship's bells",
        family="Счёт часа",
        pattern="2093 Гц · 110 мс · N = час (1–12) · пауза 200 мс",
        desc=(
            "Заменяет кукушку по смыслу: три часа — три писка. В превью "
            "показаны 3 часа. На 12:00 сигнал длится около 3,5 с, поэтому "
            "для ночи его стоит ограничивать тихими часами."
        ),
        notes=[
            tone(2093, 110, 0.85),
            rest(200),
            tone(2093, 110, 0.85),
            rest(200),
            tone(2093, 110, 0.85),
        ],
    ),
    Preset(
        id="six-pips",
        name="Шесть пипов (BBC)",
        name_en="Six pips",
        origin="Greenwich Time Signal / BBC",
        family="Точное время",
        pattern="1000 Гц · 6 пипов с шагом 1 с, последний 500 мс",
        desc=(
            "Эталонный сигнал точного времени: строгий, «радиоточка». "
            "Самый длинный вариант (5,5 с) и самый официальный по характеру."
        ),
        notes=[
            tone(1000, 100, 0.8),
            rest(900),
            tone(1000, 100, 0.8),
            rest(900),
            tone(1000, 100, 0.8),
            rest(900),
            tone(1000, 100, 0.8),
            rest(900),
            tone(1000, 100, 0.8),
            rest(900),
            tone(1000, 500, 0.8),
        ],
        recommended=True,
    ),
    Preset(
        id="pin-pon",
        name="Пин-пон",
        name_en="Pin-pon",
        origin="Японские дверные звонки и настенные часы",
        family="Мягкий звон",
        pattern="E6 → C6 (1319/1047 Гц) · 480/620 мс, затухание",
        desc=(
            "Две колокольчиковые ноты, мягкое «пин-пон». Уже не писк, "
            "а деликатный звон; приятен вечером и в тихой комнате."
        ),
        notes=[
            tone(1318.5, 480, 0.8, "bell", decay=0.22),
            rest(70),
            tone(1046.5, 620, 0.85, "bell", decay=0.28),
        ],
    ),
    Preset(
        id="soft-bell",
        name="Колокольчик",
        name_en="Soft bell",
        origin="Apple Watch Chimes (Bells)",
        family="Мягкий звон",
        pattern="C6 (1047 Гц) · 1,6 с, обертоны и затухание",
        desc=(
            "Один мягкий удар колокольчика. Самый тихий по характеру; "
            "легко пропустить, если в комнате шумно."
        ),
        notes=[tone(1046.5, 1600, 0.9, "bell", decay=0.55)],
    ),
]

BELL_PARTIALS = [(1.0, 1.0), (2.0, 0.32), (2.76, 0.16), (5.4, 0.07)]


def _edge(t: float, n: int) -> float:
    """Short attack/release so no note starts or stops with a click."""
    attack = EDGE_MS / 1000.0
    release = EDGE_MS / 1000.0
    total = n / RATE
    env = 1.0
    if t < attack:
        env = t / attack
    if total - t < release:
        env = min(env, max(0.0, (total - t) / release))
    return env


def render_note(note: Note) -> list[float]:
    n = max(1, round(RATE * note.ms / 1000))
    out: list[float] = []
    for i in range(n):
        t = i / RATE
        env = _edge(t, n)
        if note.timbre == "bell":
            value = 0.0
            decay = note.decay or 0.25
            for ratio, level in BELL_PARTIALS:
                freq = note.freq * ratio
                if freq >= RATE / 2:
                    continue
                # higher partials die away faster
                tau = decay / (1.0 + 0.55 * (ratio - 1.0))
                value += level * math.exp(-t / tau) * math.sin(2 * math.pi * freq * t)
            value *= env * note.amp
        else:
            value = math.sin(2 * math.pi * note.freq * t) * env * note.amp
        out.append(value)
    return out


def render_preset(preset: Preset) -> list[float]:
    samples: list[float] = []
    for note in preset.notes:
        if note.freq > 0:
            samples.extend(render_note(note))
        if note.gap_ms:
            samples.extend([0.0] * round(RATE * note.gap_ms / 1000))
    peak = max((abs(s) for s in samples), default=0.0)
    if peak:
        samples = [s * (PEAK / peak) for s in samples]
    # Guarantee a clean start/end even after normalisation.
    fade = round(RATE * 0.002)
    for i in range(min(fade, len(samples))):
        samples[i] *= i / fade
        samples[-1 - i] *= i / fade
    return samples


def write_wav(path: pathlib.Path, samples: list[float]) -> None:
    pcm = array.array("h", (int(max(-1.0, min(1.0, s)) * 32767) for s in samples))
    if sys.byteorder == "big":
        pcm.byteswap()
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(RATE)
        wav.writeframes(pcm.tobytes())


def duration_ms(samples: list[float]) -> int:
    return round(len(samples) * 1000 / RATE)


def wav_data_uri(path: pathlib.Path) -> str:
    return "data:audio/wav;base64," + base64.b64encode(path.read_bytes()).decode("ascii")


def render_html(rendered: list[tuple[Preset, str, int, str]]) -> str:
    cards = []
    for index, (preset, filename, ms, uri) in enumerate(rendered, start=1):
        badge = (
            '<span class="badge rec">выбран для прошивки</span>'
            if preset.recommended
            else ""
        )
        cards.append(
            f"""
      <article class="card" data-id="{html.escape(preset.id)}">
        <div class="num">{index:02d}</div>
        <div class="card-main">
          <div class="title-row">
            <h2>{html.escape(preset.name)}</h2>
            <span class="family">{html.escape(preset.family)}</span>
            {badge}
          </div>
          <div class="origin">{html.escape(preset.origin)} · <span class="en">{html.escape(preset.name_en)}</span></div>
          <p>{html.escape(preset.desc)}</p>
          <div class="meta"><code>{html.escape(preset.pattern)}</code><span>{ms / 1000:.2f} с</span></div>
        </div>
        <div class="player">
          <audio controls preload="metadata" aria-label="{html.escape(preset.name)}" src="{uri}"></audio>
        </div>
      </article>"""
        )

    return f"""<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Кукушка 2.0 — Ежечасный Сигнал</title>
<style>
  :root {{
    --bg: #070707; --panel: #101010; --line: #242424; --text: #f2f2f2;
    --muted: #8f8f8f; --accent: #ff3b34; --accent-soft: #2a0f0e;
  }}
  * {{ box-sizing: border-box; }}
  body {{
    margin: 0; background: var(--bg); color: var(--text);
    font: 15px/1.5 -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
  }}
  .wrap {{ max-width: 880px; margin: 0 auto; padding: 40px 20px 72px; }}
  .eyebrow {{ color: var(--accent); text-transform: uppercase; letter-spacing: .14em; font-size: 11px; font-weight: 700; }}
  h1 {{ font-size: 30px; line-height: 1.15; margin: 8px 0 10px; }}
  .sub {{ color: var(--muted); max-width: 650px; margin: 0 0 22px; }}
  .toolbar {{ display: flex; gap: 10px; align-items: center; margin: 0 0 26px; flex-wrap: wrap; }}
  button {{
    appearance: none; border: 1px solid var(--line); background: var(--panel); color: var(--text);
    border-radius: 8px; padding: 9px 14px; font: inherit; font-weight: 600; cursor: pointer;
  }}
  button:hover {{ border-color: #444; }}
  button.primary {{ background: var(--accent); border-color: var(--accent); color: #fff; }}
  .hint {{ color: var(--muted); font-size: 13px; }}
  .card {{
    display: grid; grid-template-columns: 42px 1fr 230px; gap: 16px;
    background: var(--panel); border: 1px solid var(--line); border-radius: 14px;
    padding: 18px; margin-bottom: 12px; transition: border-color .15s, background .15s;
  }}
  .card.playing {{ border-color: var(--accent); background: #150c0b; }}
  .num {{ color: var(--accent); font: 700 12px/1.6 ui-monospace, monospace; }}
  .title-row {{ display: flex; align-items: baseline; gap: 9px; flex-wrap: wrap; }}
  h2 {{ font-size: 17px; margin: 0; }}
  .family {{ color: var(--muted); font-size: 12px; border: 1px solid var(--line); border-radius: 99px; padding: 1px 8px; }}
  .badge.rec {{ color: var(--accent); background: var(--accent-soft); border: 1px solid #4a1714; border-radius: 99px; padding: 1px 8px; font-size: 11px; }}
  .origin {{ color: var(--muted); font-size: 12px; margin-top: 3px; }}
  .en {{ opacity: .65; }}
  .card p {{ margin: 8px 0 10px; color: #c9c9c9; font-size: 13.5px; }}
  .meta {{ display: flex; gap: 12px; align-items: center; color: var(--muted); font-size: 12px; flex-wrap: wrap; }}
  code {{ font: 12px/1.45 ui-monospace, SFMono-Regular, Menlo, monospace; color: #ddd; background: #171717; border: 1px solid #222; border-radius: 6px; padding: 2px 6px; }}
  .player {{ align-self: center; }}
  audio {{ width: 100%; height: 36px; }}
  .foot {{ margin-top: 28px; padding-top: 18px; border-top: 1px solid var(--line); color: var(--muted); font-size: 12.5px; }}
  .foot b {{ color: #ddd; }}
  @media (max-width: 720px) {{
    .card {{ grid-template-columns: 28px 1fr; }}
    .player {{ grid-column: 2; }}
  }}
</style>
</head>
<body>
<div class="wrap">
  <div class="eyebrow">Kukushka 2.0 · звук</div>
  <h1>Ежечасный Сигнал</h1>
  <p class="sub">Девять вариантов, которые встречаются в настоящих часах — от писка Casio до шести пипов BBC. В прошивку выбран «Шесть пипов (BBC)»; остальные оставлены для будущих пресетов. Все превью синтезированы так же, как играет прошивка: 24 кГц, 16 бит, моно.</p>
  <div class="toolbar">
    <button class="primary" id="play-all" type="button">▶ Прослушать все</button>
    <button id="stop-all" type="button">■ Стоп</button>
    <span class="hint">1,2 с паузы между вариантами</span>
  </div>
  {''.join(cards)}
  <div class="foot">
    <b>Оговорка.</b> Это превью на динамиках ноутбука. На StickS3 звук будет тише и суше: 4 кГц — звонче, 1–2 кГц — мягче. Громкость сигнала в прошивке будет отдельной от будильника, плюс тихие часы.<br>
    Сгенерировано <code>tools/gen_chime_previews.py</code>; параметры каждого варианта — в <code>manifest.json</code>.
  </div>
</div>
<script>
  const audios = Array.from(document.querySelectorAll('audio'));
  const cards = new Map(Array.from(document.querySelectorAll('.card')).map(c => [c.dataset.id, c]));
  let token = 0;
  function stopAll() {{
    token++;
    audios.forEach(a => {{ a.pause(); a.currentTime = 0; }});
    cards.forEach(c => c.classList.remove('playing'));
  }}
  document.getElementById('stop-all').addEventListener('click', stopAll);
  document.getElementById('play-all').addEventListener('click', async () => {{
    stopAll();
    const my = ++token;
    for (const a of audios) {{
      if (my !== token) return;
      const card = a.closest('.card');
      card.classList.add('playing');
      try {{
        await new Promise((resolve) => {{
          const done = () => {{ a.removeEventListener('ended', done); a.removeEventListener('pause', done); a.removeEventListener('error', done); resolve(); }};
          a.addEventListener('ended', done);
          a.addEventListener('pause', done);
          a.addEventListener('error', done);
          a.play().catch(done);
        }});
      }} catch (e) {{ /* keep going */ }}
      card.classList.remove('playing');
      if (my !== token) return;
      await new Promise(r => setTimeout(r, 1200));
    }}
  }});
  audios.forEach(a => {{
    a.addEventListener('play', () => {{
      audios.forEach(other => {{ if (other !== a) {{ other.pause(); other.currentTime = 0; }} }});
      cards.forEach(c => c.classList.remove('playing'));
      a.closest('.card').classList.add('playing');
    }});
    a.addEventListener('ended', () => a.closest('.card').classList.remove('playing'));
  }});
</script>
</body>
</html>
"""


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    rendered: list[tuple[Preset, str, int, str]] = []
    manifest = []

    for preset in PRESETS:
        samples = render_preset(preset)
        filename = f"{len(rendered) + 1:02d}-{preset.id}.wav"
        write_wav(OUT / filename, samples)
        ms = duration_ms(samples)
        rendered.append((preset, filename, ms, wav_data_uri(OUT / filename)))
        manifest.append(
            {
                "id": preset.id,
                "file": filename,
                "name": preset.name,
                "name_en": preset.name_en,
                "family": preset.family,
                "origin": preset.origin,
                "pattern": preset.pattern,
                "duration_ms": ms,
                "recommended": preset.recommended,
                "events": [
                    {
                        "freq_hz": n.freq,
                        "ms": n.ms,
                        "amp": n.amp,
                        "timbre": n.timbre,
                        "decay_s": n.decay,
                        "gap_ms": n.gap_ms,
                    }
                    for n in preset.notes
                ],
            }
        )
        print(f"wrote {filename:28s} {ms:5d} ms")

    # One continuous file: easy to audition in any player.
    gap = [0.0] * round(RATE * 1.2)
    combined: list[float] = [0.0] * round(RATE * 0.4)
    for preset, _filename, _ms, _uri in rendered:
        combined.extend(render_preset(preset))
        combined.extend(gap)
    write_wav(OUT / "00-all-presets.wav", combined)
    print(f"wrote 00-all-presets.wav        {duration_ms(combined):5d} ms")

    (OUT / "player.html").write_text(render_html(rendered), encoding="utf-8")
    (OUT / "manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    if shutil.which("ffmpeg"):
        subprocess.run(
            [
                "ffmpeg", "-y", "-v", "error",
                "-i", str(OUT / "00-all-presets.wav"),
                "-codec:a", "libmp3lame", "-b:a", "128k",
                str(OUT / "00-all-presets.mp3"),
            ],
            check=True,
        )
        print("wrote 00-all-presets.mp3")
    else:
        print("ffmpeg not found; skipped 00-all-presets.mp3")
    print(f"wrote player.html, manifest.json -> {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
