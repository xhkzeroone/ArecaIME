#include "areca_engine.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <fcitx-utils/event.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/userinterfacemanager.h>

#include "phrase_suggestion.h"

namespace areca {

namespace {

// Chọn bằng Space+1..Space+5 nên không hiện quá số phím tắt.
constexpr std::size_t kMaxPhraseCandidates = 5;

// Cụm người dùng gõ ít nhất ngần này lần mới gợi ý lại, để chữ gõ một lần hay
// gõ sai không hiện mãi.
constexpr int kMinLearnedPhraseRepeats = 2;
// Ghi file sau lần học đầu một lúc để gom các lần học kế tiếp.
constexpr uint64_t kLearnedPhraseSaveUsec = 30'000'000;
// Hai lần Space nhấn cách nhau không quá ngần này thì lần sau chọn gợi ý đầu.
constexpr uint64_t kPhraseDoubleSpaceUsec = 300'000;

// Cụm đã học nằm cùng chỗ dữ liệu người dùng khác của fcitx5.
std::string learnedPhrasePath() {
  std::filesystem::path dir;
  if (const char *dataHome = std::getenv("XDG_DATA_HOME");
      dataHome && *dataHome) {
    dir = dataHome;
  } else if (const char *home = std::getenv("HOME"); home && *home) {
    dir = std::filesystem::path(home) / ".local/share";
  } else {
    return {};
  }
  return dir / "fcitx5/areca/phrase-history.tsv";
}

// Ghi file tạm rồi đổi tên để tắt máy giữa chừng không làm hỏng file cũ.
void writeLearnedPhrases(const std::string &path, const std::string &data) {
  if (path.empty()) {
    return;
  }
  std::error_code error;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(),
                                      error);
  const auto temporary = path + ".tmp";
  {
    std::ofstream out(temporary, std::ios::trunc);
    out << data;
    if (!out.flush()) {
      return;
    }
  }
  std::filesystem::rename(temporary, path, error);
}

class PhraseCandidateWord final : public fcitx::CandidateWord {
public:
  PhraseCandidateWord(PhraseMatch match,
                      std::function<void(const PhraseMatch &)> onSelect)
      : fcitx::CandidateWord(fcitx::Text(match.completion)),
        match_(std::move(match)), onSelect_(std::move(onSelect)) {}

  void select(fcitx::InputContext *) const override {
    if (onSelect_) {
      onSelect_(match_);
    }
  }
  const PhraseMatch &match() const { return match_; }

private:
  PhraseMatch match_;
  std::function<void(const PhraseMatch &)> onSelect_;
};

} // namespace

bool ArecaEngine::phraseDictionaryReady() {
  if (phraseDictionary_) {
    return true;
  }
  // Chỉ đọc file khi người dùng bật gợi ý cụm từ lần đầu, và đọc trên thread
  // riêng vì file vài MB làm khựng phím nếu đọc trong event loop.
  if (!phraseDictionaryLoad_.valid()) {
    phraseDictionaryLoad_ = std::async(std::launch::async, [] {
      LoadedPhrases loaded{std::make_unique<PhraseDictionary>(),
                           std::make_unique<PhraseDictionary>()};
      loaded.corpus->loadFile(ARECA_PHRASE_DATA_PATH);
      // Thành ngữ, tục ngữ và câu nói thường ngày mà kho báo chí hiếm có.
      loaded.corpus->loadFile(ARECA_PHRASE_IDIOM_DATA_PATH);
      loaded.learned->loadFile(learnedPhrasePath());
      return loaded;
    });
    return false;
  }
  if (phraseDictionaryLoad_.wait_for(std::chrono::seconds(0)) !=
      std::future_status::ready) {
    return false;
  }
  auto loaded = phraseDictionaryLoad_.get();
  phraseDictionary_ = std::move(loaded.corpus);
  learnedPhrases_ = std::move(loaded.learned);
  if (!phraseDictionary_->size()) {
    FCITX_ERROR() << "areca: phrase suggestion cannot read "
                  << ARECA_PHRASE_DATA_PATH;
  }
  return true;
}

bool ArecaEngine::englishPhrasesReady() {
  if (englishPhrases_) {
    return true;
  }
  if (!englishPhrasesLoad_.valid()) {
    englishPhrasesLoad_ = std::async(std::launch::async, [] {
      LoadedEnglish loaded{std::make_unique<PhraseDictionary>(),
                           std::make_unique<TelexEnglishTable>()};
      loaded.phrases->loadFile(ARECA_PHRASE_EN_DATA_PATH);
      // Chữ tiếng Anh Telex gõ thành chữ khác, như "is" thành "í".
      loaded.telex->loadFile(ARECA_TELEX_EN_DATA_PATH);
      return loaded;
    });
    return false;
  }
  if (englishPhrasesLoad_.wait_for(std::chrono::seconds(0)) !=
      std::future_status::ready) {
    return false;
  }
  auto loaded = englishPhrasesLoad_.get();
  englishPhrases_ = std::move(loaded.phrases);
  telexEnglish_ = std::move(loaded.telex);
  if (!englishPhrases_->size()) {
    FCITX_ERROR() << "areca: phrase suggestion cannot read "
                  << ARECA_PHRASE_EN_DATA_PATH;
  }
  if (!telexEnglish_->size()) {
    FCITX_ERROR() << "areca: phrase suggestion cannot read "
                  << ARECA_TELEX_EN_DATA_PATH;
  }
  return true;
}

void ArecaEngine::learnPhrase(fcitx::InputContext &inputContext) {
  if (phraseSuggestionBlocked(inputContext) ||
      effectivePresentationMode(inputContext) != PresentationMode::Rewrite ||
      !phraseDictionaryReady()) {
    return;
  }
  auto *state = inputContext.propertyFor(&rewriteStateFactory_);
  if (!state || !learnedPhrases_->learn(state->knownTextBeforeCursor)) {
    return;
  }
  learnedPhrasesDirty_ = true;
  // Gom nhiều lần học vào một lần ghi file.
  if (!learnedPhrasesSaveTimer_) {
    learnedPhrasesSaveTimer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kLearnedPhraseSaveUsec,
        0, [this](fcitx::EventSourceTime *, uint64_t) {
          auto timer = std::move(learnedPhrasesSaveTimer_);
          saveLearnedPhrases(false);
          return true;
        });
    learnedPhrasesSaveTimer_->setOneShot();
  }
}

void ArecaEngine::saveLearnedPhrases(bool wait) {
  if (!learnedPhrasesDirty_ || !learnedPhrases_) {
    return;
  }
  learnedPhrasesDirty_ = false;
  std::ostringstream data;
  learnedPhrases_->save(data);
  if (learnedPhrasesSave_.valid()) {
    learnedPhrasesSave_.wait();
  }
  learnedPhrasesSave_ =
      std::async(std::launch::async, [data = std::move(data).str()] {
        writeLearnedPhrases(learnedPhrasePath(), data);
      });
  if (wait) {
    learnedPhrasesSave_.wait();
  }
}

bool ArecaEngine::phraseSuggestionBlocked(fcitx::InputContext &inputContext) {
  // Ô mật khẩu, ô bí mật và terminal: không gợi ý, không học. Terminal gõ lệnh
  // chứ không gõ câu, và chữ gõ ở đó thường là thứ không nên ghi lại.
  return inputContext.capabilityFlags().testAny(
             fcitx::CapabilityFlag::PasswordOrSensitive) ||
         inputTypeDetector_.isTerminal(
             resolveProgram(inputContext,
                            inputContext.propertyFor(&rewriteStateFactory_)),
             inputContext.frontend());
}

bool ArecaEngine::isPhraseSuggesting(fcitx::InputContext &inputContext) const {
  auto *candList = inputContext.inputPanel().candidateList().get();
  auto *commonList = dynamic_cast<fcitx::CommonCandidateList *>(candList);
  return commonList && !commonList->empty() &&
         dynamic_cast<const PhraseCandidateWord *>(&commonList->candidate(0)) !=
             nullptr;
}

void ArecaEngine::hidePhraseSuggestions(fcitx::InputContext &inputContext) {
  if (!isPhraseSuggesting(inputContext)) {
    return;
  }
  inputContext.inputPanel().reset();
  inputContext.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel,
                                   true);
}

void ArecaEngine::refreshPhraseSuggestions(fcitx::InputContext &inputContext) {
  // Danh sách emoji đang mở thì để yên, vì người dùng đang chọn emoji.
  if (!config_.phraseSuggestion.value() || isBackendSelecting(inputContext) ||
      isEmojiSuggesting(inputContext) || phraseDismissedByEnter_ ||
      phraseSuggestionBlocked(inputContext) ||
      effectivePresentationMode(inputContext) != PresentationMode::Rewrite) {
    hidePhraseSuggestions(inputContext);
    return;
  }
  auto *state = inputContext.propertyFor(&rewriteStateFactory_);
  std::vector<PhraseMatch> matches;
  if (state && phraseDictionaryReady()) {
    const auto &text = state->knownTextBeforeCursor;
    matches = mergePhraseMatches(
        config_.phraseLearning.value()
            ? learnedPhrases_->match(text, kMaxPhraseCandidates,
                                     kMinLearnedPhraseRepeats)
            : std::vector<PhraseMatch>(),
        config_.phraseSuggestionEnglish.value() && englishPhrasesReady()
            ? choosePhraseLanguage(
                  phraseDictionary_->match(text, kMaxPhraseCandidates),
                  englishPhrases_->match(text, kMaxPhraseCandidates))
            : phraseDictionary_->match(text, kMaxPhraseCandidates),
        kMaxPhraseCandidates);
    // Chữ không dấu gõ liền như "anhyeuem": gợi ý tách và thêm dấu lên đầu.
    matches = mergePhraseMatches(phraseDictionary_->splitJoined(text),
                                 std::move(matches), kMaxPhraseCandidates);
    // Chữ tiếng Anh Telex gõ thành chữ khác, như "is" ra "í": gợi ý lại, xếp
    // sau gợi ý tiếng Việt.
    if (config_.phraseSuggestionEnglish.value() && englishPhrasesReady()) {
      matches = appendTelexEnglish(std::move(matches), text, *telexEnglish_,
                                   kMaxPhraseCandidates);
    }
  }
  if (matches.empty()) {
    hidePhraseSuggestions(inputContext);
    return;
  }
  if (debugEnabled()) {
    FCITX_INFO() << "areca: phrase suggest first=" << matches.front().phrase
                 << " count=" << matches.size();
  }

  auto candList = std::make_unique<fcitx::CommonCandidateList>();
  candList->setLayoutHint(fcitx::CandidateLayoutHint::Horizontal);
  candList->setPageSize(static_cast<int>(matches.size()));
  // Số thứ tự vừa tách các gợi ý nhiều chữ trên hàng ngang, vừa cho biết
  // giữ Space bấm số nào để chọn gợi ý đó.
  std::vector<std::string> labels;
  for (std::size_t i = 1; i <= matches.size(); ++i) {
    labels.push_back(std::to_string(i) + ".");
  }
  candList->setLabels(labels);
  auto inputContextWatch = inputContext.watch();
  for (auto &match : matches) {
    candList->append(std::make_unique<PhraseCandidateWord>(
        std::move(match), [this, inputContextWatch](const PhraseMatch &chosen) {
          // Chọn bằng chuột tới từ UI: đưa sang pha post để không sửa panel
          // ngay trong lúc UI đang duyệt danh sách.
          phraseSelectionPost_.schedule([this, inputContextWatch, chosen]() {
            if (auto *ic = inputContextWatch.get()) {
              selectPhrase(*ic, chosen);
            }
          });
        }));
  }
  candList->setGlobalCursorIndex(0);

  auto &panel = inputContext.inputPanel();
  panel.reset();
  panel.setCandidateList(std::move(candList));
  inputContext.updateUserInterface(fcitx::UserInterfaceComponent::InputPanel,
                                   true);
}

void ArecaEngine::selectPhrase(fcitx::InputContext &inputContext,
                               PhraseMatch match, bool fromDoubleSpace) {
  hidePhraseSuggestions(inputContext);
  if (debugEnabled()) {
    FCITX_INFO() << "areca: phrase select completion=" << match.completion
                 << " replaced=" << match.replaced;
  }
  lastPhraseSpaceUsec_ = 0;
  lastPhraseSpaceMatch_.reset();
  // Kèm dấu cách để gõ tiếp chữ sau, và để gợi ý cho chữ kế tiếp hiện luôn.
  auto completion = std::move(match.completion) + ' ';
  // Đang gõ dở một chữ: xoá chữ đó rồi gõ cả chữ gợi ý. Chữ trước con trỏ chỉ
  // biết chắc lúc tới lượt, đã đổi thì bỏ qua thay vì xoá nhầm.
  if (!match.replaced.empty()) {
    scheduler_.enqueueReplacement(
        inputContext, std::move(completion),
        [this, replaced = std::move(match.replaced)](fcitx::InputContext &ic) {
          auto *state = ic.propertyFor(&rewriteStateFactory_);
          return state && state->knownTextBeforeCursor.ends_with(replaced)
                     ? replaced
                     : std::string();
        });
    return;
  }
  // Space đầu của cú bấm đúp gõ ra dấu cách thứ hai khi chữ trước đã có sẵn
  // dấu cách, như sau một gợi ý vừa chọn: xoá dấu cách thừa đó.
  auto *state = inputContext.propertyFor(&rewriteStateFactory_);
  if (fromDoubleSpace && state &&
      state->knownTextBeforeCursor.ends_with("  ")) {
    scheduler_.enqueueReplacement(
        inputContext, std::move(completion),
        [](fcitx::InputContext &) { return std::string(" "); });
    return;
  }
  // Xếp sau các phím đang chờ để phần đuôi nằm đúng sau chữ vừa gõ.
  scheduler_.enqueueInsertion(inputContext, std::move(completion));
}

const PhraseMatch *
ArecaEngine::phraseCandidate(fcitx::InputContext &inputContext,
                             int index) const {
  auto *commonList = dynamic_cast<fcitx::CommonCandidateList *>(
      inputContext.inputPanel().candidateList().get());
  if (!commonList || index < 0 || index >= commonList->size()) {
    return nullptr;
  }
  const auto *word =
      dynamic_cast<const PhraseCandidateWord *>(&commonList->candidate(index));
  return word ? &word->match() : nullptr;
}

bool ArecaEngine::handlePhraseSuggestionKey(fcitx::InputContext &inputContext,
                                            fcitx::KeyEvent &event) {
  if (event.isRelease()) {
    return false;
  }
  const auto key = event.key().normalize();
  if (key.states() != fcitx::KeyStates{fcitx::KeyState::Shift} ||
      key.sym() != FcitxKey_space) {
    return false;
  }
  const auto *match = phraseCandidate(inputContext, 0);
  if (!match) {
    return false;
  }
  selectPhrase(inputContext, *match);
  return true;
}

bool ArecaEngine::handlePhraseSpaceChord(fcitx::InputContext &inputContext,
                                         fcitx::KeyEvent &event) {
  if (replayingPhraseSpace_) {
    return false;
  }
  const auto key = event.key().normalize();
  const bool space = !key.states() && key.sym() == FcitxKey_space;
  if (!phraseSpaceHeld_) {
    // Danh sách đang hiện thì chưa gõ dấu cách lúc nhấn, đợi xem người dùng
    // có bấm số trong lúc giữ Space không.
    if (event.isRelease() || !space || !phraseCandidate(inputContext, 0)) {
      return false;
    }
    phraseSpaceHeld_ = true;
    phraseSpaceChordUsed_ = false;
    phraseSpaceKey_ = event.rawKey();
    phraseSpaceTime_ = event.time();
    phraseSpacePressUsec_ = fcitx::now(CLOCK_MONOTONIC);
    return true;
  }
  if (space) {
    // Space tự lặp khi giữ lâu: bỏ qua, nhả ra mới tính.
    if (event.isRelease()) {
      phraseSpaceHeld_ = false;
      if (!phraseSpaceChordUsed_) {
        releasePhraseSpace(inputContext);
      }
    }
    return true;
  }
  const bool digit =
      !key.states() && key.sym() >= FcitxKey_1 && key.sym() <= FcitxKey_5;
  if (digit) {
    // Đang giữ Space thì phím số chỉ để chọn, kể cả số quá số gợi ý.
    if (!event.isRelease()) {
      if (const auto *match = phraseCandidate(
              inputContext, static_cast<int>(key.sym() - FcitxKey_1))) {
        phraseSpaceChordUsed_ = true;
        selectPhrase(inputContext, *match);
      }
    }
    return true;
  }
  if (event.isRelease()) {
    return false;
  }
  // Gõ nhanh chồng phím, nhấn chữ kế tiếp khi chưa nhả Space: gõ dấu cách
  // trước rồi mới tới phím này cho đúng thứ tự.
  phraseSpaceHeld_ = false;
  if (!phraseSpaceChordUsed_) {
    releasePhraseSpace(inputContext);
  }
  return false;
}

void ArecaEngine::releasePhraseSpace(fcitx::InputContext &inputContext) {
  // Hai lần Space liền nhau, lần sau nhả mà không bấm số: chọn gợi ý đầu.
  if (lastPhraseSpaceUsec_ != 0 &&
      phraseSpacePressUsec_ - lastPhraseSpaceUsec_ <= kPhraseDoubleSpaceUsec) {
    // Chọn gợi ý đang hiện lúc bấm Space đầu, kèm xoá dấu cách Space đó đã gõ
    // sau chữ đang gõ dở.
    if (lastPhraseSpaceMatch_) {
      auto match = std::move(*lastPhraseSpaceMatch_);
      lastPhraseSpaceMatch_.reset();
      if (!match.replaced.empty()) {
        match.replaced += ' ';
      }
      selectPhrase(inputContext, std::move(match), true);
      return;
    }
    if (const auto *match = phraseCandidate(inputContext, 0)) {
      selectPhrase(inputContext, *match, true);
      return;
    }
  }
  std::optional<PhraseMatch> shown;
  if (const auto *match = phraseCandidate(inputContext, 0)) {
    shown = *match;
  }
  // Gõ dấu cách đã hoãn qua đúng đường phím thường, để Bamboo kết thúc chữ
  // và kiểm tra chính tả như khi nhấn Space.
  const auto *entry = instance_->inputMethodEntry(&inputContext);
  fcitx::KeyEvent replay(&inputContext, phraseSpaceKey_, false,
                         phraseSpaceTime_);
  replayingPhraseSpace_ = true;
  if (entry) {
    keyEvent(*entry, replay);
  }
  replayingPhraseSpace_ = false;
  if (!replay.accepted()) {
    inputContext.forwardKey(phraseSpaceKey_, false);
    inputContext.forwardKey(phraseSpaceKey_, true);
  }
  lastPhraseSpaceUsec_ = phraseSpacePressUsec_;
  lastPhraseSpaceMatch_ = std::move(shown);
}

} // namespace areca
