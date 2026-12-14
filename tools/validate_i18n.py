#!/usr/bin/env python3
"""Validate the on-device i18n catalogs against en.json (source of truth).

Checks per locale:
  * JSON parses, no duplicate keys, no empty/whitespace-only strings
  * identical key set to en.json (meta + strings, no missing/extra keys)
  * same set/count of {placeholder} tokens per key as the English value
  * no string longer than MAX_LEN chars (date.pattern exempt)
  * meta.code / meta.name match the expected locale table
  * brand rules: boot.brand "Kukushka" everywhere but ru -> "Кукушка";
    status.brand "KUKUSHKA" everywhere but ru -> "КУКУШКА"
  * uppercase house style for Latin/Cyrillic locales (boot.brand and
    date.pattern exempt); zh-Hans is exempt
  * date.pattern renders the expected sample date

Exit code 0 when every locale passes, 1 otherwise.
"""

from __future__ import annotations

import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
I18N_DIR = ROOT / "firmware" / "i18n"
SOURCE = I18N_DIR / "en.json"
MAX_LEN = 28
SOFT_LEN = 22  # clock.* / setup.* strings should stay this short

# en first: it is validated like any other catalog (against itself) so the
# script asserts all six files in the delivery.
LOCALES = [
    ("en", "English"),
    ("ru", "Русский"),
    ("de", "Deutsch"),
    ("zh-Hans", "简体中文"),
    ("es", "Español"),
    ("fil", "Filipino"),
]

TOKEN_RE = re.compile(r"\{([a-z_]+)\}")
VERSION_TOKEN_RE = re.compile(r"v\{version\}")  # 'v' before {version} is required
LOWER_RE = re.compile(r"[a-zà-öø-ÿа-яё]")

# Expected sample rendering of date.pattern: (weekday_idx, day, month_idx, result)
DATE_SAMPLES = {
    "en": (6, 12, 11, "SAT, 12 DEC"),
    "ru": (6, 12, 11, "СБ, 12 ДЕК"),
    "de": (6, 12, 11, "SA, 12. DEZ"),
    "es": (6, 12, 11, "SÁB, 12 DIC"),
    "fil": (6, 12, 11, "SAB, 12 DIS"),
    "zh-Hans": (6, 12, 11, "周六, 12月12日"),
}


class DupKey(Exception):
    pass


def no_dupes(pairs):
    seen = set()
    for key, _ in pairs:
        if key in seen:
            raise DupKey(key)
        seen.add(key)
    return dict(pairs)


def load(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=no_dupes)


@dataclass
class LocaleResult:
    code: str
    ok: bool = False
    n_keys: int = 0
    ph_errors: int = 0
    empty_errors: int = 0
    long_errors: int = 0
    other_errors: int = 0
    date_sample: str = "-"
    soft_long: list[str] = field(default_factory=list)


def main() -> int:
    errors: list[str] = []
    results: list[LocaleResult] = []

    try:
        en = load(SOURCE)
    except (OSError, ValueError) as exc:
        print(f"FATAL: cannot read {SOURCE.name}: {exc}")
        return 1

    en_strings: dict[str, str] = en["strings"]
    en_meta_keys = set(en["meta"])

    for code, expected_name in LOCALES:
        res = LocaleResult(code=code)
        results.append(res)
        label = f"{code}.json"
        path = I18N_DIR / f"{code}.json"

        def fail(msg: str, kind: str = "other") -> None:
            setattr(res, f"{kind}_errors", getattr(res, f"{kind}_errors") + 1)
            errors.append(f"{label}: {msg}")

        if not path.exists():
            fail("missing file")
            continue
        try:
            doc = load(path)
        except (OSError, ValueError) as exc:
            fail(f"json: {exc}")
            continue

        if set(doc) != {"meta", "strings"}:
            fail(f"top-level keys {sorted(doc)} != ['meta','strings']")
            continue

        meta, strings = doc["meta"], doc["strings"]
        res.n_keys = len(strings)

        if set(meta) != en_meta_keys:
            fail(f"meta keys {sorted(meta)} != {sorted(en_meta_keys)}")
        if meta.get("code") != code:
            fail(f"meta.code {meta.get('code')!r} != {code!r}")
        if meta.get("name") != expected_name:
            fail(f"meta.name {meta.get('name')!r} != {expected_name!r}")

        missing = sorted(set(en_strings) - set(strings))
        extra = sorted(set(strings) - set(en_strings))
        if missing:
            fail(f"missing keys {missing}")
        if extra:
            fail(f"extra keys {extra}")

        if "boot.brand" in strings:
            want = "Кукушка" if code == "ru" else "Kukushka"
            if strings["boot.brand"] != want:
                fail(f"boot.brand {strings['boot.brand']!r} != {want!r}")
            if "2.0" in strings["boot.brand"]:
                fail("boot.brand must not contain '2.0'")
        if "status.brand" in strings:
            want = "КУКУШКА" if code == "ru" else "KUKUSHKA"
            if strings["status.brand"] != want:
                fail(f"status.brand {strings['status.brand']!r} != {want!r}")

        for key, en_val in en_strings.items():
            val = strings.get(key)
            if val is None:
                continue
            if not isinstance(val, str):
                fail(f"{key}: value is not a string")
                continue
            if not val.strip():
                fail(f"{key}: empty string", kind="empty")
                continue
            if val != val.strip():
                fail(f"{key}: leading/trailing whitespace")
            if key != "date.pattern" and len(val) > MAX_LEN:
                fail(f"{key}: {len(val)} chars > {MAX_LEN} ({val!r})", kind="long")
            if len(val) > SOFT_LEN and key.split(".")[0] in {"clock", "setup"}:
                res.soft_long.append(f"{key}={len(val)}")

            en_tokens, tr_tokens = sorted(TOKEN_RE.findall(en_val)), sorted(TOKEN_RE.findall(val))
            if en_tokens != tr_tokens:
                fail(f"{key}: placeholders {tr_tokens} != en {en_tokens}", kind="ph")
            else:
                for token in set(en_tokens):
                    if val.count("{" + token + "}") != en_val.count("{" + token + "}"):
                        fail(f"{key}: {{{token}}} count mismatch", kind="ph")

            if code != "zh-Hans" and key not in {"boot.brand", "date.pattern"} and "://" not in val:
                # placeholders are lowercase by spec, and boot.firmware must keep
                # the literal 'v' of "v{version}" - exclude both from the check
                candidate = TOKEN_RE.sub("", VERSION_TOKEN_RE.sub("{version}", val))
                if LOWER_RE.search(candidate):
                    fail(f"{key}: not uppercase: {val!r}")

        if "date.pattern" in strings:
            wd, day, mon, expected = DATE_SAMPLES[code]
            try:
                sample = (
                    strings["date.pattern"]
                    .replace("{weekday}", strings[f"weekday.short.{wd}"])
                    .replace("{day}", str(day))
                    .replace("{month}", strings[f"month.short.{mon}"])
                )
            except KeyError as exc:
                fail(f"date.pattern render missing key {exc}")
                sample = "<error>"
            res.date_sample = sample
            if sample != expected:
                fail(f"date.pattern renders {sample!r}, expected {expected!r}")

        for idx in range(7):
            if f"weekday.short.{idx}" not in strings:
                fail(f"missing weekday.short.{idx}")
        for idx in range(12):
            if f"month.short.{idx}" not in strings:
                fail(f"missing month.short.{idx}")

        res.ok = (
            res.ph_errors == 0
            and res.empty_errors == 0
            and res.long_errors == 0
            and res.other_errors == 0
        )

    # ---------------- summary table ----------------
    print()
    print(f"i18n validation - {len(LOCALES)} catalogs, source of truth "
          f"firmware/i18n/en.json ({len(en_strings)} keys)")
    print(f"limit: {MAX_LEN} chars max (date.pattern exempt); soft {SOFT_LEN} for clock.*/setup.*")
    print()
    header = (
        f"{'locale':<9}{'keys':>5}{'phErr':>7}{'empty':>7}{'long>28':>9}"
        f"{'other':>7}  {'date pattern sample':<22}result"
    )
    print(header)
    print("-" * len(header))
    for res in results:
        print(
            f"{res.code:<9}{res.n_keys:>5}{res.ph_errors:>7}{res.empty_errors:>7}"
            f"{res.long_errors:>9}{res.other_errors:>7}  {res.date_sample:<22}"
            f"{'PASS' if res.ok else 'FAIL'}"
        )

    for res in results:
        if res.soft_long:
            print(f"\nnote  {res.code}: clock/setup strings over {SOFT_LEN} chars -> "
                  + ", ".join(res.soft_long))

    passed = sum(1 for r in results if r.ok)
    print(f"\n{passed}/{len(results)} locales PASS")

    if errors:
        print(f"\n{len(errors)} FAILURE(S):")
        for err in errors:
            print(f"  - {err}")
        return 1

    print("All 6 catalogs valid: same keys, same placeholders, no empty/overlong strings.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
