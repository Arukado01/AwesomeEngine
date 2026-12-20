#include "Viewports.h"

#include "Platform.h"

#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#include <windows.h>
#include <imm.h>

#include <SFML/OpenGL.hpp>
#include <SFML/Window/Window.hpp>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace AeEditor::Viewports {
  namespace {
    using Clock = std::chrono::steady_clock;
    const wchar_t *const PANEL_CLASS = L"AeEditorPanel";
    constexpr int MONITOR_REFRESH_FRAMES = 120; // SFML no avisa de cambios de pantalla, se pregunta

    // Lo que el backend guarda por viewport.
    struct ViewportData {
      HWND hwnd = nullptr;
      HWND owner = nullptr; // dueña, el panel va encima y se oculta con ella
      bool owned = false; // la creó el backend, la principal no
      DWORD style = 0;
      DWORD exStyle = 0;
      std::unique_ptr<sf::Window> window; // SFML la adopta con contexto compartido y cola propia
    };

    struct Backend {
      sf::RenderWindow *main = nullptr;
      HWND mainHwnd = nullptr;
      Options options;
      Stats stats;
      std::vector<ImGuiViewport *> panels; // viewports con ventana propia, en orden de creación
      bool classRegistered = false;
      int frame = 0;
      std::optional<sf::Cursor> arrow; // flecha de Windows hasta tener cursor del motor
      const sf::Cursor *cursor = nullptr;
      std::optional<std::pair<std::uint32_t, std::uint32_t>> titleColors; // fondo y texto de la barra de título
      std::optional<CursorImage> titleCursor; // el cursor del motor sobre esa barra
      std::optional<sf::Image> titleIcon; // logo del motor en esa barra y en la de tareas
      ImGuiID captureViewport = 0;
      std::function<void(sf::Image)> captureSink;
      void (*previousIme)(ImGuiContext *, ImGuiViewport *, ImGuiPlatformImeData *) = nullptr; // se devuelve al apagar
    };
    Backend *backend = nullptr;

    double MsSince(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }

    ViewportData *Data(const ImGuiViewport *viewport) { return viewport != nullptr ? static_cast<ViewportData *>(viewport->PlatformUserData) : nullptr; }

    // Busca en la lista propia, la de ImGui pierde viewports antes.
    ImGuiViewport *FindViewport(HWND hwnd) {
      if (hwnd == nullptr || backend == nullptr || ImGui::GetCurrentContext() == nullptr) {
        return nullptr;
      }
      if (hwnd == backend->mainHwnd) {
        return ImGui::GetMainViewport();
      }
      for (ImGuiViewport *viewport : backend->panels) {
        if (viewport->PlatformHandle == hwnd) {
          return viewport;
        }
      }
      return nullptr;
    }

    bool IsOurs(HWND hwnd) { return FindViewport(hwnd) != nullptr; }

    void StyleFromFlags(ImGuiViewportFlags flags, DWORD &style, DWORD &exStyle) {
      style = (flags & ImGuiViewportFlags_NoDecoration) ? WS_POPUP : WS_OVERLAPPEDWINDOW;
      exStyle = (flags & ImGuiViewportFlags_NoTaskBarIcon) ? WS_EX_TOOLWINDOW : WS_EX_APPWINDOW; // de herramienta, sin icono en la barra de tareas
      if (flags & ImGuiViewportFlags_TopMost) {
        exStyle |= WS_EX_TOPMOST;
      }
    }

    HWND HwndOf(ImGuiID viewportId) {
      if (viewportId != 0) {
        if (const ImGuiViewport *viewport = ImGui::FindViewportByID(viewportId)) {
          return static_cast<HWND>(viewport->PlatformHandle);
        }
      }
      return nullptr;
    }

    RECT OuterRect(const ImGuiViewport *viewport, DWORD style, DWORD exStyle) {
      RECT rect{static_cast<LONG>(viewport->Pos.x), static_cast<LONG>(viewport->Pos.y), static_cast<LONG>(viewport->Pos.x + viewport->Size.x),
                static_cast<LONG>(viewport->Pos.y + viewport->Size.y)};
      AdjustWindowRectEx(&rect, style, FALSE, exStyle);
      return rect;
    }

    void ApplyCursor(sf::WindowBase &window) {
      if (const sf::Cursor *cursor = backend->cursor != nullptr ? backend->cursor : (backend->arrow ? &*backend->arrow : nullptr)) {
        window.setMouseCursor(*cursor);
      }
    }

    // Panel con marco con la barra de título del editor.
    void DressTitleBar(const ViewportData &data) {
      if ((data.style & WS_CAPTION) != WS_CAPTION) {
        return;
      }
      if (backend->titleColors) {
        (void)Platform::PaintTitleBar(data.hwnd, backend->titleColors->first, backend->titleColors->second);
      }
      if (backend->titleIcon && data.window) {
        data.window->setIcon(backend->titleIcon->getSize(), backend->titleIcon->getPixelsPtr()); // SFML hace el icono y lo suelta con la ventana
      }
      if (const std::optional<CursorImage> &image = backend->titleCursor) {
        (void)Platform::SetTitleBarCursor(data.hwnd, image->pixels.data(), image->size.x, image->size.y, image->hotspot.x, image->hotspot.y);
      }
    }

    // --- Ventanas ---
    void PlatformCreate(ImGuiViewport *viewport) {
      const auto start = Clock::now();
      auto *data = new ViewportData;
      viewport->PlatformUserData = data;
      StyleFromFlags(viewport->Flags, data->style, data->exStyle);
      data->owner = HwndOf(viewport->ParentViewportId);
      data->owned = true;

      const RECT rect = OuterRect(viewport, data->style, data->exStyle);
      const HWND activeBefore = GetActiveWindow();
      // Nace sin dueña y sin activar, sin robar el foco.
      data->hwnd = CreateWindowExW(data->exStyle, PANEL_CLASS, L"", data->style, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, nullptr,
                                   nullptr, GetModuleHandleW(nullptr), nullptr);
      viewport->PlatformHandle = viewport->PlatformHandleRaw = data->hwnd; // PlatformHandleRaw sitúa la ventana del IME
      backend->panels.push_back(viewport);
      if (backend->options.preShow) {
        ShowWindow(data->hwnd, SW_SHOWNA); // ya visible para que SFML no la active
      }
      data->window = std::make_unique<sf::Window>(data->hwnd);
      data->window->setVerticalSyncEnabled(false); // solo la principal espera a la pantalla
      data->window->setKeyRepeatEnabled(true); // los campos de texto repiten al mantener una tecla
      ApplyCursor(*data->window);
      DressTitleBar(*data); // tras adoptarla SFML, para quedar encima
      if (data->owner != nullptr) {
        SetWindowLongPtrW(data->hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(data->owner));
      }
      if (GetActiveWindow() != activeBefore) {
        ++backend->stats.activationChanges;
      }
      viewport->PlatformRequestMove = viewport->PlatformRequestResize = false; // nació con la posición y el tamaño pedidos
      (void)backend->main->setActive(true); // vuelve al contexto de la principal

      ++backend->stats.created;
      backend->stats.lastCreateMs = MsSince(start);
      backend->stats.maxCreateMs = std::max(backend->stats.maxCreateMs, backend->stats.lastCreateMs);
    }

    void PlatformDestroy(ImGuiViewport *viewport) {
      if (ViewportData *data = Data(viewport)) {
        if (data->owned && backend != nullptr) {
          if (backend->options.onDestroy) {
            backend->options.onDestroy(reinterpret_cast<std::uintptr_t>(data->hwnd));
          }
          if (GetCapture() == data->hwnd) { // el arrastre de esta ventana sigue en la principal
            ReleaseCapture();
            SetCapture(backend->mainHwnd);
            ++backend->stats.captureTransfers;
          }
          (void)Platform::SetTitleBarCursor(data->hwnd, nullptr, 0, 0, 0, 0); // antes que SFML, el de la barra va encima
          data->window.reset(); // SFML suelta el contexto y devuelve el procedimiento de ventana
          DestroyWindow(data->hwnd);
          std::erase(backend->panels, viewport);
          ++backend->stats.destroyed;
          (void)backend->main->setActive(true);
        }
        delete data;
      }
      viewport->PlatformUserData = nullptr;
      viewport->PlatformHandle = viewport->PlatformHandleRaw = nullptr;
    }

    void PlatformShow(ImGuiViewport *viewport) {
      // Recibe el foco solo si se pide y no es prueba.
      if ((viewport->Flags & ImGuiViewportFlags_NoFocusOnAppearing) == 0 && backend->options.activate) {
        BringWindowToTop(Data(viewport)->hwnd);
        SetForegroundWindow(Data(viewport)->hwnd);
      }
    }

    void PlatformUpdate(ImGuiViewport *viewport) {
      ViewportData *data = Data(viewport);
      if (!data->owned) {
        return;
      }
      const HWND owner = HwndOf(viewport->ParentViewportId);
      if (owner != data->owner) {
        data->owner = owner;
        SetWindowLongPtrW(data->hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
      }
      DWORD style = 0, exStyle = 0;
      StyleFromFlags(viewport->Flags, style, exStyle);
      if (style != data->style || exStyle != data->exStyle) { // cambió de tipo, se reaplican estilo y marco
        const bool topMostChanged = (data->exStyle & WS_EX_TOPMOST) != (exStyle & WS_EX_TOPMOST);
        const HWND insertAfter = topMostChanged ? ((viewport->Flags & ImGuiViewportFlags_TopMost) ? HWND_TOPMOST : HWND_NOTOPMOST) : nullptr;
        data->style = style;
        data->exStyle = exStyle;
        SetWindowLongW(data->hwnd, GWL_STYLE, static_cast<LONG>(style));
        SetWindowLongW(data->hwnd, GWL_EXSTYLE, static_cast<LONG>(exStyle));
        const RECT rect = OuterRect(viewport, style, exStyle);
        SetWindowPos(data->hwnd, insertAfter, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                     (topMostChanged ? 0u : SWP_NOZORDER) | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        DressTitleBar(*data); // con marco, lleva la barra del editor
        ShowWindow(data->hwnd, SW_SHOWNA);
        viewport->PlatformRequestMove = viewport->PlatformRequestResize = true;
      }
    }

    ImVec2 PlatformGetPos(ImGuiViewport *viewport) {
      POINT origin{0, 0};
      ClientToScreen(Data(viewport)->hwnd, &origin);
      return ImVec2(static_cast<float>(origin.x), static_cast<float>(origin.y));
    }

    void PlatformSetPos(ImGuiViewport *viewport, ImVec2 pos) {
      const ViewportData *data = Data(viewport);
      RECT rect{static_cast<LONG>(pos.x), static_cast<LONG>(pos.y), static_cast<LONG>(pos.x), static_cast<LONG>(pos.y)};
      AdjustWindowRectEx(&rect, data->style, FALSE, data->exStyle);
      SetWindowPos(data->hwnd, nullptr, rect.left, rect.top, 0, 0, SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    ImVec2 PlatformGetSize(ImGuiViewport *viewport) {
      RECT rect{};
      GetClientRect(Data(viewport)->hwnd, &rect);
      return ImVec2(static_cast<float>(rect.right - rect.left), static_cast<float>(rect.bottom - rect.top));
    }

    void PlatformSetSize(ImGuiViewport *viewport, ImVec2 size) {
      const ViewportData *data = Data(viewport);
      RECT rect{0, 0, static_cast<LONG>(size.x), static_cast<LONG>(size.y)};
      AdjustWindowRectEx(&rect, data->style, FALSE, data->exStyle);
      SetWindowPos(data->hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
    }

    void PlatformSetFocus(ImGuiViewport *viewport) {
      if (!backend->options.activate) {
        return;
      }
      const HWND hwnd = Data(viewport)->hwnd;
      BringWindowToTop(hwnd);
      SetForegroundWindow(hwnd);
      SetFocus(hwnd);
    }

    bool PlatformGetFocus(ImGuiViewport *viewport) { return GetForegroundWindow() == Data(viewport)->hwnd; }

    // Un panel con dueña se oculta con la principal.
    bool PlatformGetMinimized(ImGuiViewport *viewport) {
      const HWND hwnd = Data(viewport)->hwnd;
      return IsIconic(hwnd) != 0 || (Data(viewport)->owned && IsWindowVisible(hwnd) == 0);
    }

    // Coloca la ventana del IME junto al campo activo.
    void PlatformSetImeData(ImGuiContext *, ImGuiViewport *viewport, ImGuiPlatformImeData *data) {
      const HWND hwnd = viewport != nullptr ? static_cast<HWND>(viewport->PlatformHandleRaw) : nullptr;
      if (hwnd == nullptr || backend == nullptr) {
        return;
      }
      const POINT at{static_cast<LONG>(data->InputPos.x - viewport->Pos.x), static_cast<LONG>(data->InputPos.y - viewport->Pos.y)};
      backend->stats.imeWindow = reinterpret_cast<std::uintptr_t>(hwnd);
      backend->stats.imeX = static_cast<int>(at.x);
      backend->stats.imeY = static_cast<int>(at.y);
      backend->stats.imeVisible = data->WantVisible;
      if (HIMC context = ImmGetContext(hwnd)) {
        COMPOSITIONFORM composition{};
        composition.dwStyle = CFS_FORCE_POSITION;
        composition.ptCurrentPos = at;
        ImmSetCompositionWindow(context, &composition);
        CANDIDATEFORM candidates{};
        candidates.dwStyle = CFS_CANDIDATEPOS;
        candidates.ptCurrentPos = POINT{at.x, static_cast<LONG>(at.y + data->InputLineHeight)}; // la lista de candidatos, bajo la línea
        ImmSetCandidateWindow(context, &candidates);
        ImmReleaseContext(hwnd, context);
      }
    }

    void PlatformSetTitle(ImGuiViewport *viewport, const char *title) {
      const int length = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
      std::wstring wide(static_cast<std::size_t>(std::max(length, 1)), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, title, -1, wide.data(), length);
      SetWindowTextW(Data(viewport)->hwnd, wide.c_str());
    }

    // --- Monitores ---
    float DpiScaleOfMonitor(HMONITOR monitor) {
      using GetDpiForMonitorFn = HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
      static const HMODULE shcore = LoadLibraryW(L"shcore.dll"); // Windows 8.1 o posterior, si no escala 1
      static const auto getDpi =
          shcore != nullptr ? reinterpret_cast<GetDpiForMonitorFn>(reinterpret_cast<void *>(GetProcAddress(shcore, "GetDpiForMonitor"))) : nullptr;
      UINT x = 96, y = 96;
      if (getDpi != nullptr && SUCCEEDED(getDpi(monitor, 0 /* escala efectiva */, &x, &y))) {
        return static_cast<float>(x) / 96.f;
      }
      return 1.f;
    }

    float PlatformGetDpiScale(ImGuiViewport *viewport) { return DpiScaleOfMonitor(MonitorFromWindow(Data(viewport)->hwnd, MONITOR_DEFAULTTONEAREST)); }

    BOOL CALLBACK MonitorEnum(HMONITOR monitor, HDC, LPRECT, LPARAM) {
      MONITORINFO info{};
      info.cbSize = sizeof(info);
      if (!GetMonitorInfoW(monitor, &info)) {
        return TRUE;
      }
      ImGuiPlatformMonitor entry;
      entry.MainPos = ImVec2(static_cast<float>(info.rcMonitor.left), static_cast<float>(info.rcMonitor.top));
      entry.MainSize = ImVec2(static_cast<float>(info.rcMonitor.right - info.rcMonitor.left), static_cast<float>(info.rcMonitor.bottom - info.rcMonitor.top));
      entry.WorkPos = ImVec2(static_cast<float>(info.rcWork.left), static_cast<float>(info.rcWork.top));
      entry.WorkSize = ImVec2(static_cast<float>(info.rcWork.right - info.rcWork.left), static_cast<float>(info.rcWork.bottom - info.rcWork.top));
      entry.DpiScale = DpiScaleOfMonitor(monitor);
      entry.PlatformHandle = monitor;
      ImGuiPlatformIO &platform = ImGui::GetPlatformIO();
      if (info.dwFlags & MONITORINFOF_PRIMARY) {
        platform.Monitors.push_front(entry); // el primario va primero
      } else {
        platform.Monitors.push_back(entry);
      }
      return TRUE;
    }

    void UpdateMonitors() {
      ImGui::GetPlatformIO().Monitors.resize(0);
      EnumDisplayMonitors(nullptr, nullptr, MonitorEnum, 0);
      backend->stats.monitors = ImGui::GetPlatformIO().Monitors.Size;
    }

    // --- Dibujo de las ventanas de panel ---
    GLuint TextureHandle(ImTextureID id) {
      GLuint handle = 0;
      std::memcpy(&handle, &id, sizeof(GLuint));
      return handle;
    }

    void SetupState(const ImDrawData *draw, int width, int height) {
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glDisable(GL_CULL_FACE);
      glDisable(GL_DEPTH_TEST);
      glDisable(GL_STENCIL_TEST);
      glDisable(GL_LIGHTING);
      glDisable(GL_COLOR_MATERIAL);
      glEnable(GL_SCISSOR_TEST);
      glEnableClientState(GL_VERTEX_ARRAY);
      glEnableClientState(GL_TEXTURE_COORD_ARRAY);
      glEnableClientState(GL_COLOR_ARRAY);
      glDisableClientState(GL_NORMAL_ARRAY);
      glEnable(GL_TEXTURE_2D);
      glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
      glShadeModel(GL_SMOOTH);
      glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
      glViewport(0, 0, width, height);
      // Lo visible va de DisplayPos a DisplayPos + DisplaySize.
      glMatrixMode(GL_PROJECTION);
      glLoadIdentity();
      glOrtho(draw->DisplayPos.x, draw->DisplayPos.x + draw->DisplaySize.x, draw->DisplayPos.y + draw->DisplaySize.y, draw->DisplayPos.y, -1.0, 1.0);
      glMatrixMode(GL_TEXTURE);
      glLoadIdentity();
      glMatrixMode(GL_MODELVIEW);
      glLoadIdentity();
    }

    // Dibuja las listas de ImGui con OpenGL fijo, como ImGui-SFML.
    void DrawLists(ImDrawData *draw, int width, int height) {
      SetupState(draw, width, height);
      const ImVec2 offset = draw->DisplayPos;
      const ImVec2 scale = draw->FramebufferScale;
      for (int n = 0; n < draw->CmdListsCount; ++n) {
        const ImDrawList *list = draw->CmdLists[n];
        const ImDrawVert *vertices = list->VtxBuffer.Data;
        const ImDrawIdx *indices = list->IdxBuffer.Data;
        glVertexPointer(2, GL_FLOAT, sizeof(ImDrawVert), reinterpret_cast<const char *>(vertices) + offsetof(ImDrawVert, pos));
        glTexCoordPointer(2, GL_FLOAT, sizeof(ImDrawVert), reinterpret_cast<const char *>(vertices) + offsetof(ImDrawVert, uv));
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(ImDrawVert), reinterpret_cast<const char *>(vertices) + offsetof(ImDrawVert, col));
        for (const ImDrawCmd &command : list->CmdBuffer) {
          if (command.UserCallback != nullptr) {
            if (command.UserCallback == ImDrawCallback_ResetRenderState) {
              SetupState(draw, width, height);
            } else {
              command.UserCallback(list, &command);
            }
            continue;
          }
          const float left = (command.ClipRect.x - offset.x) * scale.x;
          const float top = (command.ClipRect.y - offset.y) * scale.y;
          const float right = (command.ClipRect.z - offset.x) * scale.x;
          const float bottom = (command.ClipRect.w - offset.y) * scale.y;
          if (left >= static_cast<float>(width) || top >= static_cast<float>(height) || right < 0.f || bottom < 0.f) {
            continue;
          }
          glScissor(static_cast<int>(left), static_cast<int>(static_cast<float>(height) - bottom), static_cast<int>(right - left), static_cast<int>(bottom - top));
          glBindTexture(GL_TEXTURE_2D, TextureHandle(command.GetTexID()));
          glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(command.ElemCount), sizeof(ImDrawIdx) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
                         indices + command.IdxOffset);
        }
      }
      glDisableClientState(GL_COLOR_ARRAY);
      glDisableClientState(GL_TEXTURE_COORD_ARRAY);
      glDisableClientState(GL_VERTEX_ARRAY);
      glBindTexture(GL_TEXTURE_2D, 0);
      glDisable(GL_SCISSOR_TEST);
    }

    // Lee el búfer trasero, con filas de abajo arriba.
    sf::Image ReadBackBuffer(int width, int height) {
      std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadBuffer(GL_BACK);
      glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
      const std::size_t rowBytes = static_cast<std::size_t>(width) * 4u;
      std::vector<std::uint8_t> flipped(pixels.size());
      for (int row = 0; row < height; ++row) {
        std::memcpy(flipped.data() + static_cast<std::size_t>(row) * rowBytes, pixels.data() + static_cast<std::size_t>(height - 1 - row) * rowBytes, rowBytes);
      }
      for (std::size_t i = 3; i < flipped.size(); i += 4) {
        flipped[i] = 255; // la ventana no tiene canal alfa
      }
      return sf::Image(sf::Vector2u(static_cast<unsigned>(width), static_cast<unsigned>(height)), flipped.data());
    }

    void RendererRender(ImGuiViewport *viewport, void *) {
      ViewportData *data = Data(viewport);
      if (data == nullptr || !data->window || !data->window->setActive(true)) {
        return;
      }
      ImDrawData *draw = viewport->DrawData;
      const int width = static_cast<int>(draw->DisplaySize.x * draw->FramebufferScale.x);
      const int height = static_cast<int>(draw->DisplaySize.y * draw->FramebufferScale.y);
      if (width <= 0 || height <= 0) {
        return;
      }
      glViewport(0, 0, width, height);
      if ((viewport->Flags & ImGuiViewportFlags_NoRendererClear) == 0) {
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
      }
      DrawLists(draw, width, height);
      if (backend->captureSink && backend->captureViewport == viewport->ID) {
        auto sink = std::move(backend->captureSink);
        backend->captureSink = nullptr;
        backend->captureViewport = 0;
        sink(ReadBackBuffer(width, height));
      }
    }

    void RendererSwap(ImGuiViewport *viewport, void *) {
      if (ViewportData *data = Data(viewport); data != nullptr && data->window) {
        data->window->display();
      }
    }

    // --- Mensajes de las ventanas de panel ---
    LRESULT CALLBACK PanelProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
      if (ImGuiViewport *viewport = FindViewport(hwnd)) {
        switch (message) {
        case WM_CLOSE:
          viewport->PlatformRequestClose = true; // la ventana la cierra Dear ImGui cuando cierra el panel
          return 0;
        case WM_MOVE:
          viewport->PlatformRequestMove = true;
          break;
        case WM_SIZE:
          viewport->PlatformRequestResize = true;
          break;
        case WM_MOUSEACTIVATE:
          if ((viewport->Flags & ImGuiViewportFlags_NoFocusOnClick) != 0 || !backend->options.activate) {
            return MA_NOACTIVATE; // menús y ayudas no quitan el foco al clic
          }
          break;
        case WM_NCHITTEST:
          if ((viewport->Flags & ImGuiViewportFlags_NoInputs) != 0) {
            return HTTRANSPARENT; // panel arrastrado, el ratón va a la de debajo
          }
          break;
        default:
          break;
        }
      }
      switch (message) {
      case WM_LBUTTONDOWN:
      case WM_RBUTTONDOWN:
      case WM_MBUTTONDOWN:
      case WM_XBUTTONDOWN:
        // Captura al pulsar para no perder el arrastre de un panel.
        if (backend != nullptr && backend->options.captureOnPress && GetCapture() == nullptr) {
          SetCapture(hwnd);
          if (GetCapture() == hwnd) {
            ++backend->stats.capturesOnPress;
          }
        }
        break;
      case WM_ERASEBKGND:
        return 1; // el fondo lo pinta OpenGL
      case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
          return TRUE; // SFML ya puso el cursor de esta ventana
        }
        break;
      case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU) {
          return 0; // Alt no abre el menú ni congela el bucle
        }
        break;
      default:
        break;
      }
      return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    // Pregunta al panel si deja pasar el ratón ahí.
    bool AnswersTransparent(HWND hwnd, POINT point) {
      return SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM(static_cast<WORD>(static_cast<short>(point.x)), static_cast<WORD>(static_cast<short>(point.y)))) == HTTRANSPARENT;
    }

    void ClearPlatformCallbacks() {
      ImGuiPlatformIO &platform = ImGui::GetPlatformIO();
      platform.Platform_CreateWindow = nullptr;
      platform.Platform_DestroyWindow = nullptr;
      platform.Platform_ShowWindow = nullptr;
      platform.Platform_SetWindowPos = nullptr;
      platform.Platform_GetWindowPos = nullptr;
      platform.Platform_SetWindowSize = nullptr;
      platform.Platform_GetWindowSize = nullptr;
      platform.Platform_SetWindowFocus = nullptr;
      platform.Platform_GetWindowFocus = nullptr;
      platform.Platform_GetWindowMinimized = nullptr;
      platform.Platform_SetWindowTitle = nullptr;
      platform.Platform_UpdateWindow = nullptr;
      platform.Platform_GetWindowDpiScale = nullptr;
      platform.Renderer_RenderWindow = nullptr;
      platform.Renderer_SwapBuffers = nullptr;
    }
  } // namespace

  bool Supported() { return true; }

  bool Init(sf::RenderWindow &main, const Options &options) {
    if (backend != nullptr) {
      return true;
    }
    WNDCLASSEXW panelClass{};
    panelClass.cbSize = sizeof(panelClass);
    panelClass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    panelClass.lpfnWndProc = PanelProc;
    panelClass.hInstance = GetModuleHandleW(nullptr);
    panelClass.lpszClassName = PANEL_CLASS; // sin cursor ni fondo, los ponen SFML y OpenGL
    if (RegisterClassExW(&panelClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      return false;
    }

    backend = new Backend;
    backend->classRegistered = true;
    backend->main = &main;
    backend->mainHwnd = main.getNativeHandle();
    backend->options = options;
    backend->arrow = sf::Cursor::createFromSystem(sf::Cursor::Type::Arrow);
    UpdateMonitors();

    ImGuiPlatformIO &platform = ImGui::GetPlatformIO();
    platform.Platform_CreateWindow = PlatformCreate;
    platform.Platform_DestroyWindow = PlatformDestroy;
    platform.Platform_ShowWindow = PlatformShow;
    platform.Platform_SetWindowPos = PlatformSetPos;
    platform.Platform_GetWindowPos = PlatformGetPos;
    platform.Platform_SetWindowSize = PlatformSetSize;
    platform.Platform_GetWindowSize = PlatformGetSize;
    platform.Platform_SetWindowFocus = PlatformSetFocus;
    platform.Platform_GetWindowFocus = PlatformGetFocus;
    platform.Platform_GetWindowMinimized = PlatformGetMinimized;
    platform.Platform_SetWindowTitle = PlatformSetTitle;
    platform.Platform_UpdateWindow = PlatformUpdate;
    platform.Platform_GetWindowDpiScale = PlatformGetDpiScale;
    platform.Renderer_RenderWindow = RendererRender;
    platform.Renderer_SwapBuffers = RendererSwap;
    backend->previousIme = platform.Platform_SetImeDataFn;
    platform.Platform_SetImeDataFn = PlatformSetImeData;

    // Registra la principal para que las consultas valgan para todas.
    ImGuiViewport *mainViewport = ImGui::GetMainViewport();
    auto *data = new ViewportData;
    data->hwnd = backend->mainHwnd;
    mainViewport->PlatformUserData = data;
    mainViewport->PlatformHandle = mainViewport->PlatformHandleRaw = backend->mainHwnd;

    ImGuiIO &io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports | ImGuiBackendFlags_HasMouseHoveredViewport;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
    io.ConfigViewportsNoTaskBarIcon = true; // un panel suelto no añade icono a la barra
    return true;
  }

  void Shutdown() {
    if (backend == nullptr) {
      return;
    }
    if (ImGui::GetCurrentContext() != nullptr) {
      ImGui::DestroyPlatformWindows(); // con el backend vivo destruye paneles y datos
      ClearPlatformCallbacks();
      ImGui::GetPlatformIO().Platform_SetImeDataFn = backend->previousIme;
      ImGuiIO &io = ImGui::GetIO();
      io.BackendFlags &= ~(ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports | ImGuiBackendFlags_HasMouseHoveredViewport);
      io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
    }
    if (backend->classRegistered) {
      UnregisterClassW(PANEL_CLASS, GetModuleHandleW(nullptr));
    }
    delete backend;
    backend = nullptr;
  }

  bool Active() { return backend != nullptr; }

  std::uintptr_t WindowId(const sf::WindowBase &window) { return reinterpret_cast<std::uintptr_t>(window.getNativeHandle()); }

  ImVec2 ClientOrigin(std::uintptr_t window) {
    if (backend == nullptr || window == 0) {
      return ImVec2(0.f, 0.f);
    }
    POINT origin{0, 0};
    ClientToScreen(reinterpret_cast<HWND>(window), &origin);
    return ImVec2(static_cast<float>(origin.x), static_cast<float>(origin.y));
  }

  void PollEvents(const EventSink &sink) {
    if (backend == nullptr) {
      return;
    }
    const std::vector<ImGuiViewport *> panels = backend->panels; // copia para que el receptor no altere el recorrido
    for (ImGuiViewport *viewport : panels) {
      ViewportData *data = Data(viewport);
      if (data == nullptr || !data->window) {
        continue;
      }
      // Solo vacía la cola de cada panel, ya bombeada.
      while (const std::optional<sf::Event> event = data->window->pollEvent()) {
        if (sink) {
          sink(reinterpret_cast<std::uintptr_t>(data->hwnd), *event);
        }
      }
    }
  }

  void NewFrame(const ImVec2 *testMouse) {
    if (backend == nullptr) {
      return;
    }
    if (backend->frame++ % MONITOR_REFRESH_FRAMES == 0) {
      UpdateMonitors();
    }
    ImGuiIO &io = ImGui::GetIO();
    ImGuiID hovered = 0;
    if (testMouse != nullptr) {
      // En pruebas, la ventana bajo el último punto entregado.
      if (testMouse->x > -FLT_MAX * 0.5f) {
        if (const ImGuiViewport *viewport = ViewportAt(*testMouse, true)) {
          hovered = viewport->ID;
        }
      }
    } else {
      POINT point{};
      const bool known = GetCursorPos(&point) != 0;
      const HWND under = known ? WindowFromPoint(point) : nullptr; // salta las ventanas que responden «transparente»
      if (known && (IsOurs(under) || IsOurs(GetCapture()))) {
        // Posición de pantalla leída ahora para evitar desfases.
        io.AddMousePosEvent(static_cast<float>(point.x), static_cast<float>(point.y));
      }
      if (const ImGuiViewport *viewport = FindViewport(under)) {
        hovered = viewport->ID;
      }
    }
    io.AddMouseViewportEvent(hovered);
  }

  void RenderSecondary() {
    if (backend == nullptr) {
      return;
    }
    ImGui::UpdatePlatformWindows(); // crea, mueve, redimensiona y destruye las ventanas de los paneles
    const auto start = Clock::now();
    ImGui::RenderPlatformWindowsDefault(); // dibuja cada panel en su ventana y la presenta
    backend->stats.secondaryMs = MsSince(start);
    (void)backend->main->setActive(true); // el editor sigue en el contexto de la principal
  }

  void SetCursor(const sf::Cursor *cursor) {
    if (backend == nullptr) {
      return;
    }
    backend->cursor = cursor;
    for (ImGuiViewport *viewport : backend->panels) {
      if (ViewportData *data = Data(viewport); data != nullptr && data->window) {
        ApplyCursor(*data->window);
      }
    }
  }

  void SetTitleBar(std::uint32_t background, std::uint32_t text, const CursorImage *cursor, const sf::Image *icon) {
    if (backend == nullptr) {
      return;
    }
    backend->titleColors = std::make_pair(background, text);
    backend->titleCursor = cursor != nullptr ? std::optional<CursorImage>(*cursor) : std::nullopt; // copia, la del editor cambia con la escala
    backend->titleIcon = icon != nullptr ? std::optional<sf::Image>(*icon) : std::nullopt;
    for (ImGuiViewport *viewport : backend->panels) {
      if (const ViewportData *data = Data(viewport); data != nullptr && data->owned && data->window) {
        DressTitleBar(*data);
      }
    }
  }

  void SetCursorVisible(std::uintptr_t window, bool visible) {
    if (backend == nullptr) {
      return;
    }
    // Solo las de los paneles, la principal va aparte.
    if (ViewportData *data = Data(FindViewport(reinterpret_cast<HWND>(window))); data != nullptr && data->owned && data->window) {
      data->window->setMouseCursorVisible(visible);
    }
  }

  bool AppFocused() { return backend != nullptr && IsOurs(GetForegroundWindow()); }

  std::vector<MonitorArea> Monitors() {
    std::vector<MonitorArea> monitors;
    if (backend == nullptr || ImGui::GetCurrentContext() == nullptr) {
      return monitors;
    }
    for (const ImGuiPlatformMonitor &entry : ImGui::GetPlatformIO().Monitors) {
      MONITORINFOEXW info{};
      info.cbSize = sizeof(info);
      if (!GetMonitorInfoW(static_cast<HMONITOR>(entry.PlatformHandle), &info)) {
        continue; // se desconectó entre consultas
      }
      // El nombre del sistema identifica la salida aunque se mueva.
      const int wide = static_cast<int>(wcsnlen(info.szDevice, CCHDEVICENAME));
      const int length = WideCharToMultiByte(CP_UTF8, 0, info.szDevice, wide, nullptr, 0, nullptr, nullptr);
      std::string id(static_cast<std::size_t>(std::max(length, 0)), '\0');
      if (length > 0) {
        WideCharToMultiByte(CP_UTF8, 0, info.szDevice, wide, id.data(), length, nullptr, nullptr);
      }
      monitors.push_back({std::move(id), {static_cast<int>(entry.WorkPos.x), static_cast<int>(entry.WorkPos.y), static_cast<int>(entry.WorkSize.x),
                                          static_cast<int>(entry.WorkSize.y)}});
    }
    return monitors;
  }

  const Stats &GetStats() {
    static const Stats none;
    return backend != nullptr ? backend->stats : none;
  }

  std::uintptr_t WindowOf(const ImGuiViewport &viewport) {
    const ViewportData *data = Data(&viewport);
    return data != nullptr ? reinterpret_cast<std::uintptr_t>(data->hwnd) : 0;
  }

  ImGuiViewport *ViewportOf(std::uintptr_t window) { return FindViewport(reinterpret_cast<HWND>(window)); }

  ImGuiViewport *ViewportAt(ImVec2 screen, bool skipTransparent) {
    if (backend == nullptr) {
      return nullptr;
    }
    const POINT point{static_cast<LONG>(screen.x), static_cast<LONG>(screen.y)};
    int guard = 0;
    for (HWND hwnd = GetTopWindow(nullptr); hwnd != nullptr && guard < 8192; hwnd = GetWindow(hwnd, GW_HWNDNEXT), ++guard) {
      ImGuiViewport *viewport = FindViewport(hwnd);
      if (viewport == nullptr || IsWindowVisible(hwnd) == 0 || IsIconic(hwnd) != 0) {
        continue;
      }
      RECT client{};
      GetClientRect(hwnd, &client);
      POINT origin{0, 0};
      ClientToScreen(hwnd, &origin);
      if (point.x < origin.x || point.x >= origin.x + client.right || point.y < origin.y || point.y >= origin.y + client.bottom) {
        continue;
      }
      if (skipTransparent && hwnd != backend->mainHwnd && AnswersTransparent(hwnd, point)) {
        continue; // el panel arrastrado no cuenta, sí la de debajo
      }
      return viewport;
    }
    return nullptr;
  }

  void RequestCapture(ImGuiID viewport, std::function<void(sf::Image)> sink) {
    if (backend != nullptr) {
      backend->captureViewport = viewport;
      backend->captureSink = std::move(sink);
    }
  }

  void SetCaptureOnPress(bool enabled) {
    if (backend != nullptr) {
      backend->options.captureOnPress = enabled;
    }
  }
} // namespace AeEditor::Viewports
