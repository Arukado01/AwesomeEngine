#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

// Proceso hijo del editor (4C.4): su salida llega por otro hilo y cancelarlo termina su árbol entero, nietos incluidos.
namespace AeEditor {
  class ChildProcess {
  private:
    struct Native;
    std::unique_ptr<Native> native_;

    bool Launch(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path);

  public:
    ChildProcess();
    ~ChildProcess(); // si sigue vivo, termina su árbol
    ChildProcess(const ChildProcess &) = delete;
    ChildProcess &operator=(const ChildProcess &) = delete;

    // Lanza commandLine con cmd.exe, que también encuentra los .cmd del PATH; path, si se da, sustituye al PATH del hijo.
    bool Start(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path = std::nullopt);
    // Lanza un ejecutable sin cmd.exe: el proceso es el propio programa, y al cancelarlo se espera a que suelte su archivo.
    bool StartProgram(const std::filesystem::path &program, const std::filesystem::path &workingDirectory,
                      const std::optional<std::wstring> &path = std::nullopt);
    std::string Drain(); // lo que escribió (salida y errores) desde la última vez, en los bytes que dio
    bool Running();
    std::optional<int> ExitCode(); // cuando ya terminó
    void Cancel(); // termina el árbol entero y espera a que acabe
    unsigned long Id() const; // 0 si no se lanzó
    unsigned long ActiveProcesses() const; // los del árbol que siguen vivos, nietos incluidos
  };

  // Un programa que sobrevive al editor que lo lanza, como el editor de una raíz (4C.7): sin objeto de trabajo ni tuberías.
  class DetachedProcess {
  private:
    struct Native;
    std::unique_ptr<Native> native_;

  public:
    DetachedProcess();
    ~DetachedProcess(); // solo suelta su manejador: el programa sigue
    DetachedProcess(const DetachedProcess &) = delete;
    DetachedProcess &operator=(const DetachedProcess &) = delete;

    // arguments va detrás del programa tal cual; el directorio de trabajo es workingDirectory.
    bool Start(const std::filesystem::path &program, const std::wstring &arguments, const std::filesystem::path &workingDirectory);
    bool Running();
    std::optional<int> ExitCode(); // cuando ya terminó
    unsigned long Id() const; // 0 si no se lanzó
    bool BringToFront(); // su ventana principal pasa al frente; false si no tiene ninguna visible
  };
} // namespace AeEditor
