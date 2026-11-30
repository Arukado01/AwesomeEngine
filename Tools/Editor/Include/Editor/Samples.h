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

// Muestras opcionales (4C.5, Docs 12 §11): el manifiesto fijado y la descarga verificada, sin interfaz.
namespace AeEditor {
  class ChildProcess;
  class ProjectManager;

  inline constexpr int SAMPLES_SCHEMA_VERSION = 1;

  // De dónde sale una muestra y con qué huella se comprueba.
  struct SampleSource {
    enum class Type { Git, Archive, Path };
    Type type = Type::Git;
    std::string url; // git y archive
    std::string ref; // git: una etiqueta, nunca una rama móvil
    std::string commit; // git: el commit que debe dar la etiqueta, 40 cifras
    std::string sha256; // archive: la huella del archivo, 64 cifras
    std::filesystem::path path; // path: una carpeta local que se registra sin copiar, para desarrollo y pruebas
  };

  struct SampleInfo {
    std::string id; // su carpeta: <carpeta de proyectos>/Samples/<id>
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

  // Lee lo que cumple el esquema; cada muestra que no lo cumple se descarta y se anota en problems con su campo.
  SamplesManifest ReadSamplesManifest(const nlohmann::json &document, std::vector<std::string> &problems);
  // El archivo entero: vacío si no se pudo leer o no es JSON (error dice por qué).
  std::optional<SamplesManifest> LoadSamplesManifest(const std::filesystem::path &file, std::vector<std::string> &problems, std::string &error);

  std::filesystem::path SamplesFolder(const std::filesystem::path &projectsFolder); // <carpeta de proyectos>/Samples
  std::filesystem::path SampleDestination(const std::filesystem::path &projectsFolder, const SampleInfo &sample);
  std::filesystem::path SampleStaging(const std::filesystem::path &projectsFolder, const SampleInfo &sample); // Samples/.ae-staging/<id>

  enum class SampleState { Idle, Running, Installed, Failed, Cancelled };
  enum class SampleFailure {
    None,
    Busy, // ya hay una descarga en marcha
    Occupied, // la carpeta de destino ya existe: no se toca
    MissingTools, // falta cmake o git en PATH
    CannotStart, // el sistema no lanzó el proceso, o el manifiesto pide algo imposible
    Download, // la red o el servidor fallaron
    Verification, // lo bajado no coincide con el commit o el SHA-256 del manifiesto
    Invalid, // lo bajado no es una raíz válida
    Register, // no se pudo anotar en projects.json
  };

  struct SampleSettings {
    std::filesystem::path script; // Tools/Editor/Scripts/FetchSample.cmake del motor
    std::wstring cmake = L"cmake"; // las pruebas la sustituyen por un simulador
    std::optional<std::wstring> path; // PATH de los hijos; sin valor, el del editor
  };

  // Lo que el gestor hace con una raíz bajada: validarla y registrarla. Cada uno devuelve vacío si salió bien o la causa.
  struct SampleHooks {
    std::function<std::string(const std::filesystem::path &root)> validate;
    std::function<std::string(const std::filesystem::path &root)> registerRoot;
  };
  SampleHooks HooksFor(ProjectManager &manager); // InspectRoot del catálogo del motor y AddExisting como muestra

  // Una descarga cada vez, preparada en Samples/.ae-staging: solo comprobada y válida pasa a Samples/<id> y se registra.
  class SampleInstaller {
  private:
    std::unique_ptr<ChildProcess> process_;
    SampleInfo sample_;
    std::filesystem::path staging_;
    std::filesystem::path destination_;
    SampleHooks hooks_;
    SampleState state_ = SampleState::Idle;
    SampleFailure failure_ = SampleFailure::None;
    std::string detail_; // la causa, en inglés: la interfaz la presenta con su texto
    std::vector<std::string> output_;
    std::string pending_;
    unsigned long launches_ = 0; // procesos lanzados desde que existe: 0 mientras no se pulse «Descargar»

    void Fail(SampleFailure failure, std::string detail);
    void Finish(int code);
    void Consume(const std::string &text);
    void DropStaging();

  public:
    SampleInstaller();
    ~SampleInstaller(); // cancela lo que siga: no queda ninguna preparación a medias
    SampleInstaller(const SampleInstaller &) = delete;
    SampleInstaller &operator=(const SampleInstaller &) = delete;

    // false si no empezó: State() es Failed y Failure() dice por qué. Una muestra path termina aquí mismo.
    bool Start(const SampleInfo &sample, const std::filesystem::path &projectsFolder, const SampleSettings &settings, SampleHooks hooks);
    void Update(); // cada frame: salida nueva y, al terminar, comprobar, validar, mover y registrar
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
