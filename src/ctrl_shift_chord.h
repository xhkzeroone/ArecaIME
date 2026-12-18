#pragma once

#include <fcitx-utils/key.h>

namespace areca {

// Nhận ra phím tắt nhấn rồi nhả Ctrl và Shift mà không kèm phím nào khác.
// Ctrl+Shift+T hay Ctrl+Shift+C là phím tắt của ứng dụng nên không tính.
class CtrlShiftChord final {
public:
  // Trả về true ở lần nhả phím bổ trợ đầu tiên kết thúc phím tắt.
  bool feed(fcitx::KeySym sym, fcitx::KeyStates states, bool isRelease) {
    const bool ctrl = sym == FcitxKey_Control_L || sym == FcitxKey_Control_R;
    const bool shift = sym == FcitxKey_Shift_L || sym == FcitxKey_Shift_R;
    if (isRelease) {
      const bool fired = (ctrl || shift) && armed_;
      if (ctrl || shift) {
        armed_ = false;
      }
      return fired;
    }
    const bool otherHeld =
        (ctrl || shift) &&
        states.test(ctrl ? fcitx::KeyState::Shift : fcitx::KeyState::Ctrl);
    const bool held = states.testAny(
        fcitx::KeyStates{fcitx::KeyState::Ctrl, fcitx::KeyState::Shift});
    if (otherHeld && !states.testAny(fcitx::KeyStates{
                         fcitx::KeyState::Alt, fcitx::KeyState::Super})) {
      armed_ = true;
    } else if (!(ctrl || shift) || !held) {
      // Phím khác chen vào là phím tắt của ứng dụng; nhấn lại từ đầu thì bỏ
      // lượt cũ.
      armed_ = false;
    }
    return false;
  }

private:
  bool armed_ = false;
};

} // namespace areca
