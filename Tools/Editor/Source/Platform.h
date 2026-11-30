#pragma once

#include <filesystem>
#include <optional>
#include <string>

// Lo poco que el editor pide al sistema operativo y que ni la biblioteca estándar ni SFML ofrecen. Privado del editor.
namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name); // variable de entorno, sin pasar por la página de códigos
  std::filesystem::path ExecutableDirectory(); // carpeta del ejecutable; vacía si el sistema no la da
  bool OpenFolder(const std::filesystem::path &folder); // la muestra en el explorador de archivos; false si no se pudo

  // nativeWindow es el HWND de la ventana en Windows. En los demás sistemas no hay equivalente: no hacen nada.
  bool IsMaximized(void *nativeWindow);
  bool IsMinimized(void *nativeWindow); // en la barra de tareas: SFML conserva el último tamaño y no lo dice
  std::filesystem::path DocumentsFolder(); // Documentos del usuario; vacía si el sistema no la da
  // Diálogo del sistema para elegir una carpeta, modal sobre owner. Vacío si se canceló o no se pudo abrir.
  std::optional<std::filesystem::path> PickFolder(void *owner, const std::string &title, const std::filesystem::path &start);
  void Maximize(void *nativeWindow);
} // namespace AeEditor::Platform
