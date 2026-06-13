#include "engine/platform/NativeWindow.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#endif

namespace oc {

#if defined(_WIN32)
namespace {

int virtualKeyFor(Key key) {
  switch (key) {
  case Key::Escape:
    return VK_ESCAPE;
  case Key::Space:
    return VK_SPACE;
  case Key::Control:
    return VK_CONTROL;
  case Key::W:
    return 'W';
  case Key::A:
    return 'A';
  case Key::S:
    return 'S';
  case Key::D:
    return 'D';
  case Key::Q:
    return 'Q';
  case Key::E:
    return 'E';
  case Key::P:
    return 'P';
  case Key::R:
    return 'R';
  case Key::T:
    return 'T';
  case Key::Digit1:
    return '1';
  case Key::Digit2:
    return '2';
  case Key::Digit3:
    return '3';
  case Key::Digit4:
    return '4';
  case Key::Digit5:
    return '5';
  case Key::Digit6:
    return '6';
  case Key::Up:
    return VK_UP;
  case Key::Down:
    return VK_DOWN;
  case Key::Left:
    return VK_LEFT;
  case Key::Right:
    return VK_RIGHT;
  case Key::Shift:
    return VK_SHIFT;
  case Key::Count:
    break;
  }
  return 0;
}

COLORREF colorRefFromRgb(u32 colorRgb) {
  return RGB((colorRgb >> 16u) & 0xffu, (colorRgb >> 8u) & 0xffu, colorRgb & 0xffu);
}

} // namespace

struct NativeWindow::Impl {
  HWND hwnd{};
  HINSTANCE instance{};
  bool running{true};
  int mouseDeltaX{};
  int mouseDeltaY{};
  int lastMouseX{};
  int lastMouseY{};
  bool hasLastMouse{};
  bool leftClickPending{};
  int mouseWheelDelta{};
  HFONT font{};

  static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    Impl* self = nullptr;
    if (message == WM_NCCREATE) {
      auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
      self = static_cast<Impl*>(create->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
      self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
      switch (message) {
      case WM_CLOSE:
        self->running = false;
        DestroyWindow(hwnd);
        return 0;
      case WM_DESTROY:
        self->running = false;
        return 0;
      case WM_MOUSEWHEEL:
        self->mouseWheelDelta += GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
        return 0;
      case WM_MOUSEMOVE: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        if (self->hasLastMouse) {
          self->mouseDeltaX += x - self->lastMouseX;
          self->mouseDeltaY += y - self->lastMouseY;
        }
        self->lastMouseX = x;
        self->lastMouseY = y;
        self->hasLastMouse = true;
        return 0;
      }
      case WM_LBUTTONDOWN:
        self->lastMouseX = GET_X_LPARAM(lParam);
        self->lastMouseY = GET_Y_LPARAM(lParam);
        self->hasLastMouse = true;
        self->leftClickPending = true;
        return 0;
      default:
        break;
      }
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
};

#else

struct NativeWindow::Impl {
  bool running{false};
};

#endif

NativeWindow::NativeWindow()
  : impl_(std::make_unique<Impl>()) {}

NativeWindow::~NativeWindow() {
#if defined(_WIN32)
  if (impl_->font) {
    DeleteObject(impl_->font);
    impl_->font = nullptr;
  }
  if (impl_->hwnd) {
    DestroyWindow(impl_->hwnd);
    impl_->hwnd = nullptr;
  }
#endif
}

bool NativeWindow::create(const std::string& title, u32 width, u32 height) {
#if defined(_WIN32)
  impl_->instance = GetModuleHandleW(nullptr);

  const wchar_t* className = L"ObservableCosmosWindow";
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(WNDCLASSEXW);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = Impl::windowProc;
  wc.hInstance = impl_->instance;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = className;
  wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  RegisterClassExW(&wc);

  RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
  AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

  const std::wstring wideTitle(title.begin(), title.end());
  impl_->hwnd = CreateWindowExW(
    0,
    className,
    wideTitle.c_str(),
    WS_OVERLAPPEDWINDOW | WS_VISIBLE,
    CW_USEDEFAULT,
    CW_USEDEFAULT,
    rect.right - rect.left,
    rect.bottom - rect.top,
    nullptr,
    nullptr,
    impl_->instance,
    impl_.get());

  if (!impl_->hwnd) {
    logError("failed to create Win32 window");
    return false;
  }

  impl_->font = CreateFontW(
    16,
    0,
    0,
    0,
    FW_MEDIUM,
    FALSE,
    FALSE,
    FALSE,
    DEFAULT_CHARSET,
    OUT_DEFAULT_PRECIS,
    CLIP_DEFAULT_PRECIS,
    CLEARTYPE_QUALITY,
    DEFAULT_PITCH | FF_DONTCARE,
    L"Segoe UI");

  ShowWindow(impl_->hwnd, SW_SHOW);
  UpdateWindow(impl_->hwnd);
  return true;
#else
  (void)title;
  (void)width;
  (void)height;
  logWarning("native visual window is only implemented on Windows; falling back to headless mode");
  return false;
#endif
}

bool NativeWindow::pumpEvents() {
#if defined(_WIN32)
  MSG msg{};
  while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return impl_->running;
#else
  return false;
#endif
}

void NativeWindow::present(const SoftwareFrame& frame) {
#if defined(_WIN32)
  if (!impl_->hwnd || frame.pixelsRgb.empty() || frame.width == 0 || frame.height == 0) {
    return;
  }

  HDC hdc = GetDC(impl_->hwnd);
  if (!hdc) {
    return;
  }

  BITMAPINFO bitmapInfo{};
  bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bitmapInfo.bmiHeader.biWidth = static_cast<LONG>(frame.width);
  bitmapInfo.bmiHeader.biHeight = -static_cast<LONG>(frame.height);
  bitmapInfo.bmiHeader.biPlanes = 1;
  bitmapInfo.bmiHeader.biBitCount = 32;
  bitmapInfo.bmiHeader.biCompression = BI_RGB;

  const WindowSize size = clientSize();
  StretchDIBits(
    hdc,
    0,
    0,
    static_cast<int>(size.width),
    static_cast<int>(size.height),
    0,
    0,
    static_cast<int>(frame.width),
    static_cast<int>(frame.height),
    frame.pixelsRgb.data(),
    &bitmapInfo,
    DIB_RGB_COLORS,
    SRCCOPY);

  SetBkMode(hdc, TRANSPARENT);
  if (impl_->font) {
    SelectObject(hdc, impl_->font);
  }
  for (const SoftwareText& text : frame.text) {
    SetTextColor(hdc, colorRefFromRgb(text.colorRgb));
    TextOutA(hdc, text.x, text.y, text.text.c_str(), static_cast<int>(text.text.size()));
  }

  ReleaseDC(impl_->hwnd, hdc);
#else
  (void)frame;
#endif
}

bool NativeWindow::isKeyDown(Key key) const {
#if defined(_WIN32)
  const int vk = virtualKeyFor(key);
  return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
  (void)key;
  return false;
#endif
}

bool NativeWindow::isMouseButtonDown(MouseButton button) const {
#if defined(_WIN32)
  int vk = 0;
  switch (button) {
  case MouseButton::Left:
    vk = VK_LBUTTON;
    break;
  case MouseButton::Right:
    vk = VK_RBUTTON;
    break;
  case MouseButton::Middle:
    vk = VK_MBUTTON;
    break;
  }
  return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
  (void)button;
  return false;
#endif
}

MouseDelta NativeWindow::consumeMouseDelta() {
#if defined(_WIN32)
  const MouseDelta value{impl_->mouseDeltaX, impl_->mouseDeltaY};
  impl_->mouseDeltaX = 0;
  impl_->mouseDeltaY = 0;
  return value;
#else
  return {};
#endif
}

bool NativeWindow::consumeLeftClick() {
#if defined(_WIN32)
  const bool value = impl_->leftClickPending;
  impl_->leftClickPending = false;
  return value;
#else
  return false;
#endif
}

MousePosition NativeWindow::mousePosition() const {
#if defined(_WIN32)
  return {impl_->lastMouseX, impl_->lastMouseY};
#else
  return {};
#endif
}

int NativeWindow::consumeMouseWheelDelta() {
#if defined(_WIN32)
  const int value = impl_->mouseWheelDelta;
  impl_->mouseWheelDelta = 0;
  return value;
#else
  return 0;
#endif
}

WindowSize NativeWindow::clientSize() const {
#if defined(_WIN32)
  RECT rect{};
  if (impl_->hwnd && GetClientRect(impl_->hwnd, &rect)) {
    return {
      std::max<u32>(1, static_cast<u32>(rect.right - rect.left)),
      std::max<u32>(1, static_cast<u32>(rect.bottom - rect.top))
    };
  }
#endif
  return {1, 1};
}

void* NativeWindow::nativeHandle() const {
#if defined(_WIN32)
  return impl_ ? static_cast<void*>(impl_->hwnd) : nullptr;
#else
  return nullptr;
#endif
}

void NativeWindow::presentOverlay(const SoftwareFrame& frame) {
#if defined(_WIN32)
  if (!impl_->hwnd || frame.text.empty()) {
    return;
  }

  HDC hdc = GetDC(impl_->hwnd);
  if (!hdc) {
    return;
  }

  SetBkMode(hdc, TRANSPARENT);
  if (impl_->font) {
    SelectObject(hdc, impl_->font);
  }
  for (const SoftwareRect& overlay : frame.overlayRects) {
    RECT rect{
      overlay.x,
      overlay.y,
      overlay.x + overlay.width,
      overlay.y + overlay.height
    };
    HBRUSH brush = CreateSolidBrush(colorRefFromRgb(overlay.colorRgb));
    FillRect(hdc, &rect, brush);
    DeleteObject(brush);
  }
  for (const SoftwareText& text : frame.text) {
    SetTextColor(hdc, colorRefFromRgb(text.colorRgb));
    TextOutA(hdc, text.x, text.y, text.text.c_str(), static_cast<int>(text.text.size()));
  }

  ReleaseDC(impl_->hwnd, hdc);
#else
  (void)frame;
#endif
}

} // namespace oc
