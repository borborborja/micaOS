"""Check watch UI glyph coverage and text that must fit in fixed spaces."""

import json
from pathlib import Path
import re


WATCH = Path(__file__).resolve().parents[1] / "HaloWatch"
ASSETS = (WATCH / "src/halo_assets.cpp").read_text(encoding="utf-8")
LITERAL = r'("(?:\\.|[^"\\])*")'
LOCALES = re.compile(r"\{\s*" + r"\s*,\s*".join([LITERAL] * 4) + r"\s*\}")


def locale_strings(source):
    return [tuple(map(json.loads, match)) for match in LOCALES.findall(source)]


def glyph_widths(font):
    codes = re.search(rf"{font}_codes\[\] = \{{([^}}]+)\}}", ASSETS)[1]
    glyphs = re.search(rf"{font}_glyphs\[\] = \{{(.+?)\n\}};", ASSETS, re.S)[1]
    advances = re.findall(r"\{\s*\d+,\s*\d+,\s*-?\d+,\s*-?\d+,\s*(\d+),", glyphs)
    codepoints = [int(code) for code in codes.split(",")]
    assert codepoints == sorted(set(codepoints)) and len(codepoints) == len(advances), font
    return {chr(code): int(advance) for code, advance in zip(codepoints, advances)}


def text_width(font, text):
    missing = set(text) - font.keys()
    assert not missing, f"Missing glyphs {sorted(missing)!r} in {text!r}"
    return sum(font[char] for char in text)


def check_fits(font, text, limit):
    pixels = text_width(font, text)
    assert pixels <= limit, f"{text!r} is {pixels}px wide (limit: {limit}px)"


def main():
    fonts = {name: glyph_widths(name) for name in ("t_title", "t24", "t20", "n48", "ic24", "ic32", "f_date", "w_hour")}
    sources = {path.name: path.read_text(encoding="utf-8") for path in WATCH.glob("*.h")}
    sources.update({p.name:p.read_text(encoding="utf-8") for p in (WATCH/"src").glob("*.cpp") if p.name!="halo_assets.cpp"})
    sources["HaloWatch.ino"] = (WATCH / "HaloWatch.ino").read_text(encoding="utf-8")
    for source in sources.values():
        for locales in locale_strings(source):
            formats = [re.findall(r"%(?:\d*\$)?0?\d*[sdiuf%]", text) for text in locales]
            assert all(fields == formats[0] for fields in formats), locales
            for text in locales:
                for name in ("t_title", "t24", "t20"):
                    text_width(fonts[name], text)

    entries = re.search(r"static const Entry ENTRIES\[\] = \{(.+?)\n\};", sources["HaloWatch.ino"], re.S)[1]
    for row in entries.splitlines():
        labels = locale_strings(row)
        if not labels:
            continue
        for titles in labels[:-1]:
            for text in titles:
                check_fits(fonts["t24"], text, 272)
        for text in labels[-1]:
            check_fits(fonts["t20"], text, 272)

    days, months = (locale_strings(re.search(rf"{name}\[\] = \{{(.+?)\n\}};", sources["face.h"], re.S)[1])
                    for name in ("WEEKDAY", "MONTH"))
    for day in days:
        for month in months:
            for day_text, month_text in zip(day, month):
                check_fits(fonts["f_date"], f"{day_text}, 28 {month_text}", 350)

    battery = {texts[0]: texts for texts in locale_strings(sources["battery.h"])}
    for status, duration in zip(battery["On battery for %s"], battery["less than a minute"]):
        check_fits(fonts["t20"], status % duration, 400)
    for hour in range(24):
        check_fits(fonts["w_hour"], f"{hour:02d}:00", 96)
    text_width(fonts["n48"], "0123456789.,:°%-")
    text_width(fonts["ic24"], "\uf00c\uf04b\uf04d\uf053\uf054\uf0ac\uf0c1\uf130\uf2ed"
             "\uf013\uf067\uf068\uf0e7\uf0f3\uf185\uf240")
    text_width(fonts["ic32"], "\uf186")
    print("Localized watch text fits and its glyphs are available.")


if __name__ == "__main__":
    main()
