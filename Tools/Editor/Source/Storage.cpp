#include "Editor/Storage.h"

#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <chrono>
#include <exception>
#include <system_error>

namespace AeEditor::Storage {
  namespace {
    using namespace std::chrono_literals;

    constexpr auto LOCK_WAIT = 2000ms; // gestor y editor pueden escribir a la vez
    constexpr int MAX_SET_ASIDE = 99; // copias apartadas que se conservan antes de rendirse

    // Añade el sufijo en la misma carpeta y volumen.
    std::filesystem::path WithSuffix(std::filesystem::path path, const char *suffix) {
      path += suffix;
      return path;
    }

    // Problemas del generador en una sola línea.
    std::string Describe(const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &problem : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(problem);
      }
      return text.empty() ? std::string(failure.what()) : text;
    }
  } // namespace

  ReadResult Read(const std::filesystem::path &path) {
    try {
      std::optional<std::string> bytes = AeProject::Files::Read(path);
      if (!bytes) {
        return {ReadStatus::Missing, {}, {}};
      }
      return {ReadStatus::Ok, std::move(*bytes), {}};
    } catch (const AeProject::Failure &failure) {
      return {ReadStatus::IoError, {}, Describe(failure)};
    } catch (const std::exception &cause) {
      return {ReadStatus::IoError, {}, AeProject::Text::PathToUtf8(path) + ": " + cause.what()};
    }
  }

  std::string Replace(const std::filesystem::path &path, std::string_view bytes) {
    try {
      // El bloqueo cubre temporal y renombrado entre escritores.
      const AeProject::Files::ExclusiveLock lock(WithSuffix(path, ".lock"), "editor file", LOCK_WAIT);
      const std::filesystem::path temporary = WithSuffix(path, ".tmp");
      AeProject::Files::Write(temporary, bytes);
      AeProject::Files::Replace(temporary, path); // atómico, se ve el anterior o el nuevo
      return {};
    } catch (const AeProject::Failure &failure) {
      return Describe(failure);
    } catch (const std::exception &cause) {
      return AeProject::Text::PathToUtf8(path) + ": " + cause.what();
    }
  }

  std::optional<std::filesystem::path> SetAside(const std::filesystem::path &path, std::string &error) {
    try {
      for (int attempt = 1; attempt <= MAX_SET_ASIDE; ++attempt) {
        // Nombre apartado que conserva la extensión y nunca se repite.
        std::filesystem::path target = path;
        target.replace_extension();
        target += ".damaged-" + std::to_string(attempt);
        target += path.extension();
        if (AeProject::Files::PublishNew(path, target)) {
          return target;
        }
      }
      error = AeProject::Text::PathToUtf8(path) + ": too many damaged copies set aside; remove some of them";
    } catch (const AeProject::Failure &failure) {
      error = Describe(failure);
    } catch (const std::exception &cause) {
      error = AeProject::Text::PathToUtf8(path) + ": " + cause.what();
    }
    return std::nullopt;
  }
} // namespace AeEditor::Storage
