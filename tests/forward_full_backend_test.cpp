#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include <fcitx-utils/key.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>

#include "forward_full_backend.h"

namespace {

class TestInputContext final : public fcitx::InputContext {
public:
  TestInputContext(fcitx::InputContextManager &manager,
                   std::vector<std::string> &events)
      : fcitx::InputContext(manager, "jetbrains-test"), events_(events) {}
  ~TestInputContext() override { destroy(); }

  const char *frontend() const override { return "wayland"; }

  void commitStringImpl(const std::string &text) override {
    events_.push_back("commit:" + text);
  }
  void deleteSurroundingTextImpl(int, unsigned int) override {
    events_.push_back("delete-surrounding");
  }
  void forwardKeyImpl(const fcitx::ForwardKeyEvent &event) override {
    if (!event.isRelease()) {
      events_.push_back(fcitx::Key::keySymToString(event.rawKey().sym()));
    }
  }
  void updatePreeditImpl() override {}

private:
  std::vector<std::string> &events_;
};

} // namespace

int main() {
  fcitx::InputContextManager manager;
  std::vector<std::string> events;
  TestInputContext inputContext(manager, events);
  areca::ForwardFullBackend backend([]() { return false; });

  // Marker, Backspace rồi chữ mới đều đi qua forwardKey theo đúng thứ tự, không
  // có commitString nào.
  areca::RewritePlan plan;
  plan.transactionId = 1;
  plan.backspaceCount = 2;
  plan.typeMarker = true;
  plan.commitText = "Ấy";
  bool doneCalled = false;
  const auto status =
      backend.apply(inputContext, plan, [&](uint64_t, areca::RewriteOutcome) {
        doneCalled = true;
      });
  assert(status == areca::ApplyStatus::Completed);
  assert(!doneCalled);
  assert(events ==
         std::vector<std::string>({"periodcentered", "BackSpace", "BackSpace",
                                   "Acircumflexacute", "y"}));

  // Không gõ marker thì chỉ gửi đúng số Backspace của plan.
  events.clear();
  plan.transactionId = 2;
  plan.backspaceCount = 1;
  plan.typeMarker = false;
  plan.commitText = "ự";
  assert(backend.apply(inputContext, plan, {}) ==
         areca::ApplyStatus::Completed);
  assert(events == std::vector<std::string>({"BackSpace", "uhornbelowdot"}));

  // transactionId bằng 0 thì từ chối và không gửi phím nào.
  events.clear();
  plan.transactionId = 0;
  assert(backend.apply(inputContext, plan, {}) == areca::ApplyStatus::Failed);
  assert(events.empty());

  std::cout << "ForwardFullBackend test passed\n";
  return 0;
}
