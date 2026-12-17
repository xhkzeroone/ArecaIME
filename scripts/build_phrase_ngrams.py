#!/usr/bin/env python3
"""Dựng data/phrase-suggestions.tsv từ một file câu tiếng Việt.

Mỗi dòng đầu vào là một câu, có thể có cột số thứ tự phía trước cách bằng tab
như file *-sentences.txt của kho Leipzig. Đầu ra là các cụm 2 tới 4 chữ kèm
số lần gặp, mỗi ngữ cảnh chỉ giữ vài cách viết tiếp phổ biến nhất.

    scripts/build_phrase_ngrams.py vie_news_2022_1M-sentences.txt \
        > data/phrase-suggestions.tsv
"""

import argparse
import re
import sys
import unicodedata
from collections import Counter, defaultdict

VIETNAMESE = (
    "a-zàáảãạăằắẳẵặâầấẩẫậèéẻẽẹêềếểễệìíỉĩịòóỏõọôồốổỗộơờớởỡợ"
    "ùúủũụưừứửữựỳýỷỹỵđ"
)
WORD = re.compile(f"^[{VIETNAMESE}]+$")
# Dấu câu ngắt cụm: cụm không được nối qua dấu phẩy hay ngoặc.
BREAK = re.compile(r"[^\w\s]|\d|_")


def chunks(sentence):
    """Các đoạn chữ tiếng Việt liền nhau, giữ nguyên chữ hoa để hiển thị."""
    sentence = unicodedata.normalize("NFC", sentence)
    for part in BREAK.split(sentence):
        words = part.split()
        run = []
        for word in words:
            if WORD.match(word.lower()):
                run.append(word)
            else:
                if len(run) >= 2:
                    yield run
                run = []
        if len(run) >= 2:
            yield run


def sentences(path):
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            yield line.rstrip("\n").split("\t")[-1]


def count(path, size, keep):
    """Đếm cụm `size` chữ; `keep` lọc theo cụm ngắn hơn để đỡ tốn bộ nhớ."""
    counts = Counter()
    forms = defaultdict(Counter)
    for sentence in sentences(path):
        # Tiêu đề viết hoa mọi chữ như "Pháp Luật Về Đất Đai": vẫn đếm nhưng
        # không lấy cách viết hoa của nó để gợi ý.
        words = sentence.split()
        headline = sum(w[:1].isupper() for w in words) * 2 > len(words)
        for run in chunks(sentence):
            for i in range(len(run) - size + 1):
                words = run[i : i + size]
                key = " ".join(w.lower() for w in words)
                if keep is not None and key.rsplit(" ", 1)[0] not in keep:
                    continue
                counts[key] += 1
                if not headline:
                    forms[key][" ".join(words)] += 1
    return counts, forms


def display(key, forms):
    """Cách viết hay gặp nhất; chữ hoa chỉ giữ khi gần như luôn viết hoa.

    Có báo viết "theo quy định của Pháp Luật" nên cách viết hoa nhiều hơn
    chưa chắc là tên riêng như "Việt Nam".
    """
    seen = forms.get(key)
    if not seen:
        return key
    best, best_count = seen.most_common(1)[0]
    if best == key or best_count >= 0.8 * sum(seen.values()):
        first, _, rest = best.partition(" ")
        # Chữ đầu viết hoa chỉ vì đứng đầu câu.
        if first[:1].isupper() and first[1:].islower() and rest == rest.lower():
            return first.lower() + " " + rest
        return best
    return key


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("sentences")
    parser.add_argument("--min-count", type=int, default=20)
    parser.add_argument("--per-context", type=int, default=5)
    args = parser.parse_args()

    grams = {}
    keep = None
    for size in (2, 3, 4):
        counts, forms = count(args.sentences, size, keep)
        counts = {k: c for k, c in counts.items() if c >= args.min_count}
        grams[size] = (counts, {k: forms[k] for k in counts})
        keep = set(counts)

    # Cụm gần như luôn đi tiếp thành một cụm dài hơn một chữ thì chỉ gợi ý cụm
    # dài, như "chúc mừng sinh" luôn thành "chúc mừng sinh nhật".
    for size in (2, 3):
        longest = Counter()
        for key, value in grams[size + 1][0].items():
            prefix = key.rsplit(" ", 1)[0]
            longest[prefix] = max(longest[prefix], value)
        counts, forms = grams[size]
        grams[size] = (
            {k: c for k, c in counts.items() if longest[k] < c * 0.7},
            forms,
        )

    # Ngữ cảnh n chữ gợi ý được 1 hoặc 2 chữ tiếp theo; mỗi cách gợi ý giữ vài
    # cụm hay gặp nhất.
    by_context = defaultdict(list)
    for size, (counts, forms) in grams.items():
        for key, value in counts.items():
            words = key.split(" ")
            by_context[" ".join(words[:-1])].append((value, key, forms))
            if size > 2:
                by_context[" ".join(words[:-2]) + "+"].append((value, key, forms))

    out = {}
    for items in by_context.values():
        items.sort(key=lambda item: -item[0])
        for value, key, forms in items[: args.per_context]:
            out[key] = (value, display(key, forms))

    sys.stdout.write(
        "# Cụm 2-4 chữ và số lần gặp, dựng bằng scripts/build_phrase_ngrams.py\n"
    )
    for key, (value, text) in sorted(out.items(), key=lambda kv: -kv[1][0]):
        sys.stdout.write(f"{text}\t{value}\n")


if __name__ == "__main__":
    main()
