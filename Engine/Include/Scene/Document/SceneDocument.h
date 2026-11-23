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

// Documento de escena v1 (Docs 13 §4): lo que guarda el editor de niveles y ejecuta la escena documental.
// Es portable, sin SFML ni ventana, y sus tipos viven dentro de SceneDocument para no ocupar más nombres globales.
struct SceneDocument {
  static constexpr int SCHEMA_VERSION = 1; // versión del formato que lee y escribe este motor

  // Límites del formato: un valor fuera de ellos es un dato dañado o un tamaño sin control.
  static constexpr int MAX_ID = 2147483646; // el mayor ID de objeto; nextId puede valer uno más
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

  // Un problema al leer o validar, con archivo, campo y causa, como los diagnósticos de Config.json.
  struct Problem {
    std::string code; // causa estable en inglés, como "duplicate-id"
    std::string file; // archivo leído; vacío si el texto no salió de un archivo
    std::string field; // campo con el problema, como "objects[2].parent"
    std::string detail; // explicación en inglés
    bool warning = false; // un aviso no invalida el documento
  };
  using Problems = std::vector<Problem>;

  using Vector = std::array<double, 2>; // x, y
  using Rect = std::array<double, 4>; // x, y, ancho y alto, en coordenadas del objeto
  using PixelRect = std::array<int, 4>; // x, y, ancho y alto de un recorte de textura, en píxeles
  using Size = std::array<int, 2>; // ancho y alto enteros
  using Color = std::array<int, 4>; // r, g, b y a, de 0 a 255

  // Posición, giro y escala respecto del padre, o del mundo si no tiene padre.
  struct Transform {
    Vector position{0, 0};
    double rotation = 0; // grados, en el mismo sentido que SFML
    Vector scale{1, 1}; // nunca 0
    bool operator==(const Transform &) const = default;
  };

  // Imagen de una textura de Content/Textures/.
  struct Sprite {
    std::string texture; // ruta relativa a Content/Textures/
    std::optional<PixelRect> rect; // recorte; sin él se dibuja la textura entera
    Vector origin{0, 0}; // punto de la imagen que cae en la posición del objeto
    Color color{255, 255, 255, 255};
    bool visible = true;
    bool operator==(const Sprite &) const = default;
  };

  enum class Playback { Loop, Once }; // "loop" u "once" en el documento

  // Clip de una hoja de sprites que anima el sprite del mismo objeto.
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

  // Caja alineada con los ejes: sigue la posición y la escala del objeto, pero no gira.
  struct Collider {
    Rect box{0, 0, 1, 1};
    bool trigger = false; // un disparador avisa al entrar y al salir; no bloquea
    bool operator==(const Collider &) const = default;
  };

  enum class Channel { Music, Effect }; // "music" o "effect" en el documento

  // Sonido del grupo de audio de la escena.
  struct Audio {
    std::string sound; // relativa a Content/Musics/ si es música y a Content/Sounds/ si es un efecto
    Channel channel = Channel::Effect;
    double volume = 100; // de 0 a 100
    bool loop = false;
    bool autoplay = false; // suena al crear el objeto
    bool operator==(const Audio &) const = default;
  };

  // Vista centrada en el objeto; la primaria es la que usa la escena al dibujar.
  struct Camera {
    Vector size{800, 600}; // tamaño de la vista en unidades del mundo
    bool primary = false; // como mucho una por nivel
    bool operator==(const Camera &) const = default;
  };

  // Punto o caja con un tipo que define el proyecto, como "spawn" o "goal".
  struct Marker {
    std::string kind;
    std::optional<Rect> box; // sin caja, es un punto en la posición del objeto
    bool operator==(const Marker &) const = default;
  };

  using Value = std::variant<bool, double, std::string>; // valor de un parámetro de comportamiento

  // Comportamiento C++ que el proyecto registró con este nombre; el documento solo guarda sus parámetros.
  struct Behavior {
    std::string id;
    std::map<std::string, Value> params; // se escriben por orden alfabético
    bool operator==(const Behavior &) const = default;
  };

  // Conjunto cerrado de componentes de la versión 1: no hay tipos que añada un proyecto.
  using Component = std::variant<Sprite, Animation, Collider, Audio, Camera, Marker, Behavior>;

  // Grupo de objetos con un orden de dibujo.
  struct Layer {
    std::string id;
    int order = 0;
    bool visible = true;
    bool locked = false; // el editor no la selecciona en la vista
    bool operator==(const Layer &) const = default;
  };

  // Un elemento del nivel; no es una entidad global: lo posee la escena que carga el documento.
  struct Object {
    int id = 0; // estable: no cambia al renombrar ni al mover el objeto
    std::string name;
    std::optional<int> parent; // ID del padre; su transformación se compone con la del hijo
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
  int nextId = 1; // siguiente ID libre: mayor que todos los del documento
  Size grid{16, 16}; // paso de la rejilla del editor
  std::vector<Layer> layers;
  std::vector<Object> objects; // en el orden del documento

  bool operator==(const SceneDocument &) const = default;

  const Object *Find(int id) const; // nullptr si ningún objeto tiene ese ID
  Object *Find(int id);
  const Layer *FindLayer(std::string_view id) const;
  int AllocateId(); // devuelve nextId y lo avanza: un ID no se reutiliza aunque se borre su objeto; 0 si se agotaron

  // Posiciones en objects en orden de dibujo: orden de la capa, orden del objeto y, en empate, posición en el documento.
  std::vector<std::size_t> DrawOrder() const;

  // Errores y avisos de un documento en memoria, como los que hace el editor; vacío si está bien.
  Problems Validate(const std::string &file = {}) const;

  // Bytes deterministas de un documento válido: claves en orden fijo, objetos en orden de documento, números estables y salto final.
  std::string ToText() const;

  static std::string Describe(const Problem &problem); // una línea: "archivo: campo: causa [código]"
  static bool HasErrors(const Problems &problems); // algún problema que no es un aviso
  static bool IsKey(std::string_view key); // capa, marcador, comportamiento o parámetro: letra ASCII y luego letras, dígitos, '_', '-' o '.'
  static bool IsLevelName(std::string_view name); // también nombra su archivo: letra ASCII y luego letras, dígitos, '_' o '-'
  static std::string PathProblem(std::string_view path); // vacío si la ruta es relativa a su carpeta de Content/ y no sale de ella

  // Un salto explícito del formato: recibe el JSON de la versión from y lo deja en la versión from + 1.
  struct Migration {
    int from = 0;
    std::function<bool(nlohmann::json &document, const std::string &file, Problems &problems)> apply;
  };
  static const std::vector<Migration> &Migrations(); // los saltos que conoce el motor: con la versión 1, ninguno

  // Cómo terminó una lectura.
  enum class Status {
    Ok, // documento válido de la versión actual, migrado o no; puede traer avisos
    Invalid, // JSON dañado, un campo incorrecto o una referencia rota: ver los problemas
    FutureVersion, // lo escribió un motor más nuevo: no se interpreta ni se puede reescribir
    Missing, // el archivo no existe
    IoError // el archivo no se pudo leer
  };

  struct ReadResult;

  // Lee un texto: una versión anterior se migra sobre una copia y un documento inválido no devuelve nada.
  static ReadResult Parse(std::string_view text, const std::string &file, const std::vector<Migration> &migrations = Migrations());

  // Lee un archivo sin cambiarlo nunca, tampoco al migrarlo ni ante una versión futura.
  static ReadResult Load(const std::filesystem::path &path, const std::string &file,
                         const std::vector<Migration> &migrations = Migrations());
};

// Resultado de una lectura: el documento solo existe si es válido.
struct SceneDocument::ReadResult {
  Status status = Status::Invalid;
  std::optional<SceneDocument> document; // solo con Status::Ok
  int version = 0; // schemaVersion que traía el texto; 0 si no se pudo leer
  std::vector<std::string> migrations; // saltos aplicados a la copia en memoria, como "0->1"
  Problems problems; // errores y avisos en el orden en que se encontraron

  explicit operator bool() const { return status == Status::Ok; }
};
