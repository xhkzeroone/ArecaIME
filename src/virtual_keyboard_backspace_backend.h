#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <fcitx-utils/event.h>
#include <fcitx-utils/trackableobject.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>

#include "rewrite_backend.h"
#include "virtual_keyboard_device.h"
#include "virtual_keyboard_keymap.h"

namespace areca {

// Xoá và gõ lại chữ hoàn toàn bằng phím ảo, không commitString: Backspace và
// chữ mới đi chung một kênh nên compositor giữ đúng thứ tự. Chỉ dùng khi chọn
// Virtual keyboard cho ứng dụng.
class VirtualKeyboardBackspaceBackend final : public RewriteBackend {
public:
  using DebugProvider = std::function<bool()>;
  // Trạng thái phím bổ trợ của bàn phím thật, theo bit fcitx::KeyState (trùng
  // bit modifier thật của XKB).
  using ModifierStateProvider = std::function<uint32_t()>;

  VirtualKeyboardBackspaceBackend(
      fcitx::EventLoop &eventLoop, VirtualKeyboardDevice &device,
      DebugProvider debugProvider,
      ModifierStateProvider modifierStateProvider = {});
  ~VirtualKeyboardBackspaceBackend() override;

  VirtualKeyboardBackspaceBackend(const VirtualKeyboardBackspaceBackend &) =
      delete;
  VirtualKeyboardBackspaceBackend &
  operator=(const VirtualKeyboardBackspaceBackend &) = delete;

  const char *name() const override { return "virtual-keyboard-backspace"; }
  MarkerDelivery markerDelivery() const override {
    return MarkerDelivery::Typed;
  }
  ApplyStatus apply(fcitx::InputContext &inputContext, const RewritePlan &plan,
                    RewriteDone onDone) override;

  bool isAvailable();
  bool hasPending() const { return transactionId_ != 0; }
  // Đang gõ hoặc còn chờ phím ảo dội về fcitx5.
  bool expectsEcho() const { return hasPending() || echoDeadlineUsec_ != 0; }
  // Phím ảo đi vào ứng dụng rồi quay lại fcitx5; chuyển thẳng cho ứng dụng
  // thay vì để Bamboo xử lý lại.
  bool handleKeyEvent(fcitx::KeyEvent &event);

  // Compositor không trả lời trong khoảng này thì coi như hỏng.
  static constexpr uint32_t SyncTimeoutMs = 3000;
  // Phím dội về muộn vẫn được nhận trong khoảng này sau khi xong.
  static constexpr uint64_t EchoGraceUsec = 1000ULL * 1000;

private:
  bool sendNextBurst();
  bool tapKey(uint32_t evdevKeycode);
  uint32_t modifierState() const;
  void onBurstSynced(uint64_t transactionId, bool ok);
  void armSyncTimeout();
  void complete(RewriteOutcome outcome);
  void completeWithoutSending();
  void clearPending();
  void clearEcho();

  fcitx::EventLoop &eventLoop_;
  VirtualKeyboardDevice &device_;
  DebugProvider debugProvider_;
  ModifierStateProvider modifierStateProvider_;

  std::unique_ptr<fcitx::EventSourceTime> syncTimeout_;
  fcitx::TrackableObjectReference<fcitx::InputContext> inputContext_;
  RewriteDone onDone_;
  uint64_t transactionId_ = 0;
  uint32_t deletesLeft_ = 0;
  bool markerBurstPending_ = false;
  std::deque<std::vector<uint32_t>> bursts_;

  fcitx::TrackableObjectReference<fcitx::InputContext> echoContext_;
  // Phím đã phát chờ dội về, nhận ra bằng cặp (keycode XKB, thời điểm). Thời
  // điểm do Areca tự đánh số từ nhỏ nên không trùng phím thật: phím người dùng
  // gõ giữa chừng không bị nuốt nhầm như khi chỉ so ký tự.
  std::deque<std::pair<uint32_t, uint32_t>> pendingEcho_;
  uint32_t nextKeyTimeMs_ = 1;
  uint64_t echoDeadlineUsec_ = 0;
};

} // namespace areca
