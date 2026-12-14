#!/usr/bin/env python3
"""Select GB2312 Han and the Big5 common-character block for news headlines."""
characters = set("　、。〈〉《》「」『』【】〔〕！＃％＆（）＋，－．／：；？")
for encoding, leads, trails in (
    ("gb2312", range(0xB0, 0xF8), range(0xA1, 0xFF)),
    ("big5", range(0xA4, 0xC7), (*range(0x40, 0x7F), *range(0xA1, 0xFF))),
):
    for lead in leads:
        for trail in trails:
            characters.update(bytes([lead, trail]).decode(encoding, errors="ignore"))
print("".join(sorted(characters)))
