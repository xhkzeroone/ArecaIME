// Dựng data/telex-english.tsv: gõ từng chữ tiếng Anh bằng Telex 2 như người
// dùng gõ, ghi lại chữ hiện ra khi đó là chữ tiếng Việt đúng quy tắc, như "is"
// thành "í". Chữ sai quy tắc như "táté" của "tastes" thì Bamboo khôi phục lại
// chữ tiếng Anh khi gõ xong, gợi ý tiếng Anh đã có sẵn.
//
//   cmake --build build --target areca-build-telex-english
//   build/areca-build-telex-english data/phrase-suggestions-en.tsv \
//       data/phrase-suggestions.tsv data/phrase-idioms.tsv \
//       > data/telex-english.tsv
//
// File đầu là kho cụm từ tiếng Anh, các file sau là kho tiếng Việt dùng để
// biết chữ hiện ra có phải chữ tiếng Việt có thật không.

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "bamboo_engine_adapter.h"
#include "phrase_suggestion.h"

namespace {

// Chữ viết hoa quá nửa số lần là tên riêng, như "Sachs" hay "Congo".
constexpr double kMinLowercaseShare = 0.5;
// Chữ hiện ra trùng một chữ tiếng Việt có thật thì chỉ giữ chữ tiếng Anh hay
// gặp, để chữ hiếm như "defends" không chen vào gợi ý của "đến".
constexpr std::size_t kMaxRankOverVietnamese = 3000;

struct Counts {
  uint64_t total = 0;
  uint64_t lowercase = 0;
};

bool isAsciiWord(const std::string &word) {
  return !word.empty() && std::ranges::all_of(word, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  });
}

// Mỗi chữ cộng số lần gặp của các cụm chứa nó, mỗi cụm một lần.
std::unordered_map<std::string, Counts> countEnglishWords(const char *path) {
  std::unordered_map<std::string, Counts> counts;
  std::ifstream data(path);
  for (std::string line; std::getline(data, line);) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const auto tab = line.find('\t');
    if (tab == std::string::npos) {
      continue;
    }
    const uint64_t count = std::stoull(line.substr(tab + 1));
    std::istringstream words(line.substr(0, tab));
    std::set<std::string> seen;
    for (std::string word; words >> word;) {
      if (!isAsciiWord(word) || !seen.insert(word).second) {
        continue;
      }
      std::string key = word;
      std::ranges::transform(key, key.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
      });
      auto &entry = counts[key];
      entry.total += count;
      if (key == word) {
        entry.lowercase += count;
      }
    }
  }
  return counts;
}

bool hasNonAscii(const std::string &text) {
  return std::ranges::any_of(
      text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}

// Chữ tiếng Việt hiện ra khi gõ xong `word`, rỗng nếu tới dấu cách Bamboo
// khôi phục lại chữ tiếng Anh hay chữ hiện ra không có dấu, như "sory" của
// "sorry", vì đó không phải chữ tiếng Việt.
std::string render(areca::BambooEngineAdapter &engine,
                   const std::string &word) {
  engine.reset();
  for (const char c : word) {
    engine.process(static_cast<unsigned char>(c), std::string(1, c));
  }
  auto shown = engine.currentText();
  const auto done = engine.process(' ', " ");
  if (done.spellcheckRestored || !hasNonAscii(shown)) {
    return {};
  }
  return shown;
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 3) {
    std::cerr << "usage: " << argv[0]
              << " english.tsv vietnamese.tsv [vietnamese.tsv...]\n";
    return 2;
  }
  const auto counts = countEnglishWords(argv[1]);
  areca::PhraseDictionary vietnamese;
  for (int i = 2; i < argc; ++i) {
    if (!vietnamese.loadFile(argv[i])) {
      std::cerr << "cannot read " << argv[i] << '\n';
      return 1;
    }
  }

  std::vector<std::pair<std::string, Counts>> ranked(counts.begin(),
                                                     counts.end());
  std::ranges::sort(ranked, [](const auto &a, const auto &b) {
    return a.second.total != b.second.total ? a.second.total > b.second.total
                                            : a.first < b.first;
  });

  // Chữ hiện ra khác nhau theo cách kiểm tra chính tả và kiểu đặt dấu.
  std::vector<std::unique_ptr<areca::BambooEngineAdapter>> engines;
  for (const bool realtime : {true, false}) {
    for (const bool modernStyle : {true, false}) {
      engines.push_back(std::make_unique<areca::BambooEngineAdapter>(
          "Telex 2", true, realtime, modernStyle));
    }
  }

  std::cout << "# Chữ tiếng Việt Telex 2 gõ ra khi gõ một chữ tiếng Anh, rồi "
               "chữ đó; dựng bằng scripts/build_telex_english.cpp\n";
  for (std::size_t rank = 1; rank <= ranked.size(); ++rank) {
    const auto &[word, count] = ranked[rank - 1];
    if (static_cast<double>(count.lowercase) <
        kMinLowercaseShare * static_cast<double>(count.total)) {
      continue;
    }
    std::set<std::string> renderings;
    for (const auto &engine : engines) {
      renderings.insert(render(*engine, word));
    }
    for (const auto &rendered : renderings) {
      if (rendered.empty() || rendered == word) {
        continue;
      }
      if (rank > kMaxRankOverVietnamese && vietnamese.hasWord(rendered)) {
        continue;
      }
      std::cout << rendered << '\t' << word << '\n';
    }
  }
  return 0;
}
