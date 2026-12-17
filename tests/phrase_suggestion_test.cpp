#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "phrase_suggestion.h"

namespace {

areca::PhraseDictionary dictionary() {
  std::istringstream data("# chú thích\n"
                          "\n"
                          "Cộng hòa xã hội chủ nghĩa Việt Nam\t50\n"
                          "Cộng hoà xã hội chủ nghĩa Việt Nam\t50\n"
                          "Độc lập tự do hạnh phúc\t45\n"
                          "tự do hạnh phúc\t10\n"
                          "ăn quả nhớ kẻ trồng cây\t30\n"
                          "ăn quả nhớ người\t60\n"
                          "hai chữ\t99\n"
                          "một\t99\n"
                          "không có gì\t10\n"
                          "khó khăn lắm\t50\n");
  areca::PhraseDictionary result;
  result.load(data);
  return result;
}

std::vector<std::string> completions(const areca::PhraseDictionary &dict,
                                     const std::string &text) {
  std::vector<std::string> out;
  for (const auto &match : dict.match(text, 5)) {
    out.push_back(match.completion);
  }
  return out;
}

// Một chữ không còn gì để gợi ý; cụm trùng sau khi đổi chữ thường chỉ giữ một.
// "hòa" và "hoà" là hai cách đặt dấu khác nhau nên vẫn là hai cụm.
void testLoad() {
  auto dict = dictionary();
  assert(dict.size() == 9);
  std::istringstream again("CỘNG HÒA XÃ HỘI CHỦ NGHĨA VIỆT NAM\t1\n");
  dict.load(again);
  assert(dict.size() == 9);
}

// Chỉ gợi ý khi chữ cuối đã gõ xong, và giữ nguyên chữ hoa của cụm.
void testCompletesAfterSpace() {
  const auto dict = dictionary();
  assert(completions(dict, "cộng hòa ") ==
         std::vector<std::string>{"xã hội chủ nghĩa Việt Nam"});

  assert(completions(dict, "CỘNG HÒA XÃ ") ==
         std::vector<std::string>{"hội chủ nghĩa Việt Nam"});
}

// Gõ xong một chữ là gợi ý.
void testOneWord() {
  const auto dict = dictionary();
  assert((completions(dict, "cộng ") ==
          std::vector<std::string>{"hòa xã hội chủ nghĩa Việt Nam",
                                   "hoà xã hội chủ nghĩa Việt Nam"}));
  assert((completions(dict, "hai ") == std::vector<std::string>{"chữ"}));
  assert(completions(dict, "một ").empty());
  assert(completions(dict, "").empty());
}

// Khớp nhiều chữ hơn lên trước, cùng số chữ thì theo độ ưu tiên.
void testRanking() {
  const auto dict = dictionary();
  assert((completions(dict, "độc lập tự do ") ==
          std::vector<std::string>{"hạnh phúc"}));
  assert((completions(dict, "ăn quả nhớ ") ==
          std::vector<std::string>{"người", "kẻ trồng cây"}));
  assert((completions(dict, "ăn quả ") ==
          std::vector<std::string>{"nhớ người", "nhớ kẻ trồng cây"}));
}

// Chữ trước dấu kết câu thuộc câu khác.
void testSentenceBoundary() {
  const auto dict = dictionary();
  assert(completions(dict, "cộng. hòa ").empty());
  assert(completions(dict, "Xong rồi.\nCộng hòa ") ==
         std::vector<std::string>{"xã hội chủ nghĩa Việt Nam"});
  assert(completions(dict, "à, cộng hòa ") ==
         std::vector<std::string>{"xã hội chủ nghĩa Việt Nam"});
}

// Chữ đang gõ dở: gợi ý cả chữ đó và các chữ sau, thay cho phần đã gõ.
void testMidWord() {
  const auto dict = dictionary();
  const auto matches = dict.match("cộng h", 5);
  assert(matches.size() == 2);
  assert(matches[0].completion == "hòa xã hội chủ nghĩa Việt Nam");
  assert(matches[0].replaced == "h");
  assert((completions(dict, "độc lập tự d") ==
          std::vector<std::string>{"do hạnh phúc"}));
  assert((completions(dict, "ăn quả nhớ ng") ==
          std::vector<std::string>{"người"}));
  // Gõ đủ chữ mà chưa gõ dấu cách vẫn gợi ý tiếp, khớp đúng dấu lên trước.
  assert((completions(dict, "cộng hòa") ==
          std::vector<std::string>{"hòa xã hội chủ nghĩa Việt Nam",
                                   "hoà xã hội chủ nghĩa Việt Nam"}));
  // Chữ cuối của cụm đã gõ đủ thì không còn gì để gợi ý.
  assert(completions(dict, "ăn quả nhớ người").empty());
  // Kết thúc bằng dấu câu thì không gợi ý.
  assert(completions(dict, "cộng,").empty());
}

// Chữ gõ dở đứng một mình gợi ý theo chữ đầu các cụm, cần hai chữ cái. Khớp
// đúng dấu lên trước, giữ chữ hoa của chữ đang gõ.
void testMidWordWithoutContext() {
  const auto dict = dictionary();
  assert(completions(dict, "k").empty());
  assert(
      (completions(dict, "kho") == std::vector<std::string>{"khó", "không"}));
  assert(
      (completions(dict, "khô") == std::vector<std::string>{"không", "khó"}));
  const auto matches = dict.match("Đúng. Kh", 5);
  assert(matches.size() == 2);
  assert(matches[0].completion == "Khó");
  assert(matches[0].replaced == "Kh");
}

void testLimit() {
  const auto dict = dictionary();
  assert(dict.match("ăn quả ", 1).size() == 1);
  assert(dict.match("ăn quả ", 0).empty());
}

// Học cụm 2 tới 4 chữ cuối câu đang gõ; gõ lại thì cộng dồn.
void testLearn() {
  areca::PhraseDictionary learned;
  assert(!learned.learn("anh nhớ"));
  assert(!learned.learn("anh "));
  assert(learned.learn("Ừ. Anh nhớ em "));
  assert(learned.size() == 2);
  assert(learned.match("anh nhớ ", 5, 2).empty());
  assert(learned.learn("anh nhớ em "));
  assert((completions(learned, "anh nhớ ") == std::vector<std::string>{"em"}));
  assert(learned.match("anh nhớ ", 5, 2).size() == 1);
  assert(learned.learn("thật sự anh nhớ em "));
  assert(learned.size() == 3);

  std::ostringstream saved;
  learned.save(saved);
  std::istringstream reread(saved.str());
  areca::PhraseDictionary copy;
  copy.load(reread);
  assert(copy.size() == 3);
  assert(copy.match("anh nhớ ", 5, 3).size() == 1);
}

// Cụm người dùng hay gõ lên trước; bỏ gợi ý trùng hay chỉ nối dài gợi ý khác.
void testMerge() {
  const auto merged =
      areca::mergePhraseMatches({{"anh nhớ em", "em", ""}},
                                {{"anh nhớ em nhiều", "em nhiều", ""},
                                 {"anh nhớ lại", "lại", ""},
                                 {"anh nhớ em", "em", ""},
                                 {"anh nhớ ra", "ra", ""}},
                                2);
  assert(merged.size() == 2);
  assert(merged[0].completion == "em");
  assert(merged[1].completion == "lại");
}

void testPackagedData() {
  areca::PhraseDictionary dict;
  assert(dict.loadFile(ARECA_SOURCE_PHRASE_DATA_PATH));
  assert(dict.size() > 50000);
  assert(!dict.match("cảm ơn ", 5).empty());
  assert(!dict.match("Hôm nay bạn có ", 5).empty());
  assert(!dict.loadFile("/nonexistent/phrase-suggestions.tsv"));
}

} // namespace

int main() {
  testLoad();
  testCompletesAfterSpace();
  testOneWord();
  testRanking();
  testSentenceBoundary();
  testMidWord();
  testMidWordWithoutContext();
  testLimit();
  testLearn();
  testMerge();
  testPackagedData();
  std::cout << "Phrase suggestion tests passed\n";
  return 0;
}
