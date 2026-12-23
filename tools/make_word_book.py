"""Makes the dictionaries of all languages for the microSD card from lists of frequent words.

    python tools/make_word_book.py [output]        default: dist/sd/WORDS.DIC
Copy the file to the root of the card. Both radios need the same file, see firmware/src/word_book.h.
    python tools/make_word_book.py --collect DIR   packs new lists <language>.txt ("word count" lines) into tools/words
"""
import hashlib
import lzma
import struct
import sys
import unicodedata
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORDS = ROOT / "tools/words/words.txt.xz"
SECTOR, RECORD, PER_SECTOR = 512, 16, 32
NEAR, FAR = 5120 // PER_SECTOR, 65536 // PER_SECTOR  # sectors
TABLES = -(-(NEAR + FAR) // 64)
PLACES = 66  # letters of an alphabet that take one byte
# Russian is the first: its texts need no mark of the language. Then by the number of speakers, which decides
# between relatives when a short text could be in either.
ORDER = ("ru en zh_cn hi es ar fr bn pt_br pt ur id de ja tr ko vi ta te fa it th pl uk nl ro el cs hu sv he bg sr hr bs da fi no "
         "sk lt lv et sl kk ka hy sq mk ms tl ml si is ca gl eu af eo zh_tw br").split()
NO_SPACES = {"zh_cn", "zh_tw", "ja", "th"}
SIGNS = {0: "’“”„¿¡", 6: "،؟؛۔", 9: "।", 0x30: "。，？！、"}  # by script
# The Japanese list has almost no particles and endings.
EXTRA = {"ja": "の に は を が で と て た です ます ました ません でした ない いる ある する した して いた いて から まで も か ね よ な こと これ それ あれ ここ そこ "
               "どこ だれ いつ なに この その あの どの はい いいえ もう まだ すぐ とても ください お願い します しました しています います いました ありません あります "
               "ありました って だ だった だけ など より けど でも そして ので のに たい たら なら ば ましょう でしょう だろう くる きた いく いった 行き 来た 待って 待っています "
               "わかりました わかった 大丈夫です 着きました どうぞ みんな わたし 私 私たち あなた 彼ら 助けて 助け 必要です 今日 明日 昨日 朝 夜 北 南 東 西 橋 川 道 山 森 村 町 "
               "着いた 歩いて 歩いています 出発 出発します 集合 場所 ところ"}
KANA = "のにはをがでとてたしいるなっまれかすもらりこあんくさうよきそけどめせわつおみえだじちやろほひばふゆべげびぶごぎ"


def script(c):  # WordBook::script_of
    b = ord(c) >> 8
    return 0 if b < 3 or b == 0x1E else 0x30 if 0x30 <= b < 0xA0 else 0xAC if 0xAC <= b < 0xD8 else b


def collect(folder):
    parts = []
    for language in ORDER:
        counts = Counter()
        for line in (Path(folder) / f"{language}.txt").read_text(encoding="utf-8").splitlines():
            word, count = line.rsplit(" ", 1)
            word = unicodedata.normalize("NFC", word).lower()
            if word and all(unicodedata.category(c)[0] in "LM" for c in word):
                counts[word] += int(count)
        scripts = Counter()
        for word, count in counts.items():
            scripts[script(word[0])] += count
        own = scripts.most_common(1)[0][0]
        words = [w for w, _ in sorted(counts.items(), key=lambda x: (-x[1], x[0])) if all(script(c) == own for c in w)]
        parts.append(f"={language}\n" + "\n".join(words))
    WORDS.write_bytes(lzma.compress("\n".join(parts).encode(), preset=9 | lzma.PRESET_EXTREME))


def lists():
    """{language: words, the most frequent first}"""
    out = {}
    for part in lzma.decompress(WORDS.read_bytes()).decode()[1:].split("\n="):
        language, *words = part.split("\n")
        out[language] = list(dict.fromkeys(EXTRA.get(language, "").split() + words))
    return out


def alphabet(language, words):
    """Letters outside ASCII and the place of the small letter for each, 0xFF for a sign."""
    if language == "ru":
        return [chr(c) for c in range(0x410, 0x450)] + ["Ё", "ё"], [i + 32 if i < 32 else i for i in range(64)] + [65, 65]
    own = script(words[-1][0])
    signs = list(SIGNS.get(own, ""))
    weight = Counter()
    for rank, word in enumerate(words):
        for c in word:
            if c > "\x7f":
                weight[c] += 1 / (rank + 10)
        big = word[0].upper()
        if len(big) == 1 and big > "\x7f" and big != word[0] and big.lower() == word[0] and script(big) == own:
            weight[big] += .1 / (rank + 10)
    if language == "ja":
        weight.update({c: 100 - i for i, c in enumerate(KANA)})
    letters = [c for c, _ in weight.most_common(PLACES - len(signs))]
    letters = [c for c in letters if c.lower() in letters]  # a capital only together with its small letter
    low = [len(signs) + letters.index(c.lower()) for c in letters]
    return signs + letters, [0xFF] * len(signs) + low


def fnv(data):
    h = 2166136261
    for b in data:
        h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return h


def digest(data):
    return hashlib.sha256(data).digest()[:8]


def make_language(language, words):
    letters, low = alphabet(language, words)
    place = {c: bytes([0x80 + i]) for i, c in enumerate(letters) if low[i] != 0xFF}

    def code(word):
        out = b""
        for c in word:
            if c < "\x80" or c in place:
                out += place.get(c) or c.encode()
            elif 0x3040 <= ord(c) < 0xD7A4:  # the languages with thousands of letters
                out += b"\xff" + c.encode()
            else:
                return b""
        return out

    sectors, left, count = [[] for _ in range(NEAR + FAR)], [], 0
    # A near word takes two bytes on air, a far one three: the most frequent words come first.
    for word in map(code, words):
        if not 0 < len(word) <= RECORD:
            continue
        sector = sectors[fnv(word) % NEAR]
        (sector if len(sector) < PER_SECTOR else left).append(word)
    for word in left:
        sector = sectors[NEAR + (fnv(word) >> 8) % FAR]
        if len(word) > 2 and len(sector) < PER_SECTOR:
            sector.append(word)
    data = [b"".join(w.ljust(RECORD, b"\0") for w in s).ljust(SECTOR, b"\0") for s in sectors]
    table = b"".join(map(digest, data)).ljust(TABLES * SECTOR, b"\0")
    letters += ["\0"] * (PLACES - len(letters))
    head = struct.pack(f"<{PLACES}H", *map(ord, letters)) + bytes(low).ljust(PLACES, b"\xff")
    hashes = b"".join(digest(table[i:i + SECTOR]) for i in range(0, len(table), SECTOR))
    head = head.ljust(SECTOR - len(hashes), b"\0") + hashes
    return head + table + b"".join(data), digest(head), sum(map(len, sectors))


def make(languages=ORDER):
    """The file and the number of words in every language."""
    words, top, body, counts = lists(), b"", [], {}
    for language in languages:
        part, check, counts[language] = make_language(language, words[language])
        body.append(part)
        top += language.encode().ljust(6, b"\0") + bytes([script(words[language][-1][0]), language in NO_SPACES]) + check
    top = b"CLWORDS1" + bytes([len(languages)]).ljust(8, b"\0") + top
    assert len(top) <= 2 * SECTOR
    return top.ljust(2 * SECTOR, b"\0") + b"".join(body), counts


if __name__ == "__main__":
    if sys.argv[1:2] == ["--collect"]:
        collect(sys.argv[2])
        sys.exit()
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist/sd/WORDS.DIC"
    book, counts = make()
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(book)
    print(f"{out}: {len(counts)} languages, {sum(counts.values())} words, {len(book)} bytes")
