"""Check or create MoonBud's pinned supplemental glyph catalog (no audio)."""
import argparse
import hashlib
import json
import re
from pathlib import Path
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
SOURCE = HERE / ".build" / "Unihan-17.0.0.zip"
OUTPUT = HERE / "supplemental_hanzi.tsv"
OLD_CARDS = HERE.parent / "assets" / "lessons.json"
SOURCE_SHA256 = "f7a48b2b545acfaa77b2d607ae28747404ce02baefee16396c5d2d7a8ef34b5e"
OLD_ORDER_SHA256 = "2301dd0a094b8e436ee3dec0c06277575859ad814572d820dea2e8029715a0a0"
HEADER = "id\thanzi\n"

# Original, intentionally familiar examples first. Each band is 20 glyphs
# and is an optional browsing group, not a mastery/age level.
EVERYDAY = (
    ("衣食住行", "衣帽袜裤裙衫穿脱洗刷脸脚碗筷勺锅桌椅房楼"),
    ("吃吃喝喝", "吃喝饱饿甜酸咸香味汤粥茶油盐糖肉饼糕麦冰"),
    ("动一动", "走跑跳爬飞游踢拍摇抱坐站躺伸弯推拉拿放追"),
    ("学习与玩", "学校字画纸本读写数算问答想说听看见玩唱跟"),
    ("家人与时间", "我你他她们爷姐哥弟妹叔姨早晚今明昨周岁时"),
    ("感受和比较", "笑哭乐爱怕急忙静安好谢请对快慢轻重新旧暖"),
)

# Single-character exclusion from the automatically ranked reference set.
# Not a general content filter; the table never teaches senses or phrases.
AVOID = set("死杀奸淫嫖赌贼毒凶裸屌暴殴尸戮屠刑狱囚毙妓鬼魔妖枪炮弹炸烟血癌疫")

# Ambiguity regression examples, not card fields or voice commands.
NO_DEFAULT_PRONUNCIATION = {
    "行": ("行走", "银行"),
    "乐": ("快乐", "音乐"),
}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def read_property(archive, member, prop):
    with archive.open(member) as stream:
        for raw_line in stream:
            line = raw_line.decode("utf-8").strip()
            if not line or line.startswith("#"):
                continue
            cp, key, value = line.split("\t")
            if key == prop:
                yield chr(int(cp[2:], 16)), value


def sha(data):
    return hashlib.sha256(data).hexdigest()


def catalog():
    need(sha(SOURCE.read_bytes()) == SOURCE_SHA256, "Unexpected Unicode 17.0.0 archive")
    old = [c["glyph"] for c in json.loads(OLD_CARDS.read_text(encoding="utf-8"))["cards"]]
    need(len(old) == len(set(old)) == 120, "The original series must have 120 unique glyphs")
    need(sha("".join(old).encode("utf-8")) == OLD_ORDER_SHA256, "Original card IDs have changed")
    with ZipFile(SOURCE) as archive:
        level1 = {}
        for char, value in read_property(archive, "Unihan_OtherMappings.txt", "kTGH"):
            year, idx = value.split(":")
            if year == "2013" and 1 <= int(idx) <= 3500:
                level1[char] = int(idx)
        need(sorted(level1.values()) == list(range(1, 3501)), "Level 1 mapping is incomplete")
        freq = {}
        for char, value in read_property(archive, "Unihan_Readings.txt", "kHanyuPinlu"):
            # Only retain numeric counts, never import an inferred pronunciation.
            counts = re.findall(r"\(([0-9]+)\)", value)
            need(len(counts) == len(value.split()), "Unexpected frequency format")
            freq[char] = sum(map(int, counts))
    for label, glyphs in EVERYDAY:
        need(len(glyphs) == len(set(glyphs)) == 20, label + ": expected 20 distinct glyphs")
    early = list("".join(glyphs for _, glyphs in EVERYDAY))
    early_set = set(early)
    need(len(early_set) == 120, "Duplicate glyph in daily groups")
    need(not (early_set & set(old)), "Overlap with original rich cards")
    need(early_set <= level1.keys(), "Outside level 1: {}".format(" ".join(sorted(early_set - level1.keys()))))
    need(not (early_set & AVOID), "Daily group conflicts with excluded reference glyphs")
    blocked = set(old) | early_set | AVOID
    ranked = sorted(
        (char for char in level1 if char not in blocked and freq.get(char, 0) > 0),
        key=lambda char: (-freq[char], level1[char]),
    )
    need(len(ranked) >= 760, "Insufficient common glyphs with corpus counts")
    ref = ranked[:760]
    extra = early + ref
    all_glyphs = old + extra
    need(len(all_glyphs) == len(set(all_glyphs)) == 1000, "Catalog must contain 1000 unique glyphs")
    need(all(len(c) == 1 and "\u4e00" <= c <= "\u9fff" for c in all_glyphs), "Expected one basic Han glyph per entry")
    need(set(all_glyphs) <= level1.keys(), "Every entry must be in the Level 1 common set")
    need(NO_DEFAULT_PRONUNCIATION.keys() <= set(extra), "Missing polyphone QA glyph")
    data = (HEADER + "".join(f"{i}\t{char}\n" for i, char in enumerate(extra, 120))).encode("utf-8")
    return data, {glyph: i for i, glyph in enumerate(all_glyphs)}


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--write", action="store_true", help="create missing TSV; never overwrite an existing catalog")
    mode.add_argument("--check", action="store_true", help="check the exact supplied TSV bytes (default)")
    args = cli.parse_args()
    data, ids = catalog()
    if args.write and not OUTPUT.exists():
        with OUTPUT.open("xb") as stream:
            stream.write(data)
    need(OUTPUT.read_bytes() == data, "Supplemental TSV does not match pinned input and rules")
    # Independently verify the shipped wire format, including the boundary IDs.
    plain = OUTPUT.read_bytes().decode("utf-8")
    need(plain.endswith("\n") and "\r" not in plain, "Expected UTF-8/LF TSV")
    lines = plain.splitlines()
    need(len(lines) == 881 and lines[0] == "id\thanzi", "Header or row count mismatch")
    for i, line in enumerate(lines[1:], 120):
        fields = line.split("\t")
        need(len(fields) == 2 and fields[0] == str(i) and ids.get(fields[1]) == i, f"Invalid record {i}")
    for glyph, contexts in NO_DEFAULT_PRONUNCIATION.items():
        need(all(glyph in context and len(context) > 1 for context in contexts), "Malformed QA example")
        need(len(lines[ids[glyph] - 119].split("\t")) == 2, "A glyph must not imply a reading")
    print(f"PASS 1000 unique Level 1 glyphs, 120 fixed rich + 120 daily + 760 reference. TSV SHA-256: {sha(data)}")
    print("Polyphone glyph IDs without pronunciation metadata: " +
          ", ".join(f"U+{ord(c):04X}={ids[c]}" for c in NO_DEFAULT_PRONUNCIATION))


if __name__ == "__main__":
    main()
