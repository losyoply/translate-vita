#!/usr/bin/env python3
"""Generate candidate PCSG00491 charset from standard JIS X 0208 order.

The range offsets were established by visual checks; no game font bytes
or script assets are embedded. Unverified trailing slots are excluded.
"""
import argparse
from pathlib import Path


def make_map():
    jis = []
    for row in range(0xA1, 0xFF):
        for cell in range(0xA1, 0xFF):
            try:
                jis.append(ord(bytes((row, cell)).decode("euc_jp")))
            except UnicodeDecodeError:
                pass
    assert jis[0x20C] == ord("亜")
    values = [jis[i + (0 if i < 0x92 else 1 if i < 0x1EB else 33)]
              for i in range(0xDC3)]
    for i, char in [(0x13b,"ス"),(0x156,"ピ"),(0x1b,"ー"),(0x14b,"ド"),
                    (0x121,"を"),(0xcde,"落"),(0xf7,"と"),(0xe6,"し"),
                    (0xee,"た"),(0x119,"り"),(0xf9,"な"),(0xd3,"い"),
                    (0x1eb,"亜"),(0x780,"心"),(0xdc2,"倔")]:
        assert values[i] == ord(char), (i,char)
    return ("#ifndef VT_STRIDE_GLYPH_MAP_H\n#define VT_STRIDE_GLYPH_MAP_H\n"
            "static const uint16_t vt_stride_map[]={\n"+
            "\n".join(",".join(f"0x{x:04x}" for x in values[i:i+12])+","
                      for i in range(0,len(values),12))+"\n};\n#endif\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", required=True, type=Path)
    a = p.parse_args()
    a.out.write_text(make_map(), encoding="ascii")
