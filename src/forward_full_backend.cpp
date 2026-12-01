#include "forward_full_backend.h"

#include <cstdint>
#include <string_view>
#include <utility>

#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/inputcontext.h>

namespace areca {

namespace {

void tapKey(fcitx::InputContext &inputContext, const fcitx::Key &key) {
  inputContext.forwardKey(key, false);
  inputContext.forwardKey(key, true);
}

bool typeText(fcitx::InputContext &inputContext, std::string_view text) {
  for (const uint32_t codepoint : fcitx::utf8::MakeUTF8CharRange(text)) {
    const fcitx::KeySym sym = fcitx::Key::keySymFromUnicode(codepoint);
    if (sym == FcitxKey_None) {
      return false;
    }
    tapKey(inputContext, fcitx::Key(sym));
  }
  return true;
}

} // namespace

ForwardFullBackend::ForwardFullBackend(DebugProvider debugProvider)
    : debugProvider_(std::move(debugProvider)) {}

ApplyStatus ForwardFullBackend::apply(fcitx::InputContext &inputContext,
                                       const RewritePlan &plan,
                                       RewriteDone /*onDone*/) {
  if (!plan.transactionId || !fcitx::utf8::validate(plan.commitText)) {
    return ApplyStatus::Failed;
  }

  if (debugProvider_()) {
    FCITX_INFO() << "areca: forward-full start tx=" << plan.transactionId
                 << " backspaces=" << plan.backspaceCount
                 << " marker=" << plan.typeMarker
                 << " commit=" << plan.commitText;
  }

  // Gõ marker trước để ô nhập bỏ vùng chọn hay gợi ý tự hoàn thành đang mở.
  // Số Backspace của plan đã tính cả marker nên nó bị xoá cùng từ cũ.
  if (plan.typeMarker && !typeText(inputContext, kRewriteMarker)) {
    return ApplyStatus::Failed;
  }
  const fcitx::Key backspace(FcitxKey_BackSpace);
  for (uint32_t i = 0; i < plan.backspaceCount; ++i) {
    tapKey(inputContext, backspace);
  }
  if (!typeText(inputContext, plan.commitText)) {
    FCITX_ERROR() << "areca: forward-full no keysym tx=" << plan.transactionId
                  << " commit=" << plan.commitText;
    return ApplyStatus::Failed;
  }

  if (debugProvider_()) {
    FCITX_INFO() << "areca: forward-full complete tx=" << plan.transactionId;
  }
  return ApplyStatus::Completed;
}

} // namespace areca
