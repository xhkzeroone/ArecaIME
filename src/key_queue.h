#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>

#include <fcitx-utils/trackableobject.h>
#include <fcitx/inputcontext.h>

namespace areca {

struct QueuedKey {
  uint64_t sequence = 0;
  uint32_t codepoint = 0;
  std::string utf8Text;
  bool isBackspace = false;
  // Backspace thật xếp hàng sau lần sửa bằng phím ảo: tới lượt mà từ đang gõ
  // đã trống thì chuyển thẳng cho ứng dụng thay vì bỏ mất.
  bool forwardIfNoComposition = false;
  bool suppressMacro = false;
  // Có giá trị nghĩa là thay đoạn text nó trả về (ngay trước con trỏ) bằng
  // utf8Text, như khi chọn emoji. Đoạn cần thay chỉ biết chắc lúc tới lượt xử
  // lý vì các phím xếp trước có thể còn đổi text.
  std::function<std::string(fcitx::InputContext &)> replacedText;
  // Chỉ chèn utf8Text, không qua Bamboo và không xoá gì, như khi chọn cụm từ
  // gợi ý.
  bool insertOnly = false;
  fcitx::TrackableObjectReference<fcitx::InputContext> inputContext;
};

class KeyQueue {
public:
  void push(QueuedKey key) { keys_.push_back(std::move(key)); }

  bool empty() const { return keys_.empty(); }
  size_t size() const { return keys_.size(); }
  const QueuedKey &front() const { return keys_.front(); }

  QueuedKey pop() {
    auto key = std::move(keys_.front());
    keys_.pop_front();
    return key;
  }

  void removeFor(fcitx::InputContext &inputContext) {
    auto it = keys_.begin();
    while (it != keys_.end()) {
      auto *queuedContext = it->inputContext.get();
      if (!queuedContext || queuedContext == &inputContext) {
        it = keys_.erase(it);
      } else {
        ++it;
      }
    }
  }

private:
  std::deque<QueuedKey> keys_;
};

} // namespace areca
