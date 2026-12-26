#include "phrase_suggestion.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <fcitx-utils/utf8.h>

namespace areca {

namespace {

// Chữ hoa tiếng Việt sang chữ thường: Latin-1, các chữ Ă Đ Ĩ Ũ Ơ Ư và khối chữ
// có dấu U+1EA0..U+1EF9, nơi chữ hoa nằm ở mã chẵn.
uint32_t lowerVietnamese(uint32_t c) {
  if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) {
    return c + 32;
  }
  if (c == 0x102 || c == 0x110 || c == 0x128 || c == 0x168 || c == 0x1A0 ||
      c == 0x1AF || (c >= 0x1EA0 && c <= 0x1EF8 && c % 2 == 0)) {
    return c + 1;
  }
  return c;
}

bool isWordChar(uint32_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') ||
         (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) ||
         (c >= 0x1EA0 && c <= 0x1EF9);
}

bool endsSentence(uint32_t c) {
  return c == '.' || c == '!' || c == '?' || c == ';' || c == ':' ||
         c == '\n' || c == '\r';
}

struct Words {
  std::vector<std::string> keys;
  std::vector<std::string> words;
};

// Tách chữ, bỏ dấu câu. `sentenceOnly` chỉ giữ các chữ sau dấu kết câu cuối.
Words splitWords(std::string_view text, bool sentenceOnly) {
  Words result;
  std::string key;
  std::string word;
  const auto flush = [&] {
    if (!word.empty()) {
      result.keys.push_back(std::move(key));
      result.words.push_back(std::move(word));
      key.clear();
      word.clear();
    }
  };
  for (const auto *it = text.begin(); it != text.end();) {
    uint32_t c = 0;
    const auto *const next = fcitx::utf8::getNextChar(it, text.end(), &c);
    if (!fcitx::utf8::isValidChar(c)) {
      return {};
    }
    if (isWordChar(c)) {
      word.append(it, next);
      key += fcitx::utf8::UCS4ToUTF8(lowerVietnamese(c));
    } else {
      flush();
      if (sentenceOnly && endsSentence(c)) {
        result = {};
      }
    }
    it = next;
  }
  flush();
  return result;
}

// Chữ thường sang chữ hoa, ngược với lowerVietnamese.
uint32_t upperVietnamese(uint32_t c) {
  if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) {
    return c - 32;
  }
  if (c == 0x103 || c == 0x111 || c == 0x129 || c == 0x169 || c == 0x1A1 ||
      c == 0x1B0 || (c >= 0x1EA1 && c <= 0x1EF9 && c % 2 == 1)) {
    return c - 1;
  }
  return c;
}

// Bỏ dấu thanh và dấu chữ của chữ thường: "khồng" thành "khong", "đ" thành "d".
// Chữ đang gõ dở chưa đủ dấu nên so theo bản không dấu.
std::string baseLetters(std::string_view key) {
  static const auto table = [] {
    std::unordered_map<uint32_t, char> result;
    const std::pair<char, std::string_view> groups[] = {
        {'a', "àáảãạăằắẳẵặâầấẩẫậ"},
        {'e', "èéẻẽẹêềếểễệ"},
        {'i', "ìíỉĩị"},
        {'o', "òóỏõọôồốổỗộơờớởỡợ"},
        {'u', "ùúủũụưừứửữự"},
        {'y', "ỳýỷỹỵ"},
        {'d', "đ"}};
    for (const auto &[base, letters] : groups) {
      for (const auto c : fcitx::utf8::MakeUTF8CharRange(letters)) {
        result.emplace(c, base);
      }
    }
    return result;
  }();
  std::string out;
  for (const auto c : fcitx::utf8::MakeUTF8CharRange(key)) {
    const auto lower = lowerVietnamese(c);
    if (const auto it = table.find(lower); it != table.end()) {
      out.push_back(it->second);
    } else {
      out += fcitx::utf8::UCS4ToUTF8(lower);
    }
  }
  return out;
}

bool endsWithWordChar(std::string_view text) {
  auto start = text.size();
  // Lùi qua các byte nối của ký tự UTF-8 cuối.
  while (start > 0 &&
         (static_cast<unsigned char>(text[start - 1]) & 0xC0) == 0x80) {
    --start;
  }
  if (start == 0) {
    return false;
  }
  const auto last = text.substr(start - 1);
  uint32_t c = 0;
  fcitx::utf8::getNextChar(last.begin(), last.end(), &c);
  return fcitx::utf8::isValidChar(c) && isWordChar(c);
}

// Viết hoa chữ cái đầu, như khi chữ đang gõ dở đứng đầu câu.
std::string capitalizeFirst(std::string_view text) {
  if (text.empty()) {
    return {};
  }
  uint32_t c = 0;
  const auto *const next =
      fcitx::utf8::getNextChar(text.begin(), text.end(), &c);
  return fcitx::utf8::UCS4ToUTF8(upperVietnamese(c)) +
         std::string(next, text.end());
}

// Các chữ trong cụm cách nhau đúng một dấu cách.
std::string_view wordsFrom(std::string_view text, std::size_t index) {
  for (std::size_t i = 0; i < index; ++i) {
    text.remove_prefix(text.find(' ') + 1);
  }
  return text;
}

std::string_view wordAt(std::string_view text, std::size_t index) {
  text = wordsFrom(text, index);
  return text.substr(0, text.find(' '));
}

std::string joinWords(const std::vector<std::string> &words, std::size_t from) {
  std::string out;
  for (std::size_t i = from; i < words.size(); ++i) {
    if (!out.empty()) {
      out.push_back(' ');
    }
    out += words[i];
  }
  return out;
}

} // namespace

void PhraseDictionary::add(const std::vector<std::string> &words,
                           const std::vector<std::string> &keys, int priority,
                           bool accumulate) {
  auto key = joinWords(keys, 0);
  auto &bucket = byFirstWord_[keys[0]];
  const auto found = std::ranges::find_if(
      bucket, [&](std::size_t index) { return entries_[index].key == key; });
  if (found != bucket.end()) {
    if (accumulate) {
      auto &entry = entries_[*found];
      entry.priority += priority;
      // Giữ cách viết người dùng gõ gần nhất.
      entry.text = joinWords(words, 0);
    }
    return;
  }
  if (bucket.empty()) {
    firstWordsByBase_.emplace(baseLetters(keys[0]), keys[0]);
  }
  // Cộng độ ưu tiên của cụm vào cách viết có dấu của từng chữ, mỗi chữ một
  // lần, để chữ lẻ trong chữ viết liền lấy được cách viết hay gặp nhất.
  std::unordered_set<std::string> seen;
  for (const auto &word : keys) {
    if (!seen.insert(word).second) {
      continue;
    }
    wordsByBase_[baseLetters(word)][word] += priority;
  }
  bucket.push_back(entries_.size());
  auto baseKey = baseLetters(key);
  entries_.push_back({joinWords(words, 0), std::move(key), std::move(baseKey),
                      keys.size(), priority});
}

void PhraseDictionary::load(std::istream &data) {
  for (std::string line; std::getline(data, line);) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    int priority = 0;
    if (const auto tab = line.find('\t'); tab != std::string::npos) {
      try {
        priority = std::stoi(line.substr(tab + 1));
      } catch (const std::exception &) {
        priority = 0;
      }
      line.resize(tab);
    }
    const auto split = splitWords(line, false);
    // Cụm phải dài hơn số chữ cần khớp thì mới còn phần để gợi ý.
    if (split.keys.size() > kMinPhraseMatchedWords) {
      add(split.words, split.keys, priority, false);
    }
  }
}

bool PhraseDictionary::learn(std::string_view textBeforeCursor) {
  if (textBeforeCursor.empty() || textBeforeCursor.back() != ' ') {
    return false;
  }
  const auto typed = splitWords(textBeforeCursor, true);
  bool learned = false;
  for (auto count = kMinLearnedPhraseWords;
       count <= std::min(kMaxLearnedPhraseWords, typed.keys.size()); ++count) {
    const auto start = static_cast<std::ptrdiff_t>(typed.keys.size() - count);
    add({typed.words.begin() + start, typed.words.end()},
        {typed.keys.begin() + start, typed.keys.end()}, 1, true);
    learned = true;
  }
  return learned;
}

void PhraseDictionary::save(std::ostream &out) const {
  for (const auto &entry : entries_) {
    out << entry.text << '\t' << entry.priority << '\n';
  }
}

bool PhraseDictionary::loadFile(const std::string &path) {
  std::ifstream data(path);
  if (!data) {
    return false;
  }
  load(data);
  return true;
}

std::vector<PhraseMatch>
PhraseDictionary::match(std::string_view textBeforeCursor, std::size_t limit,
                        int minPriority) const {
  if (limit == 0 || textBeforeCursor.empty()) {
    return {};
  }
  auto typed = splitWords(textBeforeCursor, true);
  // Kết thúc bằng chữ cái thì chữ cuối đang gõ dở; bằng dấu câu thì thôi.
  std::string partialKey;
  std::string partialWord;
  if (textBeforeCursor.back() != ' ') {
    if (typed.keys.empty() || !endsWithWordChar(textBeforeCursor)) {
      return {};
    }
    partialKey = std::move(typed.keys.back());
    partialWord = std::move(typed.words.back());
    typed.keys.pop_back();
    typed.words.pop_back();
  }
  const auto &context = typed.keys;
  const bool midWord = !partialKey.empty();
  if (!midWord && context.size() < kMinPhraseMatchedWords) {
    return {};
  }
  const auto partialBase = baseLetters(partialKey);

  struct Ranked {
    const Entry *entry;
    std::size_t matched;
    // Chữ gõ dở khớp cả dấu, như "khô" với "không" chứ không chỉ "kho".
    bool exact;
    int priority;
    std::string_view completion;
  };
  std::vector<Ranked> ranked;
  // Khớp dài nhất trước: `count` chữ đầu của cụm trùng `count` chữ cuối đã gõ,
  // chữ kế tiếp hợp với chữ đang gõ dở, và cụm còn chữ để gợi ý.
  std::unordered_set<std::size_t> taken;
  for (std::size_t count = context.size(); count >= 1; --count) {
    const auto start = context.size() - count;
    const auto it = byFirstWord_.find(context[start]);
    if (it == byFirstWord_.end()) {
      continue;
    }
    std::vector<std::string> tail(
        context.begin() + static_cast<std::ptrdiff_t>(start), context.end());
    const auto prefix = joinWords(tail, 0) + ' ';
    for (const auto index : it->second) {
      const auto &entry = entries_[index];
      if (entry.priority < minPriority || entry.wordCount <= count ||
          !entry.key.starts_with(prefix)) {
        continue;
      }
      const auto next = wordAt(entry.key, count);
      if (midWord && (!baseLetters(next).starts_with(partialBase) ||
                      (next == partialKey && entry.wordCount == count + 1))) {
        continue;
      }
      if (taken.insert(index).second) {
        ranked.push_back({&entry, count,
                          !midWord || next.starts_with(partialKey),
                          entry.priority, wordsFrom(entry.text, count)});
      }
    }
  }
  // Không chữ nào trước khớp: gợi ý riêng chữ đang gõ dở theo chữ đầu các cụm,
  // cần vài chữ cái để danh sách không quá ngẫu nhiên.
  if (midWord && partialBase.size() >= kMinUnmatchedPartialLetters) {
    for (auto it = firstWordsByBase_.lower_bound({partialBase, {}});
         it != firstWordsByBase_.end() && it->first.starts_with(partialBase);
         ++it) {
      if (it->second == partialKey) {
        continue;
      }
      const Entry *best = nullptr;
      for (const auto index : byFirstWord_.at(it->second)) {
        const auto &entry = entries_[index];
        if (entry.priority >= minPriority &&
            (!best || entry.priority > best->priority)) {
          best = &entry;
        }
      }
      if (best) {
        ranked.push_back({best, 0, it->second.starts_with(partialKey),
                          best->priority, wordAt(best->text, 0)});
      }
    }
  }
  std::ranges::stable_sort(ranked, [](const Ranked &a, const Ranked &b) {
    if (a.matched != b.matched) {
      return a.matched > b.matched;
    }
    if (a.exact != b.exact) {
      return a.exact;
    }
    return a.priority > b.priority;
  });

  uint32_t first = 0;
  if (midWord) {
    fcitx::utf8::getNextChar(partialWord.begin(), partialWord.end(), &first);
  }
  const bool capitalize = midWord && lowerVietnamese(first) != first;
  std::vector<PhraseMatch> out;
  out.reserve(ranked.size());
  for (const auto &item : ranked) {
    out.push_back({item.entry->text,
                   capitalize ? capitalizeFirst(item.completion)
                              : std::string(item.completion),
                   partialWord, item.matched});
  }
  return mergePhraseMatches(std::move(out), {}, limit);
}

std::vector<PhraseMatch>
PhraseDictionary::splitJoined(std::string_view textBeforeCursor) const {
  // Chữ dài hơn thì số cách tách tăng nhanh, gõ liền cả câu cũng hiếm.
  constexpr std::size_t kMinJoinedLetters = 4;
  constexpr std::size_t kMaxJoinedLetters = 40;
  constexpr std::size_t kMaxWordLetters = 7;
  constexpr std::size_t kMaxPhraseWords = 4;
  if (textBeforeCursor.empty() || textBeforeCursor.back() == ' ' ||
      !endsWithWordChar(textBeforeCursor)) {
    return {};
  }
  auto typed = splitWords(textBeforeCursor, true);
  if (typed.keys.empty()) {
    return {};
  }
  const auto &partialWord = typed.words.back();
  const auto joined = baseLetters(typed.keys.back());
  if (joined.size() < kMinJoinedLetters || joined.size() > kMaxJoinedLetters ||
      !std::ranges::all_of(joined,
                           [](char c) { return c >= 'a' && c <= 'z'; }) ||
      wordsByBase_.contains(joined)) {
    return {};
  }

  // Các chữ có thật bắt đầu ở mỗi vị trí, theo độ dài.
  const auto n = joined.size();
  std::vector<std::vector<std::size_t>> wordEnds(n);
  for (std::size_t start = 0; start < n; ++start) {
    for (std::size_t length = 1;
         length <= kMaxWordLetters && start + length <= n; ++length) {
      if (wordsByBase_.contains(joined.substr(start, length))) {
        wordEnds[start].push_back(start + length);
      }
    }
  }

  // Ít mảnh nhất thắng, mảnh là một cụm trong từ điển hay một chữ lẻ; chữ lẻ
  // tính nặng hơn vì dấu của nó chỉ đoán theo chữ hay gặp. Bằng nhau thì lấy
  // cụm hay gặp hơn.
  struct Best {
    int cost = 0;
    double score = 0;
    std::size_t words = 0;
    bool hasPhrase = false;
    std::string text;
  };
  constexpr int kPhraseCost = 2;
  constexpr int kWordCost = 3;
  std::vector<std::optional<Best>> best(n + 1);
  best[0] = Best{};
  const auto better = [](const Best &a, const std::optional<Best> &b) {
    return !b || a.cost < b->cost || (a.cost == b->cost && a.score > b->score);
  };
  for (std::size_t start = 0; start < n; ++start) {
    if (!best[start]) {
      continue;
    }
    const auto &from = *best[start];
    // Duyệt mọi dãy 1 tới 4 chữ có thật bắt đầu từ `start`.
    std::vector<std::pair<std::size_t, std::string>> stack{{start, {}}};
    while (!stack.empty()) {
      auto [at, words] = std::move(stack.back());
      stack.pop_back();
      const auto count =
          words.empty()
              ? 0
              : static_cast<std::size_t>(std::ranges::count(words, ' ')) + 1;
      if (count >= kMaxPhraseWords || at >= n) {
        continue;
      }
      for (const auto end : wordEnds[at]) {
        auto next = words.empty() ? joined.substr(at, end - at)
                                  : words + ' ' + joined.substr(at, end - at);
        stack.emplace_back(end, next);
        Best candidate = from;
        candidate.words += count + 1;
        if (!candidate.text.empty()) {
          candidate.text.push_back(' ');
        }
        if (count == 0) {
          // Chữ lẻ lấy cách viết có dấu hay gặp nhất.
          const auto word = std::ranges::max_element(
              wordsByBase_.at(next),
              [](const auto &a, const auto &b) { return a.second < b.second; });
          candidate.cost += kWordCost;
          candidate.score += std::log1p(word->second);
          candidate.text += word->first;
        } else {
          const Entry *entry = nullptr;
          const auto first = next.substr(0, next.find(' '));
          for (auto it = firstWordsByBase_.lower_bound({first, {}});
               it != firstWordsByBase_.end() && it->first == first; ++it) {
            for (const auto index : byFirstWord_.at(it->second)) {
              const auto &item = entries_[index];
              if (item.baseKey == next &&
                  (!entry || item.priority > entry->priority)) {
                entry = &item;
              }
            }
          }
          if (!entry) {
            continue;
          }
          candidate.cost += kPhraseCost;
          candidate.score += std::log1p(entry->priority);
          candidate.hasPhrase = true;
          candidate.text += entry->text;
        }
        if (better(candidate, best[end])) {
          best[end] = std::move(candidate);
        }
      }
    }
  }
  const auto &result = best[n];
  if (!result || !result->hasPhrase || result->words < 2) {
    return {};
  }
  uint32_t first = 0;
  fcitx::utf8::getNextChar(partialWord.begin(), partialWord.end(), &first);
  auto completion = lowerVietnamese(first) != first
                        ? capitalizeFirst(result->text)
                        : result->text;
  return {{completion, completion, partialWord, 0}};
}

bool PhraseDictionary::hasWord(std::string_view word) const {
  const auto split = splitWords(word, false);
  if (split.keys.size() != 1 || split.words.front().size() != word.size()) {
    return false;
  }
  const auto &key = split.keys.front();
  const auto it = wordsByBase_.find(baseLetters(key));
  return it != wordsByBase_.end() && it->second.contains(key);
}

void TelexEnglishTable::load(std::istream &data) {
  for (std::string line; std::getline(data, line);) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const auto tab = line.find('\t');
    if (tab == std::string::npos || tab == 0 || tab + 1 == line.size()) {
      continue;
    }
    const auto split = splitWords(std::string_view(line).substr(0, tab), false);
    if (split.keys.size() != 1) {
      continue;
    }
    auto &english = words_[split.keys.front()];
    auto word = line.substr(tab + 1);
    if (std::ranges::find(english, word) == english.end()) {
      english.push_back(std::move(word));
      ++size_;
    }
  }
}

bool TelexEnglishTable::loadFile(const std::string &path) {
  std::ifstream data(path);
  if (!data) {
    return false;
  }
  load(data);
  return true;
}

const std::vector<std::string> *
TelexEnglishTable::find(std::string_view rendered) const {
  const auto it = words_.find(std::string(rendered));
  return it == words_.end() ? nullptr : &it->second;
}

std::vector<PhraseMatch> appendTelexEnglish(std::vector<PhraseMatch> matches,
                                            std::string_view textBeforeCursor,
                                            const TelexEnglishTable &table,
                                            std::size_t limit) {
  if (limit == 0 || textBeforeCursor.empty() ||
      textBeforeCursor.back() == ' ' || !endsWithWordChar(textBeforeCursor)) {
    return matches;
  }
  const auto typed = splitWords(textBeforeCursor, true);
  if (typed.keys.empty()) {
    return matches;
  }
  const auto *english = table.find(typed.keys.back());
  if (!english) {
    return matches;
  }
  const auto &partialWord = typed.words.back();
  uint32_t first = 0;
  fcitx::utf8::getNextChar(partialWord.begin(), partialWord.end(), &first);
  const bool capitalize = lowerVietnamese(first) != first;
  std::vector<PhraseMatch> extra;
  for (const auto &word : *english) {
    auto completion = capitalize ? capitalizeFirst(word) : word;
    const bool shown =
        std::ranges::any_of(matches, [&](const PhraseMatch &match) {
          return match.completion == completion;
        });
    if (!shown) {
      extra.push_back({completion, completion, partialWord, 0});
    }
  }
  if (extra.empty()) {
    return matches;
  }
  if (matches.size() >= limit) {
    matches.resize(limit - 1);
  }
  return mergePhraseMatches(std::move(matches), std::move(extra), limit);
}

std::vector<PhraseMatch>
choosePhraseLanguage(std::vector<PhraseMatch> vietnamese,
                     std::vector<PhraseMatch> english) {
  // match() xếp cụm khớp nhiều chữ nhất lên đầu.
  if (english.empty() ||
      (!vietnamese.empty() &&
       english.front().matchedWords <= vietnamese.front().matchedWords)) {
    return vietnamese;
  }
  return english;
}

std::vector<PhraseMatch> mergePhraseMatches(std::vector<PhraseMatch> preferred,
                                            std::vector<PhraseMatch> others,
                                            std::size_t limit) {
  std::vector<PhraseMatch> out;
  for (auto *source : {&preferred, &others}) {
    for (auto &match : *source) {
      if (out.size() >= limit) {
        return out;
      }
      // Cụm dài và cụm ngắn hơn có thể cùng phần đuôi, như "độc lập tự do
      // hạnh phúc" và "tự do hạnh phúc": chỉ hiện một lần. Đuôi chỉ nối thêm
      // chữ vào một gợi ý đã có, như "thể dùng" sau "thể", cũng bỏ để danh
      // sách đa dạng.
      const bool shown =
          std::ranges::any_of(out, [&](const PhraseMatch &other) {
            return match.completion == other.completion ||
                   match.completion.starts_with(other.completion + ' ');
          });
      if (!shown) {
        out.push_back(std::move(match));
      }
    }
  }
  return out;
}

} // namespace areca
