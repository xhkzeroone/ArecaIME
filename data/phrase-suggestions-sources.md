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
