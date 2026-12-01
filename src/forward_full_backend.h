#pragma once

#include <functional>

#include "rewrite_backend.h"

namespace areca {

// Xoá và gõ lại chữ chỉ bằng forwardKey. Backspace và chữ mới đi chung một kênh
// nên ứng dụng nhận đúng thứ tự, không cần chờ giữa hai bước như khi trộn với
// commitString.
// Chữ có dấu được gửi dưới dạng keysym Unicode không có keycode. IDE JetBrains
// trên Wayland nhận được, còn nhiều ứng dụng khác bỏ mất, nên backend này chỉ
// chạy khi người dùng chọn I Love Wayland cho ứng dụng.
class ForwardFullBackend final : public RewriteBackend {
public:
  using DebugProvider = std::function<bool()>;

  explicit ForwardFullBackend(DebugProvider debugProvider);

  const char *name() const override { return "forward-full"; }
  MarkerDelivery markerDelivery() const override {
    return MarkerDelivery::Typed;
  }
  ApplyStatus apply(fcitx::InputContext &inputContext, const RewritePlan &plan,
                    RewriteDone onDone) override;

private:
  DebugProvider debugProvider_;
};

} // namespace areca
