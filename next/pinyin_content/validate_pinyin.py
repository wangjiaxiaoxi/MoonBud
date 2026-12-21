"""Offline schema and child-facing pinyin starter regression checks."""
import argparse
import copy
import json
import unicodedata
from pathlib import Path

HERE = Path(__file__).resolve().parent
ORDER = [("a", "a"), ("o", "o"), ("e", "e"), ("i", "i"), ("u", "u"), ("v", "ü")]
SYLLABLES = ["lā", "bá", "mǎ", "dà", "chē", "é", "kě", "è", "jī", "lí", "mǐ", "lì",
             "zhū", "zhú", "tǔ", "tù", "xū", "yú", "nǚ", "lǜ"]
PITCHES = [[5, 5], [3, 5], [2, 1, 4], [5, 1]]
ACCENTS = ("\u0304", "\u0301", "\u030c", "\u0300")


def need(ok, message):
    if not ok:
        raise ValueError(message)


def validate(raw):
    need(raw["schema_version"] == 1, "Wrong schema version")
    need((raw["audio_kind"], raw["audio_sample_rate"], raw["audio_channels"], raw["audio_encoding"]) ==
         ("mandarin_spoken_word_in_context", 16000, 1, "s16le_pcm"), "Wrong audio contract")
    need([t["tone"] for t in raw["tones"]] == [1, 2, 3, 4], "Expected tones in order 1–4")
    need([t["pitch_levels"] for t in raw["tones"]] == PITCHES, "Wrong conceptual tone contours")
    need(all(t["label"] and t["cue"] for t in raw["tones"]), "Tone label missing")
    need([(f["key"], f["symbol"]) for f in raw["finals"]] == ORDER, "Wrong starter vowel list")
    found = set()
    examples = []
    for f in raw["finals"]:
        key, symbol = f["key"], f["symbol"]
        need(len(f["cards"]) == 4 and f["mouth_cue"], "Vowel must have four labeled tone cards")
        for tone, c in enumerate(f["cards"], 1):
            ident = key + str(tone)
            need(ident not in found and c["id"] == ident and c["tone"] == tone, "Wrong or repeated card ID")
            found.add(ident)
            expected = unicodedata.normalize("NFC", symbol + ACCENTS[tone - 1])
            need(c["marked"] == expected and len(c["marked"]) == 1, "Wrong marked vowel: " + ident)
            need(c["clip"] is None, "Unreviewed audio cannot appear in the starter manifest")
            e = c["example"]
            if key == "o":
                need(e is None, "Never use an unverified o carrier as isolated o")
                continue
            need(e is not None, "Missing word-in-context example: " + ident)
            nfd = unicodedata.normalize("NFD", e["syllable"])
            need(sum(nfd.count(a) for a in ACCENTS) == 1 and ACCENTS[tone - 1] in nfd,
                 "Wrong tone mark in carrier: " + ident)
            if key != "v":
                need(c["marked"] in e["syllable"], "Carrier does not match the final: " + ident)
            elif tone in (1, 2):
                need(e["note"] and "ü" in e["note"] and unicodedata.normalize("NFD", e["syllable"]).startswith(
                    ("xu", "yu")), "Contracted ü spelling requires explanation")
            else:
                need(e["note"] and c["marked"] in e["syllable"], "Preserved dots missing from carrier")
            focus = e["focus"]
            need(len(focus) == 1 and e["word"].count(focus) == 1 and focus in e["spoken_text"],
                 "Need a single highlighted Hanzi in written word and in original carrier phrase")
            need(all("\u4e00" <= ch <= "\u9fff" for ch in e["word"]), "Use a short Mandarin word")
            phrase = e["spoken_text"]
            need(3 <= len(phrase) <= 16 and phrase.endswith("。") and
                 all("\u4e00" <= ch <= "\u9fff" or ch in "。，、" for ch in phrase), "Phrases must be short and Chinese only")
            examples.append(e["syllable"])
    need(len(found) == 24 and examples == SYLLABLES, "Card count, review order, or example changed")
    return len(found), len(examples)


def negative_tests(raw):
    mutations = {
        "wrong i mark": lambda x: x["finals"][3]["cards"][0].update(marked="i"),
        "stripped umlaut": lambda x: x["finals"][5].update(symbol="u"),
        "unverified clip": lambda x: x["finals"][0]["cards"][0].update(clip="audio/a1.wav"),
        "overconfident o example": lambda x: x["finals"][1]["cards"][0].update(
            example=x["finals"][0]["cards"][0]["example"]),
        "flat third tone": lambda x: x["tones"][2].update(pitch_levels=[1, 1]),
        "tone mismatch": lambda x: x["finals"][4]["cards"][3]["example"].update(syllable="tū"),
    }
    for label, change in mutations.items():
        modified = copy.deepcopy(raw)
        change(modified)
        try:
            validate(modified)
        except ValueError:
            print("PASS rejects " + label)
        else:
            raise AssertionError("Invalid data accepted: " + label)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--negative", action="store_true")
    args = parser.parse_args()
    payload = (HERE / "pinyin.json").read_bytes()
    need(not payload.startswith(b"\xef\xbb\xbf") and payload.endswith(b"\n") and b"\r" not in payload, "Expected UTF-8 LF")
    raw = json.loads(payload.decode("utf-8"))
    cards, examples = validate(raw)
    print(f"PASS {cards} marked tone cards, {examples} Mandarin contexts, no enabled audio")
    if args.negative:
        negative_tests(raw)
