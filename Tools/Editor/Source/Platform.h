#pragma once

#include "Editor/MonitorLayout.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Lo poco que el editor pide al sistema operativo y que ni la biblioteca estándar ni SFML ofrecen. Privado del editor.
namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name); // variable de entorno, sin pasar por la página de códigos
  std::filesystem::path ExecutableDirectory(); // carpeta del ejecutable; vacía si el sistema no la da
  bool OpenFolder(const std::filesystem::path &folder); // la muestra en el explorador de archivos; false si no se pudo

  // nativeWindow es el HWND de la ventana en Windows. En los demás sistemas no hay equivalente: no hacen nada.
  bool IsMaximized(void *nativeWindow);
  bool IsMinimized(void *nativeWindow); // en la barra de tareas: SFML conserva el último tamaño y no lo dice
  ScreenRect ClientArea(void *nativeWindow); // su área cliente en la pantalla; vacía si el sistema no la da
  void ConfineCursor(const std::optional<ScreenRect> &area); // encierra el ratón del sistema en ese rectángulo; sin valor, lo suelta
  std::filesystem::path DocumentsFolder(); // Documentos del usuario; vacía si el sistema no la da
  bool IsLink(const std::filesystem::path &path); // enlace simbólico o punto de montaje (unión de Windows): no se sigue
  // Una entrada de una carpeta, leída de una vez con su tipo, su tamaño y su última escritura.
  struct FolderEntry {
    std::filesystem::path name;
    bool directory = false;
    bool link = false; // enlace simbólico o punto de montaje: no se entra en él
    std::uintmax_t size = 0;
    long long written = 0; // última escritura, en unidades del sistema: solo sirve para comparar
  };
  // Lo que hay en una carpeta con una sola lectura del sistema por carpeta; vacía si no se puede leer.
  std::vector<FolderEntry> ListFolder(const std::filesystem::path &folder);
  // Abre un archivo en el editor de código. command vacío: la aplicación que el sistema asocia al archivo. Si no, se
  // sustituyen {file} y {line} (sin {file}, la ruta va al final, entre comillas). false si no se pudo lanzar.
  bool OpenInEditor(const std::string &command, const std::filesystem::path &file, int line);
  // Ejecuta work en un hilo propio en STA, el modelo que piden los diálogos de Windows, y atiende los mensajes de este hilo hasta que acaba.
  // Así un diálogo abre aunque este hilo esté en MTA (el audio de SFML lo deja así) y su dueña le contesta mientras espera (H-53).
  void RunInStaThread(const std::function<void()> &work);
  // Diálogo del sistema para elegir un archivo, modal sobre owner. Vacío si se canceló.
  std::optional<std::filesystem::path> PickFile(void *owner, const std::string &title);
  // Diálogo del sistema para elegir una carpeta, modal sobre owner. Vacío si se canceló o no se pudo abrir.
  std::optional<std::filesystem::path> PickFolder(void *owner, const std::string &title, const std::filesystem::path &start);
  void Maximize(void *nativeWindow);
  // Espera, durmiendo, a la próxima composición del escritorio (en Windows, DwmFlush); false si el sistema no la ofrece.
  bool WaitForPresent();
  unsigned long CurrentProcessId();
  bool ProcessRunning(unsigned long id); // false si ya terminó o no existe

  // Eliminar del disco (4C.3, Docs 12 §9): solo a la papelera del sistema, nunca un borrado definitivo.
  std::filesystem::path UserFolder(); // carpeta del usuario (C:\Users\<nombre>); vacía si el sistema no la da
  bool HasRecycleBin(const std::filesystem::path &path); // la unidad de path tiene papelera (una de red, por ejemplo, no)
  // Envía la carpeta entera a la papelera, sin diálogos. Con error vacío si salió bien; si no, la causa y nada borrado.
  std::string SendToRecycleBin(const std::filesystem::path &folder);
  // Ejecuta un programa sin ventana y devuelve su salida; nullopt si no se pudo lanzar o tardó más de timeoutMs.
  std::optional<std::string> RunAndRead(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, unsigned timeoutMs);
} // namespace AeEditor::Platform
