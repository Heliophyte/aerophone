// Raw keyboard input and ANSI output on Unix terminals and the Windows console.
#pragma once

#include <string>

namespace aero {

enum class Key : int { None = 0, Up = 1000, Down, Left, Right, Escape };

// Puts the terminal into single-key mode for its lifetime.
class Terminal {
 public:
  Terminal();  // throws std::runtime_error when input or output is not a terminal that can move its cursor
  ~Terminal();
  Terminal(const Terminal&) = delete;
  Terminal& operator=(const Terminal&) = delete;

  int readKey();  // a character code or a Key value; Key::None when nothing is waiting
  void draw(const std::string& frame);  // repaints from the top left corner; lines below the window are left out
  static int rows();                    // size of the window
  static int columns();
  static bool interrupted();            // Ctrl-C or a termination signal arrived

 private:
  struct State;
  State* state_;
};

}  // namespace aero
