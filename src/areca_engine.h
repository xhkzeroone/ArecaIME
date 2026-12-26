#pragma once

#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <fcitx-utils/signals.h>
#include <fcitx/action.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <fcitx/menu.h>

#include "adaptive_wait.h"
#include "areca_config.h"
#include "bamboo_engine_adapter.h"
#include "ctrl_shift_chord.h"
#include "event_loop_post.h"
#include "forward_backspace_backend.h"
#include "input_scheduler.h"
#include "input_type_detector.h"
#include "native_backspace_backend.h"
#include "native_device.h"
#include "native_shift_select_backend.h"
#include "notification/input_method_announcement.h"
#include "phrase_suggestion.h"
#include "preedit_mode.h"
#include "redirect_mode.h"
#include "rewrite_mode.h"
#include "surrounding_reliability.h"
#include "surrounding_text_backend.h"
#include "uinput_backspace_backend.h"
#include "uinput_device.h"
#include "uinput_shift_select_backend.h"
#include "unmarked_rewrite_backend.h"
#include "virtual_keyboard_backspace_backend.h"
#include "virtual_keyboard_device.h"

namespace areca {

struct ReliabilityDecision {
  bool browserAutocomplete = false;
  bool useSurrounding = false;
};

class WindowFocusTracker;
class MouseClickTracker;

class ArecaEngine final : public fcitx::InputMethodEngineV2 {
public:
  explicit ArecaEngine(fcitx::Instance *instance);
  ~ArecaEngine() override;

  void keyEvent(const fcitx::InputMethodEntry &entry,
                fcitx::KeyEvent &event) override;
  std::string subMode(const fcitx::InputMethodEntry &entry,
                      fcitx::InputContext &inputContext) override;
  std::string subModeIconImpl(const fcitx::InputMethodEntry &entry,
                              fcitx::InputContext &inputContext) override;
  std::string overrideIcon(const fcitx::InputMethodEntry &entry) override;
  std::string subModeLabelImpl(const fcitx::InputMethodEntry &entry,
                               fcitx::InputContext &inputContext) override;
  void activate(const fcitx::InputMethodEntry &entry,
                fcitx::InputContextEvent &event) override;
  void deactivate(const fcitx::InputMethodEntry &entry,
                  fcitx::InputContextEvent &event) override;
  void reset(const fcitx::InputMethodEntry &entry,
             fcitx::InputContextEvent &event) override;

  const fcitx::Configuration *getConfig() const override;
  const fcitx::Configuration *
  getSubConfig(const std::string &path) const override;
  void setConfig(const fcitx::RawConfig &config) override;
  void setSubConfig(const std::string &path,
                    const fcitx::RawConfig &config) override;
  void reloadConfig() override;
  void save() override;

private:
  InputModeHandler &handlerFor(fcitx::InputContext &inputContext);
  PresentationMode effectivePresentationMode(fcitx::InputContext &inputContext);
  static const char *presentationModeName(PresentationMode mode);
  void switchPresentationMode(fcitx::InputContext &inputContext);
  // Chuyển qua lại giữa chế độ gõ đang dùng và Redirect.
  void toggleRedirectMode(fcitx::InputContext &inputContext);
  void setPresentationMode(fcitx::InputContext &inputContext,
                           PresentationMode next);
  SchedulerTiming timing(fcitx::InputContext &inputContext);
  bool debugEnabled() const { return config_.debug.value(); }
  RewriteBackendSelection
  selectRewriteBackend(fcitx::InputContext &inputContext,
                       const BambooResult &result);
  RewriteBackend *resolvePreferredSurroundingBackend();
  void handleSurroundingDeleteChecked(fcitx::InputContext &inputContext,
                                      bool confirmed);
  RewriteBackend *resolvePreferredShiftSelectBackend();
  RewriteBackend *resolvePreferredBackspaceBackend(bool preferHardware = false);
  RewriteBackend *resolveUnmarkedBackspaceBackend(bool preferHardware);
  // Virtual keyboard chỉ có khi compositor cấp phím ảo; Native không còn
  // trong menu.
  bool isBackendModeOffered(AppBackendMode mode);
  // Mode đã lưu cho app; mode mà máy này không hỗ trợ được coi là Tự động.
  AppBackendMode effectiveAppBackendMode(AppBackendMode saved);
  std::string describeAutoBackend(const std::string &appName);
  std::string describeShiftSelectBackend();
  std::string describeBackspaceBackend(bool preferHardware = false);
  ReliabilityDecision evaluateReliability(fcitx::InputContext &inputContext,
                                          const std::string &shownText,
                                          const std::string &program);
  std::string resolveProgram(fcitx::InputContext &inputContext,
                             RewriteInputState *state);
  void protectBackendVerdict(fcitx::InputContext &inputContext,
                             const char *reason);
  void clearBackendVerdictForLifecycle(fcitx::InputContext &inputContext,
                                       const char *eventName);
  bool backendVerdictProtected(fcitx::InputContext &inputContext) const;
  // Rewrite chỉ restore từ surrounding khi app đang dùng backend surrounding:
  // app phải xoá bằng phím thì snapshot của nó cũng không đáng tin.
  bool surroundingBackendInUse(fcitx::InputContext &inputContext);
  void noteRewriteBackendChoice(fcitx::InputContext &inputContext,
                                const RewriteBackend *backend);
  bool backspaceRecoveryEnabled() const;
  bool eraseFinalizedPreeditWord(
      fcitx::InputContext &inputContext, uint32_t backspaceCount,
      const PreeditModeHandler::FinalizedWordEraseDone &onDone);
  void notifyUinputUnavailable();
  void scheduleDeviceWarmup();
  void applyConfig();
  std::vector<MacroDefinition> macroDefinitions() const;

  void showBackendSelectionMenu(fcitx::InputContext &inputContext);
  void selectBackendForApp(fcitx::InputContext &inputContext,
                           std::string appName, AppBackendMode mode);
  bool isBackendSelecting(fcitx::InputContext &inputContext) const;
  bool handleBackendSelectionKey(fcitx::InputContext &inputContext,
                                 fcitx::KeyEvent &event);

  // Gợi ý emoji khi gõ ":từ" ở chế độ Rewrite.
  void refreshEmojiSuggestions(fcitx::InputContext &inputContext);
  bool isEmojiSuggesting(fcitx::InputContext &inputContext) const;
  void hideEmojiSuggestions(fcitx::InputContext &inputContext);
  bool handleEmojiSuggestionKey(fcitx::InputContext &inputContext,
                                fcitx::KeyEvent &event);
  void selectEmoji(fcitx::InputContext &inputContext, std::string emoji);

  // Gợi ý phần còn lại của cụm từ sau khi gõ xong một chữ ở chế độ Rewrite.
  // Tắt option thì không hàm nào chạy tới từ điển hay đổi panel.
  void refreshPhraseSuggestions(fcitx::InputContext &inputContext);
  bool isPhraseSuggesting(fcitx::InputContext &inputContext) const;
  // Ô mật khẩu, ô bí mật hay terminal: tắt gợi ý và học cụm từ.
  bool phraseSuggestionBlocked(fcitx::InputContext &inputContext);
  void hidePhraseSuggestions(fcitx::InputContext &inputContext);
  bool handlePhraseSuggestionKey(fcitx::InputContext &inputContext,
                                 fcitx::KeyEvent &event);
  // Danh sách đang hiện thì giữ Space rồi bấm 1..5 để chọn; nhả Space mà không
  // bấm số mới gõ ra dấu cách.
  bool handlePhraseSpaceChord(fcitx::InputContext &inputContext,
                              fcitx::KeyEvent &event);
  void releasePhraseSpace(fcitx::InputContext &inputContext);
  const PhraseMatch *phraseCandidate(fcitx::InputContext &inputContext,
                                     int index) const;
  // `fromDoubleSpace`: chọn bằng hai lần Space, bỏ bớt dấu cách thừa.
  void selectPhrase(fcitx::InputContext &inputContext, PhraseMatch match,
                    bool fromDoubleSpace = false);
  // Từ điển đọc xong chưa; lần gọi đầu bắt đầu đọc trên thread riêng.
  bool phraseDictionaryReady();
  // Từ điển tiếng Anh nạp riêng, chỉ khi bật gợi ý tiếng Anh.
  bool englishPhrasesReady();
  // Ghi nhớ cụm người dùng vừa gõ xong khi bật option học cụm từ.
  void learnPhrase(fcitx::InputContext &inputContext);
  void saveLearnedPhrases(bool wait);

  void initActions();
  void updateUI(fcitx::InputContext *ic);
  void updateInputMethodAction(fcitx::InputContext *ic);
  void updateCharsetAction(fcitx::InputContext *ic);
  void updatePresentationModeAction(fcitx::InputContext *ic);
  void updateSpellcheckAction(fcitx::InputContext *ic);
  void updateModernStyleAction(fcitx::InputContext *ic);
  void updateMacroAction(fcitx::InputContext *ic);
  void updateAutoCapitalizeAction(fcitx::InputContext *ic);
  void syncInputMethodEntryIcon(const fcitx::InputMethodEntry &entry);

  fcitx::Instance *instance_;
  ArecaConfig config_;
  AdvancedConfig advancedConfig_;
  MacroTableConfig macroTable_;
  AppProfilesConfig appProfiles_;
  uint64_t macroRevision_ = 1;
  uint64_t nextPreeditRecoveryTransactionId_ = 1;
  std::unordered_map<std::string, AppBackendMode> appBackendOverridesMap_;
  std::unordered_map<std::string, AppBackendMode> lastAutoBackendByApp_;
  // Backend rewrite gần nhất của mỗi app có phải surrounding không. Không xoá ở
  // reset để restore sau click vẫn biết app có dùng surrounding.
  std::unordered_map<std::string, bool> surroundingBackendByApp_;
  void rebuildAppBackendOverridesMap();
  PresentationMode activePresentationMode_ = PresentationMode::Rewrite;
  std::string inputMethodEntryIcon_;
  fcitx::FactoryFor<RewriteInputState> rewriteStateFactory_;
  fcitx::FactoryFor<PreeditInputState> preeditStateFactory_;
  bool backendVerdictContextKnown_ = false;
  fcitx::ICUUID backendVerdictContextId_{};
  SurroundingReliabilityState backendVerdict_;
  uint64_t backendVerdictProtectedUntil_ = 0;
  // Một trạng thái adaptive dùng chung để khi đổi giữa forward và uinput,
  // thông tin máy đang chậm không bị mất.
  AdaptiveWait adaptiveWait_;
  // Probe toàn cục chỉ cung cấp tín hiệu cho adaptiveWait_.
  SurroundingTextBackend surroundingBackend_;
  ForwardBackspaceBackend forwardBackspaceBackend_;
  UinputDevice uinputDevice_;
  UinputBackspaceBackend uinputBackspaceBackend_;
  UinputShiftSelectBackend uinputShiftSelectBackend_;
  NativeDevice nativeDevice_;
  NativeBackspaceBackend nativeBackspaceBackend_;
  NativeShiftSelectBackend nativeShiftSelectBackend_;
  VirtualKeyboardDevice virtualKeyboardDevice_;
  VirtualKeyboardBackspaceBackend virtualKeyboardBackspaceBackend_;
  // Cùng backend Backspace nhưng không marker, cho mục "Backspace không
  // marker". Bọc đúng instance gốc để Backspace uinput quay lại vẫn khớp
  // transaction.
  UnmarkedRewriteBackend unmarkedForwardBackspaceBackend_;
  UnmarkedRewriteBackend unmarkedUinputBackspaceBackend_;
  UnmarkedRewriteBackend unmarkedNativeBackspaceBackend_;
  std::unique_ptr<fcitx::EventSourceTime> deviceWarmupTimer_;
  EventLoopPostTask backendSelectionPost_;
  EventLoopPostTask emojiSelectionPost_;
  EventLoopPostTask phraseSelectionPost_;
  struct LoadedPhrases {
    std::unique_ptr<PhraseDictionary> corpus;
    std::unique_ptr<PhraseDictionary> learned;
  };
  std::unique_ptr<PhraseDictionary> phraseDictionary_;
  std::unique_ptr<PhraseDictionary> learnedPhrases_;
  std::future<LoadedPhrases> phraseDictionaryLoad_;
  struct LoadedEnglish {
    std::unique_ptr<PhraseDictionary> phrases;
    std::unique_ptr<TelexEnglishTable> telex;
  };
  std::unique_ptr<PhraseDictionary> englishPhrases_;
  std::unique_ptr<TelexEnglishTable> telexEnglish_;
  std::future<LoadedEnglish> englishPhrasesLoad_;
  bool learnedPhrasesDirty_ = false;
  // Lúc bấm Space gõ xong chữ gần nhất, 0 nếu phím sau đó không phải Space.
  uint64_t lastPhraseSpaceUsec_ = 0;
  // Gợi ý đầu đang hiện lúc bấm Space trước đó; Space đó gõ xong chữ nên hàng
  // gợi ý đã đổi sang chữ kế tiếp khi bấm Space lần hai.
  std::optional<PhraseMatch> lastPhraseSpaceMatch_;
  // Space đang giữ khi danh sách gợi ý hiện, chưa gõ ra.
  bool phraseSpaceHeld_ = false;
  // Enter vừa gõ: không hiện lại gợi ý tới phím kế tiếp, kể cả khi chữ đang gõ
  // được commit sau Enter.
  bool phraseDismissedByEnter_ = false;
  CtrlShiftChord ctrlShiftChord_;
  bool phraseSpaceChordUsed_ = false;
  bool replayingPhraseSpace_ = false;
  fcitx::Key phraseSpaceKey_;
  int phraseSpaceTime_ = 0;
  uint64_t phraseSpacePressUsec_ = 0;
  std::unique_ptr<fcitx::EventSourceTime> learnedPhrasesSaveTimer_;
  std::future<void> learnedPhrasesSave_;
  InputScheduler scheduler_;
  RewriteModeHandler rewriteHandler_;
  PreeditModeHandler preeditHandler_;
  RedirectModeHandler redirectHandler_;
  std::unique_ptr<WindowFocusTracker> focusTracker_;
  InputTypeDetector inputTypeDetector_;
  std::unique_ptr<MouseClickTracker> mouseTracker_;
  // Trạng thái phím bổ trợ (fcitx::KeyState) theo phím thật gần nhất.
  uint32_t modifierState_ = 0;
  std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>
      surroundingTextWatcher_;
  std::unique_ptr<InputMethodAnnouncement> inputMethodAnnouncement_;

  std::unique_ptr<fcitx::SimpleAction> inputMethodAction_;
  std::vector<std::unique_ptr<fcitx::SimpleAction>> inputMethodSubActions_;
  std::vector<std::string> inputMethodNames_;
  std::unique_ptr<fcitx::Menu> inputMethodMenu_;

  std::unique_ptr<fcitx::SimpleAction> charsetAction_;
  std::vector<std::unique_ptr<fcitx::SimpleAction>> charsetSubActions_;
  std::vector<std::string> charsetNames_;
  std::unique_ptr<fcitx::Menu> charsetMenu_;

  std::unique_ptr<fcitx::SimpleAction> presentationModeAction_;
  std::vector<std::unique_ptr<fcitx::SimpleAction>> presentationModeSubActions_;
  std::unique_ptr<fcitx::Menu> presentationModeMenu_;

  std::unique_ptr<fcitx::SimpleAction> spellcheckAction_;
  std::vector<std::unique_ptr<fcitx::SimpleAction>> spellcheckSubActions_;
  std::unique_ptr<fcitx::Menu> spellcheckMenu_;

  std::unique_ptr<fcitx::SimpleAction> modernStyleAction_;
  std::unique_ptr<fcitx::SimpleAction> macroAction_;
  std::unique_ptr<fcitx::SimpleAction> autoCapitalizeAction_;
  std::unique_ptr<fcitx::SimpleAction> settingsAction_;

  std::vector<fcitx::ScopedConnection> actionConnections_;
};

} // namespace areca
