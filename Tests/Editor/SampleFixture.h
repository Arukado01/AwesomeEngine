#pragma once

// Remotos locales de las pruebas de muestras (4C.5): una raíz publicada en git con su etiqueta y en un .zip, por file://.
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace SampleFixture {
  namespace fs = std::filesystem;

  struct Remote {
    fs::path origin; // la raíz publicada
    std::string url; // repositorio desnudo con la etiqueta v1.0.0, como file:///
    std::string commit; // el commit de la etiqueta
    std::string archiveUrl; // la misma raíz en un .zip, como file:///
    std::string sha256; // la huella del .zip
  };

  inline std::string Quoted(const fs::path &path) { return "\"" + AeProject::Text::PathToUtf8(path) + "\""; }

  inline std::string FileUrl(const fs::path &path) { return "file:///" + AeProject::Text::PathToUtf8(path.generic_string()); }

  inline bool Run(const std::string &command) { return std::system((command + " >nul 2>nul").c_str()) == 0; }

  // La primera línea que escribe una orden, sin el salto final.
  inline std::string FirstLine(const std::string &command) {
    std::string text;
    if (FILE *pipe = _popen(command.c_str(), "r"); pipe != nullptr) {
      char buffer[512];
      if (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        text = buffer;
      }
      _pclose(pipe);
    }
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
      text.pop_back();
    }
    return text;
  }

  // Crea en base la raíz «origen» con un juego, la publica en remote.git con la etiqueta v1.0.0 y en origen.zip.
  inline Remote Publish(const fs::path &base) {
    Remote remote;
    remote.origin = base / "origen";
    if (RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(remote.origin), "--id", "Isla", "--profile", "minimal@1"}) != 0) {
      return remote;
    }
    const std::string git = "git -C " + Quoted(remote.origin) + " ";
    const bool committed = Run(git + "init -q") && Run(git + "add -A") &&
                           Run(git + "-c user.name=prueba -c user.email=prueba@example.invalid commit -q -m \"Muestra de prueba\"") &&
                           Run(git + "tag v1.0.0");
    const fs::path bare = base / "remote.git";
    if (!committed || !Run("git clone -q --bare " + Quoted(remote.origin) + " " + Quoted(bare))) {
      return remote;
    }
    remote.url = FileUrl(bare);
    remote.commit = FirstLine(git + "rev-parse HEAD");
    const fs::path archive = base / "origen.zip";
    if (Run("cmake -E chdir " + Quoted(base) + " cmake -E tar cf " + Quoted(archive) + " --format=zip origen")) {
      remote.archiveUrl = FileUrl(archive);
      remote.sha256 = FirstLine("cmake -E sha256sum " + Quoted(archive));
      remote.sha256 = remote.sha256.substr(0, remote.sha256.find(' '));
    }
    return remote;
  }

  // Un manifiesto de una sola muestra, como el del motor pero con la fuente que se le pase en JSON.
  inline std::string Manifest(const std::string &id, const std::string &source) {
    return "{\"schemaVersion\": 1, \"samples\": [{\"id\": \"" + id + "\", \"title\": \"Demos de prueba\", \"summary\": \"Un juego\", \"project\": \"" + id +
           "\", \"bytes\": 4096, \"source\": " + source + "}]}";
  }

  inline std::string GitSource(const std::string &url, const std::string &commit) {
    return "{\"type\": \"git\", \"url\": \"" + url + "\", \"ref\": \"v1.0.0\", \"commit\": \"" + commit + "\"}";
  }

  // Borra lo que se creó en base con git dentro (sus objetos son de solo lectura): la carpeta temporal queda vacía.
  inline void Clean(const fs::path &base) {
    std::error_code ec;
    for (const fs::directory_entry &entry : fs::directory_iterator(base, ec)) {
      (void)AeProject::Files::RemoveTree(entry.path());
    }
  }
} // namespace SampleFixture
