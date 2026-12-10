#!/usr/bin/env python3
"""Enrich quran.json with Bangla and transliteration data.

Fetches, per surah, the Bangla translation (bn.bengali) and the English
transliteration (en.transliteration) from the AlQuran Cloud API, and the
Bangla tafsir Ahsanul Bayaan (resource 165) from the Quran.com API v4.
The Bangla-script transliteration is generated from the Arabic text.
An English tafsir cache (Tazkirul Quran, resource 817, one request per
ayah because the bulk endpoint does not return it) is merged when the
file given by --en-tafsir-cache holds all 6236 ayahs.

Each ayah keeps its id, sura, aya and Arabic text, and gains:
  translations:     en-khattab (already bundled) and bn-bengali
  transliterations: en-transliteration and bn-transliteration (generated)
  definitions:      bn tafsir, and en tafsir when the cache is complete
Arabic-only translations and definitions are dropped: a reader who does
not read Arabic gains nothing from them, and they double the file size.

Fetches are cached under --cache-dir, so a re-run only merges.
"""
import argparse
import html
import json
import os
import re
import sys
import time
import unicodedata
import urllib.request

TAG = re.compile(r"<[^>]*>")


def strip_html(text):
    text = TAG.sub(" ", text or "")
    text = html.unescape(text)
    return re.sub(r"\s+", " ", text).strip()


# --- Arabic (uthmani, fully vocalised) to Bengali-script pronunciation ---

CONSONANTS = {
    "ب": "ব", "ت": "ত", "ث": "স", "ج": "জ", "ح": "হ", "خ": "খ",
    "د": "দ", "ذ": "য", "ر": "র", "ز": "য", "س": "স", "ش": "শ",
    "ص": "স", "ض": "দ", "ط": "ত", "ظ": "য", "غ": "গ", "ف": "ফ",
    "ق": "ক", "ك": "ক", "ل": "ল", "م": "ম", "ن": "ন", "ه": "হ",
    "ة": "হ", "پ": "প",
}
FATHA, KASRA, DAMMA = "َ", "ِ", "ُ"
TANWIN = {"ً": "ান", "ٌ": "ুন", "ٍ": "িন"}
VOWEL_SIGNS = {FATHA: "া", KASRA: "ি", DAMMA: "ু"}
INDEPENDENT = {FATHA: "আ", KASRA: "ই", DAMMA: "উ"}
SUKOON = "ْ"
SHADDA = "ّ"
DAGGER = "ٰ"
# Quranic annotation marks that carry no sound of their own here.
IGNORE = set("۞۩ۖۗۘۙۚۛۜ۝ۭۮۯ۔؀؁" + "".join(chr(c) for c in range(0x06DF, 0x06E9)) + "ـ﴾﴿ﰀﰁﰂﰃﰄﰅﰆﰇﰈﰉﰊﰋﰌﰍﰎﰏﰐﰑﰒﰓﰔﰕﰖﰗﰘﰙﰚﰛﰜﰝﰞﰟﰪﰫﰬﰭﰮﰯ")


def _tokens(word):
    """Split a word into (letter, [marks...]) pairs."""
    out = []
    for ch in word:
        if ch in IGNORE or ch.isspace():
            continue
        if out and unicodedata.category(ch) in ("Mn", "Me"):
            out[-1][1].append(ch)
        else:
            out.append([ch, []])
    return out


def bengali_transliteration(text):
    words = []
    for word in text.split():
        tokens = _tokens(word)
        pieces = []  # (bengali consonant or "", vowel key or None)
        i = 0
        while i < len(tokens):
            letter, marks = tokens[i]
            # A bare consonant before its own doubled (shadda) form merges
            # into it: in ٱللَّهِ the sukoon laam is the shadda's first half.
            if i + 1 < len(tokens) and tokens[i + 1][0] == letter and SHADDA in tokens[i + 1][1] \
                    and not any(m in VOWEL_SIGNS or m in TANWIN or m == SHADDA for m in marks):
                i += 1
                continue
            tanwin = next((m for m in marks if m in TANWIN), None)
            vowel = next((m for m in marks if m in VOWEL_SIGNS), None)
            shadda = SHADDA in marks
            sukoon = SUKOON in marks
            long_half = DAGGER in marks
            nxt = tokens[i + 1] if i + 1 < len(tokens) else None

            def emit(base, v):
                pieces.append([base, v])

            if letter in "اآأإٱ":  # alif family
                if pieces and pieces[-1][1] == FATHA and not tanwin and vowel is None:
                    pass  # long ā: the fatha already says it
                elif pieces and vowel is None and pieces[-1][1] is None:
                    emit("", FATHA)  # া attaches to the previous consonant
                else:
                    emit("", vowel or FATHA)
                i += 1
                continue
            if letter == "ى":  # alif maqsura, word-final ā
                if pieces:
                    pieces[-1][1] = FATHA
                i += 1
                continue
            if letter == "و":
                if sukoon and pieces:
                    if pieces[-1][1] == DAMMA:
                        pieces[-1][1] = "LONG_U"
                    elif pieces[-1][1] == FATHA:
                        pieces[-1].extend(["AU"])
                    i += 1
                    continue
                base = "ওয়" if vowel or tanwin else "ও"
                emit(base, tanwin or vowel)
                i += 1
                continue
            if letter == "ي":
                if sukoon and pieces:
                    if pieces[-1][1] == KASRA:
                        pieces[-1][1] = "LONG_I"
                    elif pieces[-1][1] == FATHA:
                        pieces[-1].extend(["AI"])
                    else:
                        pieces[-1].extend(["I_AFTER"])
                    i += 1
                    continue
                emit("ইয়", tanwin or vowel)
                i += 1
                continue
            if letter == "ع":
                # 'Ayn is a throat consonant with no Bengali letter; only
                # its vowel sounds, and only word-initially as a vowel.
                if not pieces:
                    emit("", vowel or FATHA)
                i += 1
                continue
            if letter in "ءؤئ":
                emit("হ" if pieces else "", vowel or (None if pieces else FATHA))
                if long_half and pieces:
                    pieces[-1][1] = FATHA
                i += 1
                continue
            if letter == "ة":
                emit("ত" if (vowel or tanwin) else "হ", tanwin or vowel)
                i += 1
                continue

            base = CONSONANTS.get(letter, "")
            v = tanwin or vowel or (FATHA if long_half else None)
            if shadda:
                emit(base, None)
                emit(base, v)
            else:
                emit(base, v)
            i += 1
            _ = nxt, sukoon
        syllables = []
        for at, piece in enumerate(pieces):
            base, v = piece[0], piece[1]
            extra = piece[2] if len(piece) > 2 else None
            if at == 0 and base == "":
                # A word-initial vowel stands alone, not as a combining sign.
                syllables.append({
                    FATHA: "আ", KASRA: "ই", DAMMA: "উ", "LONG_I": "ঈ", "LONG_U": "ঊ",
                    "ً": "আন", "ٌ": "উন", "ٍ": "ইন", None: "আ",
                }.get(v, "আ"))
                continue
            if v in TANWIN:
                syllables.append(base + TANWIN[v])
            elif v == FATHA:
                syllables.append(base + "া")
            elif v == KASRA:
                syllables.append(base + "ি")
            elif v == DAMMA:
                syllables.append(base + "ু")
            elif v == "LONG_I":
                syllables.append(base + "ী")
            elif v == "LONG_U":
                syllables.append(base + "ূ")
            elif v == "AU":
                syllables.append(base + "াও")
            elif v == "AI":
                syllables.append(base + "াই")
            elif v == "I_AFTER":
                syllables.append(base + "ই")
            elif v is None:
                syllables.append(base)
            else:
                syllables.append(base)
            if extra == "AU":
                syllables[-1] += "ও"
            elif extra in ("AI", "I_AFTER"):
                syllables[-1] += "ই"
        joined = "".join(syllables)
        if joined:
            words.append(joined)
    return " ".join(words)


def fetch_json(url, retries=4):
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "quran-app-data/1.0"})
            with urllib.request.urlopen(req, timeout=30) as response:
                return json.load(response)
        except Exception as error:  # noqa: BLE001 - retry any transient failure
            if attempt == retries - 1:
                raise
            print(f"retry {url}: {error}", file=sys.stderr)
            time.sleep(2 * (attempt + 1))


def cached(cache_dir, name, make):
    path = os.path.join(cache_dir, name)
    if os.path.exists(path):
        with open(path, encoding="utf-8") as handle:
            return json.load(handle)
    data = make()
    os.makedirs(cache_dir, exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(data, handle, ensure_ascii=False)
    return data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", default=os.path.join(os.path.dirname(__file__), "..", "quran.json"))
    parser.add_argument("--cache-dir", default="/tmp/opencode/enrich_cache")
    parser.add_argument("--en-tafsir-cache", default="/tmp/opencode/tafsir_en_817.json")
    parser.add_argument("--skip-bn-tafsir", action="store_true")
    args = parser.parse_args()

    # Keep the pre-enrichment bundle beside the data, once.
    backup = args.data + ".bak"
    if not os.path.exists(backup):
        with open(args.data, "rb") as handle:
            original = handle.read()
        with open(backup, "wb") as handle:
            handle.write(original)

    with open(args.data, encoding="utf-8") as handle:
        bundle = json.load(handle)
    ayahs = bundle["ayahs"]
    surah_counts = {}
    for ayah in ayahs:
        surah_counts[ayah["sura"]] = surah_counts.get(ayah["sura"], 0) + 1

    def by_surah(edition):
        """Cached per-surah texts of an AlQuran Cloud edition."""
        name = f"alquran_{edition}.json"

        def make():
            per_surah = {}
            for surah in range(1, 115):
                doc = fetch_json(f"https://api.alquran.cloud/v1/surah/{surah}/{edition}")
                per_surah[str(surah)] = [a["text"].strip() for a in doc["data"]["ayahs"]]
                time.sleep(0.15)
            return per_surah

        return cached(args.cache_dir, name, make)

    bn_translation = by_surah("bn.bengali")
    en_transliteration = by_surah("en.transliteration")

    bn_tafsir = {}
    if not args.skip_bn_tafsir:
        def make_bn_tafsir():
            per_surah = {}

            def fetch_tafsir():
                texts = {}
                for surah in range(1, 115):
                    page = 1
                    while True:
                        url = (f"https://api.quran.com/api/v4/verses/by_chapter/{surah}"
                               f"?tafsirs=165&per_page=50&page={page}")
                        doc = fetch_json(url)
                        for verse in doc.get("verses", []):
                            tafsirs = verse.get("tafsirs") or []
                            text = strip_html(tafsirs[0].get("text", "")) if tafsirs else ""
                            texts[verse["verse_key"]] = text
                        page = doc.get("pagination", {}).get("next_page")
                        time.sleep(0.1)
                        if not page:
                            break
                return texts

            return fetch_tafsir()

        bn_tafsir = cached(args.cache_dir, "qurancom_tafsir165_bn.json", make_bn_tafsir)

    en_tafsir = {}
    if os.path.exists(args.en_tafsir_cache):
        with open(args.en_tafsir_cache, encoding="utf-8") as handle:
            raw = json.load(handle)
        if len(raw) >= 6236:
            en_tafsir = {int(k): strip_html(v) for k, v in raw.items() if strip_html(v)}
            print(f"English tafsir: {len(en_tafsir)} ayahs from cache")
        else:
            print(f"English tafsir cache has {len(raw)}/6236 ayahs; merging without it")

    for ayah in ayahs:
        surah, number = ayah["sura"], ayah["aya"]
        bn_text = bn_translation[str(surah)][number - 1]
        en_text = en_transliteration[str(surah)][number - 1]
        english = next(t["text"] for t in ayah["translations"] if t["source"].startswith("en"))
        ayah["translations"] = [
            {"source": "en-khattab", "text": english},
            {"source": "bn-bengali", "text": bn_text},
        ]
        ayah["transliterations"] = [
            {"source": "en-transliteration", "text": en_text},
            {"source": "bn-transliteration", "text": bengali_transliteration(ayah["text"])},
        ]
        definitions = []
        if en_tafsir.get(ayah["id"]):
            definitions.append({"source": "en-tazkirul-quran", "text": en_tafsir[ayah["id"]]})
        bn_def = bn_tafsir.get(f"{surah}:{number}", "")
        if bn_def:
            definitions.append({"source": "bn-ahsaanul-bayaan", "text": bn_def})
        ayah["definitions"] = definitions

    total_def = sum(1 for a in ayahs if a["definitions"])
    size = len(json.dumps(bundle, ensure_ascii=False).encode("utf-8"))
    print(f"ayahs={len(ayahs)} with definitions={total_def} size={size/1e6:.1f} MB")
    print("sample 1:1 bn transliteration:", ayahs[0]["transliterations"][1]["text"])
    print("sample 1:2 bn transliteration:", ayahs[1]["transliterations"][1]["text"])
    print("sample 1:7 bn transliteration:", ayahs[6]["transliterations"][1]["text"])
    verse_255 = next(a for a in ayahs if a["sura"] == 2 and a["aya"] == 255)
    print("sample 2:255 bn transliteration:", verse_255["transliterations"][1]["text"][:160])

    with open(args.data, "w", encoding="utf-8") as handle:
        json.dump(bundle, handle, ensure_ascii=False, separators=(",", ":"))


if __name__ == "__main__":
    main()
