#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Muestras opcionales con manifiesto fijado y descarga verificada.
namespace AeEditor {
  class ChildProcess;
  class ProjectManager;

  inline constexpr int SAMPLES_SCHEMA_VERSION = 1;

  // Origen de una muestra y su huella.
  struct SampleSource {
    enum class Type { Git, Archive, Path };
    Type type = Type::Git;
    std::string url; // git y archive
    std::string ref; // etiqueta git, nunca una rama móvil
    std::string commit; // commit de la etiqueta git, 40 cifras
    std::string sha256; // huella de archive, 64 cifras
    std::filesystem::path path; // carpeta local que se registra sin copiar
  };

  struct SampleInfo {
    std::string id; // carpeta <carpeta de proyectos>/Samples/<id>
    std::string title;
    std::string summary;
    std::string project; // nombre del proyecto de CMake, el de su ejecutable
    std::uint64_t bytes = 0; // lo que ocupa, para avisar antes de descargar
    SampleSource source;
    std::string engine; // commit del motor con el que se verificó
  };

  struct SamplesManifest {
    std::vector<SampleInfo> samples;
    const SampleInfo *Find(std::string_view id) const;
  };

  // Lee las muestras válidas y anota las que descarta.
  SamplesManifest ReadSamplesManifest(const nlohmann::json &document, std::vector<std::string> &problems);
  // Lee el manifiesto, vacío si no es JSON legible.
  std::optional<SamplesManifest> LoadSamplesManifest(const std::filesystem::path &file, std::vector<std::string> &problems, std::string &error);

  std::filesystem::path SamplesFolder(const std::filesystem::path &projectsFolder); // <carpeta de proyectos>/Samples
  std::filesystem::path SampleDestination(const std::filesystem::path &projectsFolder, const SampleInfo &sample);
  std::filesystem::path SampleStaging(const std::filesystem::path &projectsFolder, const SampleInfo &sample); // Samples/.ae-staging/<id>

  enum class SampleState { Idle, Running, Installed, Failed, Cancelled };
  enum class SampleFailure {
    None,
    Busy, // ya hay una descarga en marcha
    Occupied, // el destino ya existe y no se toca
    MissingTools, // falta cmake o git en PATH
    CannotStart, // no se lanzó el proceso o el manifiesto es imposible
    Download, // la red o el servidor fallaron
    Verification, // lo bajado no coincide con commit o SHA-256
    Invalid, // lo bajado no es una raíz válida
    Register, // no se pudo anotar en projects.json
  };

  struct SampleSettings {
    std::filesystem::path script; // Tools/Editor/Scripts/FetchSample.cmake del motor
    std::wstring cmake = L"cmake"; // las pruebas la sustituyen por un simulador
    std::optional<std::wstring> path; // PATH de los hijos, sin valor el del editor
  };

  // Validar y registrar la raíz bajada, vacío si salió bien.
  struct SampleHooks {
    std::function<std::string(const std::filesystem::path &root)> validate;
    std::function<std::string(const std::filesystem::path &root)> registerRoot;
  };
  SampleHooks HooksFor(ProjectManager &manager); // InspectRoot del catálogo del motor y AddExisting como muestra

  // Una descarga a la vez, comprobada antes de pasar a Samples.
  class SampleInstaller {
  private:
    std::unique_ptr<ChildProcess> process_;
    SampleInfo sample_;
    std::filesystem::path staging_;
    std::filesystem::path destination_;
    SampleHooks hooks_;
    SampleState state_ = SampleState::Idle;
    SampleFailure failure_ = SampleFailure::None;
    std::string detail_; // causa en inglés que la interfaz traduce
    std::vector<std::string> output_;
    std::string pending_;
    unsigned long launches_ = 0; // procesos lanzados, 0 hasta pulsar «Descargar»

    void Fail(SampleFailure failure, std::string detail);
    void Finish(int code);
    void Consume(const std::string &text);
    void DropStaging();

  public:
    SampleInstaller();
    ~SampleInstaller(); // cancela lo que siga sin dejar nada a medias
    SampleInstaller(const SampleInstaller &) = delete;
    SampleInstaller &operator=(const SampleInstaller &) = delete;

    // Devuelve false si no empezó, una muestra path acaba aquí.
    bool Start(const SampleInfo &sample, const std::filesystem::path &projectsFolder, const SampleSettings &settings, SampleHooks hooks);
    void Update(); // cada frame lee salida y al final comprueba y registra
    void Cancel();

    bool Busy() const { return state_ == SampleState::Running; }
    SampleState State() const { return state_; }
    SampleFailure Failure() const { return failure_; }
    const std::string &Detail() const { return detail_; }
    const std::string &SampleId() const { return sample_.id; }
    const std::filesystem::path &Destination() const { return destination_; }
    const std::vector<std::string> &Output() const { return output_; }
    unsigned long Launches() const { return launches_; }
    unsigned long ActiveProcesses() const;
  };
} // namespace AeEditor
