#pragma once
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Documento de escena v1, sin SFML.
struct SceneDocument {
  static constexpr int SCHEMA_VERSION = 1; // versión del formato que lee y escribe este motor

  // Límites del formato.
  static constexpr int MAX_ID = 2147483646; // mayor ID de objeto
  static constexpr std::size_t MAX_OBJECTS = 65536;
  static constexpr std::size_t MAX_LAYERS = 64;
  static constexpr std::size_t MAX_COMPONENTS = 32; // por objeto
  static constexpr std::size_t MAX_PARAMS = 64; // por comportamiento
  static constexpr std::size_t MAX_KEY = 64; // nombre del nivel, capas, marcadores, comportamientos y parámetros
  static constexpr std::size_t MAX_TEXT = 256; // nombres de objeto y textos de parámetros, en bytes UTF-8
  static constexpr std::size_t MAX_PATH = 240; // rutas de recursos
  static constexpr std::uintmax_t MAX_FILE = 64u * 1024u * 1024u; // un archivo mayor no se lee
  static constexpr double MAX_COORDINATE = 1000000; // posiciones, orígenes, cajas y tamaños, en valor absoluto
  static constexpr double MAX_SCALE = 1000; // escala de un objeto, en valor absoluto
  static constexpr int MAX_ORDER = 1000000; // orden de capas y objetos, en valor absoluto

  // Un problema con archivo, campo y causa.
  struct Problem {
    std::string code; // causa estable en inglés, como "duplicate-id"
    std::string file; // archivo de origen
    std::string field; // campo con el problema, como "objects[2].parent"
    std::string detail; // explicación en inglés
    bool warning = false; // un aviso no invalida el documento
  };
  using Problems = std::vector<Problem>;

  using Vector = std::array<double, 2>; // x, y
  using Rect = std::array<double, 4>; // x, y, ancho y alto, en coordenadas del objeto
  using PixelRect = std::array<int, 4>; // recorte en píxeles
  using Size = std::array<int, 2>; // ancho y alto enteros
  using Color = std::array<int, 4>; // r, g, b y a, de 0 a 255

  // Posición, giro y escala respecto del padre.
  struct Transform {
    Vector position{0, 0};
    double rotation = 0; // grados, en el mismo sentido que SFML
    Vector scale{1, 1}; // nunca 0
    bool operator==(const Transform &) const = default;
  };

  // Imagen de una textura de Content/Textures/.
  struct Sprite {
    std::string texture; // ruta relativa a Content/Textures/
    std::optional<PixelRect> rect; // recorte, o la textura entera
    Vector origin{0, 0}; // punto de la imagen en la posición del objeto
    Color color{255, 255, 255, 255};
    bool visible = true;
    bool operator==(const Sprite &) const = default;
  };

  enum class Playback { Loop, Once }; // "loop" u "once" en el documento

  // Clip que anima el sprite del objeto.
  struct Animation {
    int first = 0; // primer cuadro del clip en la hoja
    int frames = 1; // cuadros del clip
    double fps = 1; // cuadros por segundo
    int columns = 1; // columnas de la hoja
    Size frameSize{1, 1}; // tamaño de un cuadro, en píxeles
    Playback mode = Playback::Loop;
    bool autoplay = true; // arranca sola al crear el objeto
    bool operator==(const Animation &) const = default;
  };

  // Caja alineada con los ejes, sin giro.
  struct Collider {
    Rect box{0, 0, 1, 1};
    bool trigger = false; // avisa al entrar y al salir sin bloquear
    bool operator==(const Collider &) const = default;
  };

  enum class Channel { Music, Effect }; // "music" o "effect" en el documento

  // Sonido del grupo de audio de la escena.
  struct Audio {
    std::string sound; // música o efecto de sonido
    Channel channel = Channel::Effect;
    double volume = 100; // de 0 a 100
    bool loop = false;
    bool autoplay = false; // suena al crear el objeto
    bool operator==(const Audio &) const = default;
  };

  // Vista centrada en el objeto.
  struct Camera {
    Vector size{800, 600}; // tamaño de la vista en unidades del mundo
    bool primary = false; // como mucho una por nivel
    bool operator==(const Camera &) const = default;
  };

  // Punto o caja con un tipo del proyecto.
  struct Marker {
    std::string kind;
    std::optional<Rect> box; // sin caja, es un punto en la posición del objeto
    bool operator==(const Marker &) const = default;
  };

  using Value = std::variant<bool, double, std::string>; // valor de un parámetro de comportamiento

  // Comportamiento C++ registrado por el proyecto.
  struct Behavior {
    std::string id;
    std::map<std::string, Value> params; // se escriben por orden alfabético
    bool operator==(const Behavior &) const = default;
  };

  // Componentes de la versión 1.
  using Component = std::variant<Sprite, Animation, Collider, Audio, Camera, Marker, Behavior>;

  // Grupo de objetos con un orden de dibujo.
  struct Layer {
    std::string id;
    int order = 0;
    bool visible = true;
    bool locked = false; // el editor no la selecciona en la vista
    bool operator==(const Layer &) const = default;
  };

  // Un elemento del nivel.
  struct Object {
    int id = 0; // ID estable del objeto
    std::string name;
    std::optional<int> parent; // ID del padre
    std::string layer;
    int order = 0; // orden dentro de la capa
    Transform transform;
    std::vector<Component> components; // en el orden del documento

    // El primer componente de ese tipo, o nullptr.
    template <class T> const T *Find() const {
      for (const Component &component : components) {
        if (const T *found = std::get_if<T>(&component)) {
          return found;
        }
      }
      return nullptr;
    }

    template <class T> T *Find() { return const_cast<T *>(static_cast<const Object *>(this)->Find<T>()); }

    bool operator==(const Object &) const = default;
  };

  std::string name; // nombre del nivel y de su archivo, sin la extensión
  int nextId = 1; // siguiente ID libre
  Size grid{16, 16}; // paso de la rejilla del editor
  std::vector<Layer> layers;
  std::vector<Object> objects; // en el orden del documento

  bool operator==(const SceneDocument &) const = default;

  const Object *Find(int id) const; // nullptr si ningún objeto tiene ese ID
  Object *Find(int id);
  const Layer *FindLayer(std::string_view id) const;
  int AllocateId(); // reserva el siguiente ID sin reutilizarlo

  // Objetos en orden de dibujo.
  std::vector<std::size_t> DrawOrder() const;

  // Errores y avisos de un documento en memoria.
  Problems Validate(const std::string &file = {}) const;

  // Texto estable de un documento válido.
  std::string ToText() const;

  static std::string Describe(const Problem &problem); // describe un problema en una línea
  static bool HasErrors(const Problems &problems); // algún problema que no es un aviso
  static bool IsKey(std::string_view key); // nombre válido de capa, marcador o parámetro
  static bool IsLevelName(std::string_view name); // nombre válido de nivel
  static std::string PathProblem(std::string_view path); // comprueba que la ruta no sale de Content/

  // Migra el JSON a la versión siguiente.
  struct Migration {
    int from = 0;
    std::function<bool(nlohmann::json &document, const std::string &file, Problems &problems)> apply;
  };
  static const std::vector<Migration> &Migrations(); // migraciones conocidas

  // Cómo terminó una lectura.
  enum class Status {
    Ok, // documento válido
    Invalid, // documento dañado o incorrecto
    FutureVersion, // de un motor más nuevo, no se toca
    Missing, // el archivo no existe
    IoError // el archivo no se pudo leer
  };

  struct ReadResult;

  // Lee un texto y migra versiones anteriores.
  static ReadResult Parse(std::string_view text, const std::string &file, const std::vector<Migration> &migrations = Migrations());

  // Lee un archivo sin cambiarlo nunca.
  static ReadResult Load(const std::filesystem::path &path, const std::string &file,
                         const std::vector<Migration> &migrations = Migrations());
};

// Resultado de una lectura.
struct SceneDocument::ReadResult {
  Status status = Status::Invalid;
  std::optional<SceneDocument> document; // solo con Status::Ok
  int version = 0; // versión leída, 0 si no se pudo
  std::vector<std::string> migrations; // saltos aplicados a la copia en memoria, como "0->1"
  Problems problems; // errores y avisos en el orden en que se encontraron

  explicit operator bool() const { return status == Status::Ok; }
};
