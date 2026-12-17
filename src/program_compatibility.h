#pragma once

#include <string>

namespace areca {

// VS Code and editors built from its codebase.
bool isVSCodeBasedProgram(const std::string &program);

// Programs that need the forward-Backspace compatibility path when they
// expose the otherwise reliable 0x72 capability mask (strictly VS Code family).
bool isVSCodeFamilyProgram(const std::string &program);

// Programming editors and IDEs (JetBrains, Sublime Text, Zed, Eclipse, etc.).
bool isProgrammingProgram(const std::string &program);

// Office suites that need the forward-Backspace compatibility path.
bool isOfficeProgram(const std::string &program);

// Chat applications that need Shift+Left selection for rewrites.
bool requiresShiftSelectBackend(const std::string &program);

// Màn hình đăng nhập và khoá máy: chỉ có ô mật khẩu, kể cả khi ô không báo là
// ô mật khẩu.
bool isLoginScreenProgram(const std::string &program);

// Known Linux terminal applications, excluding KDE terminals.
bool isTerminalProgram(const std::string &program);

// Browser-family application detection for input routing.
bool isBrowserLikeProgram(const std::string &program);

// Trình duyệt họ Firefox, cho nhận diện autocomplete thu gọn của Firefox.
bool isFirefoxFamilyProgram(const std::string &program);

} // namespace areca
