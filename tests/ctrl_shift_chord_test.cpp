#include <cassert>
#include <iostream>

#include "ctrl_shift_chord.h"

namespace {

using fcitx::KeyState;
using fcitx::KeyStates;

void testPlainChord() {
  areca::CtrlShiftChord chord;
  assert(!chord.feed(FcitxKey_Control_L, KeyStates(), false));
  assert(!chord.feed(FcitxKey_Shift_L, KeyStates{KeyState::Ctrl}, false));
  assert(chord.feed(FcitxKey_Shift_L,
                    KeyStates{KeyState::Ctrl, KeyState::Shift}, true));
  // Nhả nốt Ctrl không bật thêm lần nữa.
  assert(!chord.feed(FcitxKey_Control_L, KeyStates{KeyState::Ctrl}, true));
  // Shift trước rồi Ctrl cũng được.
  assert(!chord.feed(FcitxKey_Shift_R, KeyStates(), false));
  assert(!chord.feed(FcitxKey_Control_R, KeyStates{KeyState::Shift}, false));
  assert(chord.feed(FcitxKey_Control_R,
                    KeyStates{KeyState::Ctrl, KeyState::Shift}, true));
}

void testAppShortcutsAreIgnored() {
  areca::CtrlShiftChord chord;
  chord.feed(FcitxKey_Control_L, KeyStates(), false);
  chord.feed(FcitxKey_Shift_L, KeyStates{KeyState::Ctrl}, false);
  assert(!chord.feed(FcitxKey_T, KeyStates{KeyState::Ctrl, KeyState::Shift},
                     false));
  assert(!chord.feed(FcitxKey_T, KeyStates{KeyState::Ctrl, KeyState::Shift},
                     true));
  assert(!chord.feed(FcitxKey_Shift_L,
                     KeyStates{KeyState::Ctrl, KeyState::Shift}, true));
  // Có Alt thì là phím tắt khác.
  chord.feed(FcitxKey_Alt_L, KeyStates(), false);
  chord.feed(FcitxKey_Control_L, KeyStates{KeyState::Alt}, false);
  chord.feed(FcitxKey_Shift_L, KeyStates{KeyState::Alt, KeyState::Ctrl}, false);
  assert(!chord.feed(FcitxKey_Shift_L,
                     KeyStates{KeyState::Alt, KeyState::Ctrl, KeyState::Shift},
                     true));
  // Chỉ Shift hay chỉ Ctrl thì không phải phím tắt.
  chord.feed(FcitxKey_Shift_L, KeyStates(), false);
  assert(!chord.feed(FcitxKey_Shift_L, KeyStates{KeyState::Shift}, true));
}

} // namespace

int main() {
  testPlainChord();
  testAppShortcutsAreIgnored();
  std::cout << "Ctrl+Shift chord test passed\n";
  return 0;
}
