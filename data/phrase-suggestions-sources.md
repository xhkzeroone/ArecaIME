# Phrase suggestion data

`phrase-suggestions.tsv` lists common Vietnamese two- to four-word sequences
with how often each one appears. Areca uses it to suggest the next one or two
words after the last one to three words typed. The file holds only these
counted sequences, not sentences or articles.

The counts come from the Vietnamese news corpus `vie_news_2022_1M` of the
[Leipzig Corpora Collection](https://wortschatz.uni-leipzig.de/en/download/vie)
(one million sentences collected in 2022, built 2023-03-23). To rebuild the
file, download that corpus and run:

```sh
scripts/build_phrase_ngrams.py vie_news_2022_1M/vie_news_2022_1M-sentences.txt \
    > data/phrase-suggestions.tsv
```

Sequences are not joined across punctuation, numbers or non-Vietnamese words.
Only sequences seen at least 20 times are kept, with the five most frequent
continuations of each one- to three-word context.

`phrase-suggestions-en.tsv` is built the same way from the English news corpus
`eng_news_2024_1M` of the
[Leipzig Corpora Collection](https://wortschatz.uni-leipzig.de/en/download/eng)
(one million sentences collected in 2024):

```sh
scripts/build_phrase_ngrams.py --language en \
    eng_news_2024_1M/eng_news_2024_1M-sentences.txt \
    > data/phrase-suggestions-en.tsv
```

Words with an apostrophe, such as "don't", break a sequence. English-only
fragments such as "of the" are left out of the Vietnamese file.

Cite the collection as: D. Goldhahn, T. Eckart and U. Quasthoff, "Building
Large Monolingual Dictionaries at the Leipzig Corpora Collection: From 100 to
200 Languages", Proceedings of LREC 2012.

## Idioms, proverbs and everyday phrases

`phrase-idioms.tsv` holds about 3,400 hand-picked phrases: Vietnamese idioms
and proverbs, everyday conversation, office and family phrases, place names and
common collocations. Each line is a whole phrase with a suggestion priority, so
typing its first words suggests the rest. It is loaded together with
`phrase-suggestions.tsv`; a phrase present in both keeps the corpus count.

The list combines Areca's own curation with these sources:

- Selected Vietnamese idioms and proverbs from [VIVID](https://github.com/ReML-AI/VIVID), distributed in that repository under the MIT license. Only the phrase field is included; annotations and explanations are omitted. Entries tagged as archaic receive a lower priority.
- Selected short idiom and proverb titles from [Wikiquote's Vietnamese idiom list](https://vi.wikiquote.org/wiki/Th%C3%A0nh_ng%E1%BB%AF_Vi%E1%BB%87t_Nam). Alternate forms and clearly profane items were skipped. Wikiquote text is available under CC BY-SA; see its [reuse terms](https://vi.wikiquote.org/wiki/Wikiquote:C%C3%A2u_th%C6%B0%E1%BB%9Dng_g%E1%BA%B7p).
- Areca-authored conversation phrases for work, family, daily chat and places.

The Wikiquote-derived portion requires attribution to the linked page and
share-alike terms under CC BY-SA 4.0, so this file is a mixed-source dataset;
the repository's MIT license alone does not replace the source terms for that
portion.

The phrases come from the list first added in commit `0d97d4d`. A leading
capital letter is lowered when the second word is not capitalized, so a
proverb suggested mid-sentence is not capitalized while names such as
"Việt Nam" or "Hà Nội" keep theirs.
