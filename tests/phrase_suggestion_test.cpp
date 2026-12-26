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
      areca::mergePhraseMatches({{"anh nhớ em", "em", "", 0}},
                                {{"anh nhớ em nhiều", "em nhiều", "", 0},
                                 {"anh nhớ lại", "lại", "", 0},
                                 {"anh nhớ em", "em", "", 0},
                                 {"anh nhớ ra", "ra", "", 0}},
                                2);
  assert(merged.size() == 2);
  assert(merged[0].completion == "em");
  assert(merged[1].completion == "lại");
}

// Bên nào khớp nhiều chữ đã gõ hơn thì gợi ý bên đó; hoà hay cùng không khớp
// thì giữ tiếng Việt, tiếng Việt trống mới tới tiếng Anh.
void testLanguageChoice() {
  std::istringstream viData("to lớn\t50\ncon đường\t40\nthế giới\t30\n");
  std::istringstream enData("of the\t90\nto the\t80\nthe world\t70\n"
                            "thank you very much\t60\none of the\t50\n");
  areca::PhraseDictionary vi;
  areca::PhraseDictionary en;
  vi.load(viData);
  en.load(enData);
  const auto choose = [&](const std::string &text) {
    std::vector<std::string> out;
    for (const auto &match :
         areca::choosePhraseLanguage(vi.match(text, 5), en.match(text, 5))) {
      out.push_back(match.completion);
    }
    return out;
  };
  assert((choose("one of ") == std::vector<std::string>{"the"}));
  assert((choose("thank you ") == std::vector<std::string>{"very much"}));
  // "to" có cả hai bên, khớp một chữ như nhau.
  assert((choose("rất to ") == std::vector<std::string>{"lớn"}));
  // Gõ dở không có chữ trước khớp: "th" hợp cả "thế" lẫn "the", "thank".
  assert((choose("th") == std::vector<std::string>{"thế"}));
  // Telex gõ "of" ra "ò": so không dấu nên vẫn gợi ý, và thay luôn "ò".
  const auto telex =
      areca::choosePhraseLanguage(vi.match("one ò", 5), en.match("one ò", 5));
  assert(!telex.empty() && telex[0].completion == "of the" &&
         telex[0].replaced == "ò");
  const auto after =
      areca::choosePhraseLanguage(vi.match("to th", 5), en.match("to th", 5));
  assert(!after.empty() && after[0].completion == "the" &&
         after[0].replaced == "th" && after[0].matchedWords == 1);
}

void testSplitJoined() {
  std::istringstream data("anh yêu em\t30\n"
                          "anh ấy\t50\n"
                          "đi học\t40\n"
                          "tôi đi\t10\n"
                          "tôi là\t60\n");
  areca::PhraseDictionary dict;
  dict.load(data);
  const auto joined = dict.splitJoined("nói anhyeuem");
  assert(joined.size() == 1);
  assert(joined[0].completion == "anh yêu em");
  assert(joined[0].replaced == "anhyeuem");
  // "tôi đi" + "học" và "tôi" + "đi học" cùng số mảnh: lấy cách có chữ và
  // cụm hay gặp hơn.
  assert(dict.splitJoined("toidihoc")[0].completion == "tôi đi học");
  // Viết hoa chữ đầu như chữ đã gõ.
  assert(dict.splitJoined("Anhyeuem")[0].completion == "Anh yêu em");
  // Chữ vốn có thật, chữ không tách được, hay đã gõ xong thì không gợi ý.
  assert(dict.splitJoined("anh").empty());
  assert(dict.splitJoined("anhyeuemz").empty());
  assert(dict.splitJoined("anhyeuem ").empty());
  // Toàn chữ lẻ, không cụm nào khớp, thì không đoán dấu.
  assert(dict.splitJoined("emanh").empty());
}

void testHasWord() {
  const auto dict = dictionary();
  assert(dict.hasWord("cộng") && dict.hasWord("Cộng") && dict.hasWord("HÒA"));
  assert(!dict.hasWord("cộng hòa") && !dict.hasWord("cong") &&
         !dict.hasWord("") && !dict.hasWord("hai,"));
}

// Chữ tiếng Anh Telex gõ thành chữ khác: gợi ý lại sau gợi ý tiếng Việt.
void testTelexEnglish() {
  std::istringstream data("# chú thích\n"
                          "í\tis\n"
                          "á\tas\n"
                          "mĩ\tmix\n"
                          "há\thas\n"
                          "lót\tlost\n"
                          "lót\tlots\n"
                          "lót\tlost\n");
  areca::TelexEnglishTable table;
  table.load(data);
  assert(table.size() == 6);
  const auto alone = [&](const std::string &text) {
    std::vector<std::string> out;
    for (const auto &match : areca::appendTelexEnglish({}, text, table, 5)) {
      out.push_back(match.completion);
    }
    return out;
  };
  assert((alone("í") == std::vector<std::string>{"is"}));
  assert((alone("đây á") == std::vector<std::string>{"as"}));
  // Viết hoa chữ đầu như chữ đã gõ.
  assert((alone("Mĩ") == std::vector<std::string>{"Mix"}));
  assert(areca::appendTelexEnglish({}, "í", table, 5)[0].replaced == "í");
  // Vừa gõ dấu cách, hay chữ không có trong bảng, thì thôi.
  assert(alone("í ").empty());
  assert(alone("có").empty());

  // Xếp sau gợi ý tiếng Việt; danh sách đầy thì bỏ gợi ý cuối để vẫn hiện.
  std::vector<areca::PhraseMatch> vietnamese;
  for (const auto *word : {"háo", "hái", "hát", "hán", "Hà"}) {
    vietnamese.push_back({word, word, "há", 0});
  }
  const auto full = areca::appendTelexEnglish(vietnamese, "há", table, 5);
  assert(full.size() == 5);
  assert(full[0].completion == "háo" && full[3].completion == "hán");
  assert(full[4].completion == "has" && full[4].replaced == "há");
  const std::vector<areca::PhraseMatch> two{{"lọt", "lọt", "lót", 0},
                                            {"lốt", "lốt", "lót", 0}};
  const auto both = areca::appendTelexEnglish(two, "lót", table, 5);
  assert(both.size() == 4);
  assert(both[2].completion == "lost" && both[3].completion == "lots");
  // Đã có trong danh sách thì không thêm lần nữa.
  const std::vector<areca::PhraseMatch> shown{{"is", "is", "í", 0}};
  assert(areca::appendTelexEnglish(shown, "í", table, 5).size() == 1);
}

void testPackagedTelexEnglish() {
  areca::TelexEnglishTable table;
  assert(table.loadFile(ARECA_SOURCE_TELEX_EN_DATA_PATH));
  assert(table.size() > 100);
  const auto first = [&](const char *rendered) {
    const auto *words = table.find(rendered);
    return words ? words->front() : std::string();
  };
  assert(first("í") == "is" && first("á") == "as" && first("mĩ") == "mix");
  assert(first("há") == "has" && first("tét") == "test");
  // Chữ sai quy tắc thì gõ xong Bamboo khôi phục lại chữ tiếng Anh, còn chữ
  // không dấu như "sory" của "sorry" không phải chữ tiếng Việt.
  assert(!table.find("táté") && !table.find("fỏ") && !table.find("sory"));
  // Tên riêng và chữ tiếng Anh hiếm không chen vào chữ tiếng Việt hay gặp.
  assert(!table.find("sách") && !table.find("đến") && !table.find("quên"));
  assert(!table.loadFile("/nonexistent/telex-english.tsv"));
}

void testPackagedData() {
  areca::PhraseDictionary dict;
  assert(dict.loadFile(ARECA_SOURCE_PHRASE_DATA_PATH));
  assert(dict.size() > 50000);
  assert(!dict.match("cảm ơn ", 5).empty());
  assert(!dict.match("Hôm nay bạn có ", 5).empty());
  assert(!dict.loadFile("/nonexistent/phrase-suggestions.tsv"));
  const auto joined = dict.splitJoined("anhyeuem");
  assert(!joined.empty() && joined[0].completion == "anh yêu em");
  // Thành ngữ nạp thêm sau kho báo chí: gõ nửa đầu ra nửa sau.
  assert(dict.loadFile(ARECA_SOURCE_PHRASE_IDIOM_DATA_PATH));
  const auto proverb = dict.match("có công mài sắt ", 5);
  assert(!proverb.empty() && proverb[0].completion == "có ngày nên kim");
}

void testPackagedEnglishData() {
  areca::PhraseDictionary vi;
  areca::PhraseDictionary en;
  assert(vi.loadFile(ARECA_SOURCE_PHRASE_DATA_PATH));
  assert(en.loadFile(ARECA_SOURCE_PHRASE_EN_DATA_PATH));
  assert(en.size() > 50000);
  // Mẩu câu toàn tiếng Anh đã bỏ khỏi dữ liệu tiếng Việt.
  assert(vi.match("of ", 5).empty());
  const auto after = [&](const std::string &text) {
    return areca::choosePhraseLanguage(vi.match(text, 5), en.match(text, 5));
  };
  assert(!after("thank you ").empty());
  assert(!after("one of ").empty());
  const auto vietnamese = after("cảm ơn ");
  assert(!vietnamese.empty() &&
         vietnamese[0].completion == vi.match("cảm ơn ", 5)[0].completion);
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
  testLanguageChoice();
  testSplitJoined();
  testHasWord();
  testTelexEnglish();
  testPackagedData();
  testPackagedEnglishData();
  testPackagedTelexEnglish();
  std::cout << "Phrase suggestion tests passed\n";
  return 0;
}
