#pragma once

#include "engine/core/Types.hpp"
#include "engine/visual/SoftwareFrame.hpp"

#include <memory>
#include <string>

namespace oc {

enum class Key {
  Escape,
  Space,
  Control,
  W,
  A,
  S,
  D,
  Q,
  E,
  P,
  R,
  T,
  Digit1,
  Digit2,
  Digit3,
  Digit4,
  Digit5,
  Digit6,
  Up,
  Down,
  Left,
  Right,
  Shift,
  Count
};

enum class MouseButton {
  Left,
  Right,
  Middle
};

struct MouseDelta {
  int x{};
  int y{};
};

struct MousePosition {
  int x{};
  int y{};
};

struct WindowSize {
  u32 width{};
  u32 height{};
};

class NativeWindow {
public:
  NativeWindow();
  ~NativeWindow();

  NativeWindow(const NativeWindow&) = delete;
  NativeWindow& operator=(const NativeWindow&) = delete;

  bool create(const std::string& title, u32 width, u32 height);
  bool pumpEvents();
  void present(const SoftwareFrame& frame);

  bool isKeyDown(Key key) const;
  bool isMouseButtonDown(MouseButton button) const;
  MouseDelta consumeMouseDelta();
  bool consumeLeftClick();
  MousePosition mousePosition() const;
  int consumeMouseWheelDelta();
  WindowSize clientSize() const;
  void* nativeHandle() const;
  void presentOverlay(const SoftwareFrame& frame);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oc
