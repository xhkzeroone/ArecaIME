#pragma once

#include <cstddef>
#include <istream>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace areca {

// Cụm từ gợi ý: `completion` sẽ gõ ra thay cho `replaced`, là chữ đang gõ dở
// ngay trước con trỏ (rỗng nếu vừa gõ dấu cách), kèm cả cụm để ghi log.
struct PhraseMatch {
  std::string phrase;
  std::string completion;
  std::string replaced;
  // Số chữ đã gõ trước đó khớp đầu cụm; 0 khi chỉ khớp chữ đang gõ dở.
  std::size_t matchedWords = 0;
};

// Gõ xong một chữ là đủ để gợi ý chữ tiếp theo.
inline constexpr std::size_t kMinPhraseMatchedWords = 1;
// Chữ gõ dở đứng một mình, không có chữ trước khớp, cần ngần này chữ cái.
inline constexpr std::size_t kMinUnmatchedPartialLetters = 2;

// Cụm dài nhất người dùng gõ được ghi nhớ, và cụm ngắn nhất.
inline constexpr std::size_t kMaxLearnedPhraseWords = 4;
inline constexpr std::size_t kMinLearnedPhraseWords = 2;

// Từ điển cụm từ tiếng Việt dạng TSV "cụm từ<TAB>độ ưu tiên", độ ưu tiên là số
// lần cụm xuất hiện trong kho văn bản hoặc số lần người dùng gõ. Chỉ tra đoạn
// text Areca biết chắc nằm trước con trỏ.
class PhraseDictionary {
public:
  // Thêm các dòng từ `data`; dòng trống hay bắt đầu bằng "#" bị bỏ qua.
  void load(std::istream &data);
  // Trả về false nếu không mở được file.
  bool loadFile(const std::string &path);
  std::size_t size() const { return entries_.size(); }

  // Ghi nhận các cụm 2 tới 4 chữ vừa gõ xong ở cuối `textBeforeCursor`, mỗi
  // lần gõ lại cộng thêm một vào độ ưu tiên. Trả về true nếu có cụm mới ghi.
  bool learn(std::string_view textBeforeCursor);
  // Ghi ra cùng dạng TSV mà load() đọc được.
  void save(std::ostream &out) const;

  // Gợi ý chữ tiếp theo khi `textBeforeCursor` kết thúc bằng dấu cách, hoặc
  // chữ đang gõ dở cùng các chữ sau nó khi kết thúc bằng một chữ chưa xong.
  // Chữ gõ dở so không dấu, nên "kho" hay "khô" đều gợi ý "không". Chỉ xét câu
  // đang gõ: dấu kết câu hay xuống dòng mở câu mới. Cụm khớp nhiều chữ hơn lên
  // trước, rồi tới cụm khớp đúng dấu, rồi độ ưu tiên trong file. Bỏ qua cụm có
  // độ ưu tiên dưới `minPriority`.
  std::vector<PhraseMatch> match(std::string_view textBeforeCursor,
                                 std::size_t limit, int minPriority = 0) const;

  // Chữ đang gõ dở là nhiều chữ không dấu viết liền, như "anhyeuem": tách
  // thành các chữ có thật rồi thêm dấu theo cụm hay gặp nhất, ra "anh yêu em".
  // Rỗng khi không tách được hay chữ đó vốn là một chữ.
  std::vector<PhraseMatch> splitJoined(std::string_view textBeforeCursor) const;

  // `word` là đúng một chữ có trong từ điển, không phân biệt chữ hoa.
  bool hasWord(std::string_view word) const;

private:
  struct Entry {
    // Cụm giữ nguyên chữ hoa để gõ ra, và bản chữ thường để so.
    std::string text;
    std::string key;
    // Bản không dấu của `key`, để tra cụm theo chữ viết liền không dấu.
    std::string baseKey;
    std::size_t wordCount = 0;
    int priority = 0;
  };

  // Thêm cụm mới, hoặc cộng `priority` vào cụm đã có khi `accumulate`.
  void add(const std::vector<std::string> &words,
           const std::vector<std::string> &keys, int priority, bool accumulate);

  std::vector<Entry> entries_;
  // Tra theo chữ đầu của cụm để mỗi phím không phải duyệt cả từ điển.
  std::unordered_map<std::string, std::vector<std::size_t>> byFirstWord_;
  // Chữ đầu của các cụm, bỏ dấu rồi xếp thứ tự, để tìm chữ đang gõ dở khi
  // chưa có chữ nào trước nó khớp.
  std::set<std::pair<std::string, std::string>> firstWordsByBase_;
  // Mọi chữ không dấu có trong từ điển, kèm các cách viết có dấu và tổng độ
  // ưu tiên của các cụm chứa nó, để tách chữ viết liền.
  std::unordered_map<std::string, std::unordered_map<std::string, int>>
      wordsByBase_;
};

// Chữ tiếng Anh mà Telex gõ thành chữ khác, như "is" thành "í", tra theo chữ
// hiện ra. Dạng TSV "chữ hiện ra<TAB>chữ tiếng Anh", chữ hay gặp trước.
class TelexEnglishTable {
public:
  void load(std::istream &data);
  // Trả về false nếu không mở được file.
  bool loadFile(const std::string &path);
  std::size_t size() const { return size_; }
  // Các chữ tiếng Anh gõ ra `rendered` viết thường, hay gặp trước; nullptr
  // khi không có.
  const std::vector<std::string> *find(std::string_view rendered) const;

private:
  std::unordered_map<std::string, std::vector<std::string>> words_;
  std::size_t size_ = 0;
};

// Chữ đang gõ dở ở cuối `textBeforeCursor` là chữ Telex gõ ra từ chữ tiếng Anh
// trong `table`: thêm chữ tiếng Anh đó sau các gợi ý trong `matches`, vì gợi ý
// tiếng Việt ưu tiên hơn, nhưng danh sách đầy thì bỏ gợi ý cuối để luôn hiện.
std::vector<PhraseMatch> appendTelexEnglish(std::vector<PhraseMatch> matches,
                                            std::string_view textBeforeCursor,
                                            const TelexEnglishTable &table,
                                            std::size_t limit);

// Chọn gợi ý tiếng Anh khi chúng khớp nhiều chữ đã gõ hơn gợi ý tiếng Việt,
// như sau "of" hay "thank you", hoặc khi tiếng Việt không có gợi ý nào. Hoà thì
// giữ tiếng Việt, vì "to", "can", "an" cũng là chữ tiếng Việt.
std::vector<PhraseMatch>
choosePhraseLanguage(std::vector<PhraseMatch> vietnamese,
                     std::vector<PhraseMatch> english);

// Gộp gợi ý từ cụm người dùng hay gõ, xếp trước, với gợi ý từ kho văn bản. Bỏ
// gợi ý trùng hay chỉ nối thêm chữ vào gợi ý đã có.
std::vector<PhraseMatch> mergePhraseMatches(std::vector<PhraseMatch> preferred,
                                            std::vector<PhraseMatch> others,
                                            std::size_t limit);

} // namespace areca
