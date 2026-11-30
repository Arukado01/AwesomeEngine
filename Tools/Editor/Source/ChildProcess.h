#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

// Proceso hijo cuya cancelación termina todo su árbol.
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

    // Lanza commandLine con cmd.exe, que halla los .cmd del PATH.
    bool Start(const std::wstring &commandLine, const std::filesystem::path &workingDirectory, const std::optional<std::wstring> &path = std::nullopt);
    // Lanza un ejecutable sin cmd.exe y espera a que suelte.
    bool StartProgram(const std::filesystem::path &program, const std::filesystem::path &workingDirectory,
                      const std::optional<std::wstring> &path = std::nullopt);
    std::string Drain(); // salida y errores nuevos, en sus bytes
    bool Running();
    std::optional<int> ExitCode(); // cuando ya terminó
    void Cancel(); // termina el árbol entero y espera a que acabe
    unsigned long Id() const; // 0 si no se lanzó
    unsigned long ActiveProcesses() const; // los del árbol que siguen vivos, nietos incluidos
  };

  // Programa que sobrevive al editor, sin trabajo ni tuberías.
  class DetachedProcess {
  private:
    struct Native;
    std::unique_ptr<Native> native_;

  public:
    DetachedProcess();
    ~DetachedProcess(); // suelta el manejador y el programa sigue
    DetachedProcess(const DetachedProcess &) = delete;
    DetachedProcess &operator=(const DetachedProcess &) = delete;

    // Los argumentos van tal cual tras el programa.
    bool Start(const std::filesystem::path &program, const std::wstring &arguments, const std::filesystem::path &workingDirectory);
    bool Running();
    std::optional<int> ExitCode(); // cuando ya terminó
    unsigned long Id() const; // 0 si no se lanzó
    bool BringToFront(); // trae su ventana al frente, false si no hay
  };
} // namespace AeEditor
