#include "terminal.hpp"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace aero {
namespace {

std::atomic<bool> gInterrupted{false};
extern "C" void onSignal(int) { gInterrupted = true; }

constexpr const char* kEnter = "\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[2J";  // alternate screen, hide cursor
constexpr const char* kLeave = "\x1b[?7h\x1b[?25h\x1b[?1049l";

}  // namespace

bool Terminal::interrupted() { return gInterrupted; }

#if defined(_WIN32)

struct Terminal::State {
  HANDLE out = INVALID_HANDLE_VALUE;
  DWORD mode = 0;
  UINT codePage = 0;
};

Terminal::Terminal() {
  if (!_isatty(_fileno(stdin)) || !_isatty(_fileno(stdout))) throw std::runtime_error("the cockpit needs an interactive terminal");
  state_ = new State;
  state_->out = GetStdHandle(STD_OUTPUT_HANDLE);
  state_->codePage = GetConsoleOutputCP();
  GetConsoleMode(state_->out, &state_->mode);
  SetConsoleMode(state_->out, state_->mode | ENABLE_PROCESSED_OUTPUT | 0x0004 /* virtual terminal sequences */);
  SetConsoleOutputCP(CP_UTF8);
  std::signal(SIGINT, onSignal);
  std::fputs(kEnter, stdout);
}

Terminal::~Terminal() {
  std::fputs(kLeave, stdout);
  std::fflush(stdout);
  SetConsoleMode(state_->out, state_->mode);
  SetConsoleOutputCP(state_->codePage);
  std::signal(SIGINT, SIG_DFL);
  delete state_;
}

int Terminal::rows() {
  CONSOLE_SCREEN_BUFFER_INFO info;
  return GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info) ? info.srWindow.Bottom - info.srWindow.Top + 1 : 24;
}

int Terminal::columns() {
  CONSOLE_SCREEN_BUFFER_INFO info;
  return GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info) ? info.srWindow.Right - info.srWindow.Left + 1 : 80;
}

int Terminal::readKey() {
  if (!_kbhit()) return static_cast<int>(Key::None);
  const int c = _getch();
  if (c != 0 && c != 0xE0) return c == 27 ? static_cast<int>(Key::Escape) : c;
  switch (_getch()) {
    case 72: return static_cast<int>(Key::Up);
    case 80: return static_cast<int>(Key::Down);
    case 75: return static_cast<int>(Key::Left);
    case 77: return static_cast<int>(Key::Right);
    default: return static_cast<int>(Key::None);
  }
}

#else

struct Terminal::State {
  termios saved{};
};

Terminal::Terminal() {
  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) throw std::runtime_error("the cockpit needs an interactive terminal");
  if (const char* kind = std::getenv("TERM"); kind && std::string_view(kind) == "dumb") throw std::runtime_error("the cockpit needs a terminal that can move its cursor; this one says TERM=dumb");
  state_ = new State;
  tcgetattr(STDIN_FILENO, &state_->saved);
  termios raw = state_->saved;
  raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
  raw.c_cc[VMIN] = 0;
  raw.c_cc[VTIME] = 0;
  // Being suspended or killed by a key would leave the terminal as it is now.
  raw.c_cc[VSUSP] = raw.c_cc[VQUIT] = _POSIX_VDISABLE;
#ifdef VDSUSP
  raw.c_cc[VDSUSP] = _POSIX_VDISABLE;
#endif
  tcsetattr(STDIN_FILENO, TCSANOW, &raw);
  std::signal(SIGINT, onSignal);
  std::signal(SIGTERM, onSignal);
  std::signal(SIGHUP, onSignal);
  std::fputs(kEnter, stdout);
}

Terminal::~Terminal() {
  std::fputs(kLeave, stdout);
  std::fflush(stdout);
  tcsetattr(STDIN_FILENO, TCSANOW, &state_->saved);
  std::signal(SIGINT, SIG_DFL);
  std::signal(SIGTERM, SIG_DFL);
  std::signal(SIGHUP, SIG_DFL);
  delete state_;
}

int Terminal::rows() {
  winsize size{};
  return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_row > 0 ? size.ws_row : 24;
}

int Terminal::columns() {
  winsize size{};
  return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 ? size.ws_col : 80;
}

int Terminal::readKey() {
  const auto next = []() -> int {
    unsigned char c = 0;
    return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
  };
  const int c = next();
  if (c < 0) return static_cast<int>(Key::None);
  if (c != 27) return c;
  // Escape alone, or the start of an arrow-key sequence?
  pollfd waiting{STDIN_FILENO, POLLIN, 0};
  if (poll(&waiting, 1, 15) <= 0) return static_cast<int>(Key::Escape);
  const int bracket = next();
  if (bracket != '[' && bracket != 'O') return static_cast<int>(Key::None);
  int final = next();
  while (final == ';' || (final >= '0' && final <= '9')) final = next();
  switch (final) {
    case 'A': return static_cast<int>(Key::Up);
    case 'B': return static_cast<int>(Key::Down);
    case 'C': return static_cast<int>(Key::Right);
    case 'D': return static_cast<int>(Key::Left);
    default: return static_cast<int>(Key::None);
  }
}

#endif

void Terminal::draw(const std::string& frame) {
  std::string out = "\x1b[H";
  int left = rows();
  for (char c : frame) {
    if (c == '\n' && --left <= 0) break;  // one line more would scroll the top away
    if (c == '\n') out += "\x1b[K\r\n";  // wipe what the previous frame left on the line
    else out += c;
  }
  out += "\x1b[K\x1b[J";
  std::fwrite(out.data(), 1, out.size(), stdout);
  std::fflush(stdout);
}

}  // namespace aero
