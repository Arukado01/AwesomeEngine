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
} // namespace AeEditor
