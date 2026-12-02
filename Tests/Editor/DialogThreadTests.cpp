// Diálogos del sistema desde un hilo MTA.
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
  // Este hilo en MTA como el del editor.
  EXPECT_TRUE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));

  // Ventana invisible que hace de dueña del diálogo.
  const HWND owner = CreateWindowExW(0, L"STATIC", L"dueña", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
  EXPECT_TRUE(owner != nullptr);

  // El trabajo va a un hilo STA y la dueña responde.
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
    // Espera acotada para fallar en vez de colgarse.
    answered = SendMessageTimeoutW(owner, WM_GETTEXTLENGTH, 0, 0, SMTO_NORMAL, 5000, &length) != 0;
  });
  EXPECT_TRUE(worker != 0 && worker != GetCurrentThreadId());
  EXPECT_TRUE(apartment == APTTYPE_STA || apartment == APTTYPE_MAINSTA);
  EXPECT_TRUE(answered && length == 5); // «dueña» tiene cinco caracteres

  // Un WM_QUIT durante la espera no se pierde.
  const DWORD self = GetCurrentThreadId();
  AeEditor::Platform::RunInStaThread([self] {
    PostThreadMessageW(self, WM_QUIT, 7, 0);
    Sleep(300); // el hilo que espera lo recoge antes
  });
  MSG message{};
  EXPECT_TRUE(PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE) && message.wParam == 7);

  DestroyWindow(owner);
  CoUninitialize();
  return TestSupport::Result();
}
