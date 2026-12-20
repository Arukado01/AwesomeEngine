#pragma once

#include "Editor/MonitorLayout.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Lo que el editor pide al sistema y SFML no ofrece.
namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name); // variable de entorno, sin pasar por la página de códigos
  std::filesystem::path ExecutableDirectory(); // carpeta del ejecutable, vacía si el sistema no la da
  bool OpenFolder(const std::filesystem::path &folder); // la abre en el explorador, false si falla

  // El HWND en Windows, sin efecto en otros sistemas.
  bool IsMaximized(void *nativeWindow);
  bool IsMinimized(void *nativeWindow); // en la barra de tareas, SFML no lo dice
  void HoldMouse(void *nativeWindow); // captura el ratón si está libre, aunque salga
  ScreenRect ClientArea(void *nativeWindow); // área cliente en pantalla, vacía si no se sabe
  void ConfineCursor(const std::optional<ScreenRect> &area); // encierra el ratón ahí, sin valor lo suelta
  std::filesystem::path DocumentsFolder(); // Documentos del usuario, vacía si el sistema no la da
  bool IsLink(const std::filesystem::path &path); // enlace o punto de montaje que no se sigue
  // Entrada de carpeta con tipo, tamaño y última escritura.
  struct FolderEntry {
    std::filesystem::path name;
    bool directory = false;
    bool link = false; // enlace o punto de montaje, no se entra
    std::uintmax_t size = 0;
    long long written = 0; // última escritura, solo para comparar
  };
  // Contenido de una carpeta en una sola lectura.
  std::vector<FolderEntry> ListFolder(const std::filesystem::path &folder);
  // Abre el archivo en el editor configurado o el del sistema.
  bool OpenInEditor(const std::string &command, const std::filesystem::path &file, int line);
  // Ejecuta work en un hilo STA y atiende mensajes mientras.
  void RunInStaThread(const std::function<void()> &work);
  // Diálogo modal para elegir un archivo, vacío si se cancela.
  std::optional<std::filesystem::path> PickFile(void *owner, const std::string &title);
  // Diálogo modal para elegir una carpeta, vacío si se cancela.
  std::optional<std::filesystem::path> PickFolder(void *owner, const std::string &title, const std::filesystem::path &start);
  void Maximize(void *nativeWindow);
  // Pinta la barra de título con fondo y texto 0xRRGGBB.
  bool PaintTitleBar(void *nativeWindow, std::uint32_t background, std::uint32_t text);
  // Pone ese cursor en la barra de título y sus botones.
  bool SetTitleBarCursor(void *nativeWindow, const std::uint8_t *rgba, unsigned width, unsigned height, unsigned hotspotX, unsigned hotspotY);
  // Duerme hasta la próxima composición, false si no hay.
  bool WaitForPresent();
  unsigned long CurrentProcessId();
  bool ProcessRunning(unsigned long id); // false si ya terminó o no existe

  // Eliminar del disco va solo a la papelera.
  std::filesystem::path UserFolder(); // carpeta del usuario, vacía si el sistema no la da
  bool HasRecycleBin(const std::filesystem::path &path); // la unidad tiene papelera, una de red no
  // Envía la carpeta a la papelera sin diálogos.
  std::string SendToRecycleBin(const std::filesystem::path &folder);
  // Ejecuta sin ventana y devuelve su salida, o nullopt.
  std::optional<std::string> RunAndRead(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, unsigned timeoutMs);
} // namespace AeEditor::Platform
