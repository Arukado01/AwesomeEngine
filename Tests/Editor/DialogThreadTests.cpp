// Diálogos del sistema con el hilo del editor en MTA (H-53): el audio de SFML (miniaudio) deja así el hilo principal del editor de una raíz.
// RunInStaThread ejecuta el trabajo en un hilo STA propio y este hilo sigue contestando mensajes mientras espera; ninguna ventana se ve.
#include "Platform.h"
#include "TestSupport.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>

#include <cstdlib>

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // 1. Este hilo en MTA, como el del editor cuando suena el juego.
  EXPECT_TRUE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));

  // 2. Una ventana solo de mensajes de este hilo hace de dueña del diálogo: no se ve ni toma el foco.
  const HWND owner = CreateWindowExW(0, L"STATIC", L"dueña", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
  EXPECT_TRUE(owner != nullptr);

  // 3. El trabajo corre en otro hilo, en STA, y lo que manda a la dueña tiene respuesta aunque este hilo esté esperando.
  APTTYPE apartment = APTTYPE_CURRENT;
  APTTYPEQUALIFIER qualifier = APTTYPEQUALIFIER_NONE;
  DWORD worker = 0;
  bool answered = false;
  DWORD_PTR length = 0;
  AeEditor::Platform::RunInStaThread([&] {
    worker = GetCurrentThreadId();
    if (FAILED(CoGetApartmentType(&apartment, &qualifier))) {
      apartment = APTTYPE_CURRENT;
    }
    // Espera acotada: si nadie contesta, la prueba falla en vez de quedarse colgada como el editor.
    answered = SendMessageTimeoutW(owner, WM_GETTEXTLENGTH, 0, 0, SMTO_NORMAL, 5000, &length) != 0;
  });
  EXPECT_TRUE(worker != 0 && worker != GetCurrentThreadId());
  EXPECT_TRUE(apartment == APTTYPE_STA || apartment == APTTYPE_MAINSTA);
  EXPECT_TRUE(answered && length == 5); // «dueña» tiene cinco caracteres

  // 4. Un WM_QUIT que llega mientras se espera no se pierde: vuelve a la cola con su código.
  const DWORD self = GetCurrentThreadId();
  AeEditor::Platform::RunInStaThread([self] {
    PostThreadMessageW(self, WM_QUIT, 7, 0);
    Sleep(300); // el hilo que espera lo recoge antes de que este termine
  });
  MSG message{};
  EXPECT_TRUE(PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE) && message.wParam == 7);

  DestroyWindow(owner);
  CoUninitialize();
  return TestSupport::Result();
}
