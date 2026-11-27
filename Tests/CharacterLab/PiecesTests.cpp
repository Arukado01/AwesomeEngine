// Una plantilla de rig lateral a partir de piezas separadas sobre un lienzo común (5D.5, 04 §19, CH-07). Cada cuadro de cada acción viene en
// una imagen por pieza y otra del cuadro entero. Las piezas se recortan a un atlas, un dibujo por cuadro (04 §18). Los sockets se miden donde
// cada pieza toca a la que la sujeta. La profundidad de cada cuadro sale de qué pieza se ve donde dos se pisan: la que en un cuadro cruza por
// delante o por detrás de otra pasa en él a una capa de cruce, entera o, si las dos se tapan la una a la otra, solo con lo que asoma. El rig
// se arma con las operaciones del panel Rig y se publica como plantilla con la ruta y la huella de cada archivo de origen (R37). Aplicada a
// su definición, el compositor del motor reproduce cada cuadro de origen píxel a píxel, y su espejo.
//
// Sin AE_TEST_PIECES_RECIPE usa un muñeco que dibuja la propia prueba. Con ella, una receta JSON de fuera del repositorio dice dónde están las
// piezas de un paquete y dónde dejar la raíz hecha: ni su arte ni lo que sale de él entran en Git. La receta:
//   {"canvas": [w, h], "root": [x, y], "anchor": "<pieza que sujeta a las demás>", "folder": "<de dónde cuelgan los patrones>",
//    "output": "<carpeta nueva>", "full": "{folder}{action}/{action}{frame}.png", "piece": "{folder}{action}/{piece}/{action}{frame}.png",
//    "pieces": [{"piece": "...", "part": "...", "socket": "...", "holder": "...", "optional": false}], de atrás adelante,
//    "actions": [{"action": "...", "source": "...", "folder": "...", "frames": n, "fps": f, "durations": [ms, ...]}],
//    "clipTemplates": true, "heir": {"definition": "...", "rig": "...", "family": "...", "prefix": "...", "tint": [r, g, b], "actions": ["..."]}}
//
// La biblioteca de clips (5E.5, 04 §19): con "durations", una por cuadro de origen como las da Aseprite, el clip de la acción tiene frecuencia
// uniforme. Su paso es el máximo común divisor de las duraciones, y cada cuadro repite su pose y su dibujo los pasos que dura: la acción dura
// lo mismo. Con "clipTemplates", cada acción queda además como plantilla de clip del catálogo, en una sola versión. Con "heir", un personaje
// nuevo con piezas propias, las de la receta con otro color, hace su rig desde cero con los mismos sockets, deriva esas plantillas y se
// compone cuadro a cuadro como el de origen.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportSheet.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  constexpr int HOME = -2; // la pieza se dibuja en su capa
  constexpr int BOTTOM = -1; // cruza por debajo de todas
  constexpr std::size_t MAX_PIECES = 12;
  constexpr int MAX_SPLITS = 8; // veces que se parte el dibujo de una pieza en un cuadro antes de darlo por imposible
  constexpr std::size_t MAX_CITED = 1024; // archivos de origen que cita una plantilla, como mucho (Character System)

  // Una pieza: la carpeta de sus imágenes, la pieza del catálogo que nace de ella y el socket donde se une.
  struct PieceSpec {
    std::string folder;
    std::string part; // partId, y también su slot, su fragmento y su capa
    std::string socket;
    std::string holder; // carpeta de la pieza que la sujeta; vacío: la que sujeta a las demás
    bool optional = false; // puede faltar en una acción, y su slot no es obligatorio
  };

  struct ActionSpec {
    std::string action; // ID de la acción y de su clip
    std::string source; // el nombre que lleva en los archivos
    std::string folder; // carpeta que la contiene, con su barra; vacío si ninguna
    int frames = 1;
    double fps = 10;
    std::vector<int> durations; // milisegundos de cada cuadro de origen; vacío: todos duran lo mismo, 1 / fps
  };

  // El ritmo de una acción como clip de frecuencia uniforme (04 §19): de qué cuadro de origen sale cada cuadro del clip, y su frecuencia.
  struct Timing {
    double fps = 10;
    std::vector<int> source;
    int total = 0; // milisegundos que dura en su origen; 0 si no los dice
  };

  Timing TimingOf(const ActionSpec &action) {
    Timing timing;
    timing.fps = action.fps;
    int step = 0;
    for (const int duration : action.durations) {
      step = std::gcd(step, duration);
      timing.total += duration;
    }
    for (int f = 0; f < action.frames; ++f) {
      const int holds = step > 0 ? action.durations[static_cast<std::size_t>(f)] / step : 1;
      for (int h = 0; h < holds; ++h) {
        timing.source.push_back(f);
      }
    }
    if (step > 0) {
      timing.fps = std::round(1000000.0 / step) / 1000.0; // tres decimales, como los guarda un clip
    }
    return timing;
  }

  // Un personaje nuevo con piezas propias que deriva las plantillas de clip (5E.5): su definición, su rig, su familia, el prefijo de sus
  // piezas y de sus clips, el color que distingue su arte y las acciones que deriva.
  struct Heir {
    std::string definition;
    std::string rig;
    std::string family;
    std::string prefix;
    Rgba tint{255, 255, 255, 255};
    std::vector<std::string> actions;
  };

  struct Recipe {
    std::string catalogId = "pieces";
    std::string owner = "Pieces";
    std::string definition = "mannequin";
    std::string family = "humanoid.lateral";
    std::string rig = "mannequin.pieces"; // el rig medido en las piezas
    std::string derived = "mannequin.lateral"; // el que usa la definición al final, derivado de la plantilla
    std::string templateId = "humanoid.lateral";
    CharacterPoint canvas;
    CharacterPoint root;
    std::string anchor; // carpeta de la pieza que sujeta a las demás
    fs::path folder; // de donde cuelgan los patrones
    std::string full; // patrón del cuadro entero
    std::string piece; // patrón de la imagen de una pieza
    std::vector<PieceSpec> pieces; // de atrás adelante
    std::vector<ActionSpec> actions;
    bool clipTemplates = false; // cada acción, además, como plantilla de clip del catálogo
    std::optional<Heir> heir;
  };

  struct Built {
    std::string problem; // vacío si se pudo hacer
    int frames = 0; // cuadros compuestos y comparados en la vista dibujada
    int different = 0; // los que no salen iguales que su origen
    int mirrored = 0; // los que no salen iguales que su origen reflejado en la vista espejo
    int crossed = 0; // cuadros en los que alguna pieza cruza de capa
    std::size_t sources = 0; // archivos de origen, cada uno con su huella
    std::size_t listed = 0; // los que cita la plantilla: la lista y, si caben, cada uno
    CharacterPoint atlas; // tamaño de la página
    std::vector<std::string> layers; // las capas del rig, de atrás adelante
    std::shared_ptr<const CharacterCatalog2D> catalog;
    std::string listing; // la lista de archivos de origen que viaja con el catálogo
    std::size_t templates = 0; // plantillas de clip publicadas
    double drift = 0; // lo más que cambia la duración de una acción al pasar a frecuencia uniforme, en milisegundos
    int heirFrames = 0; // cuadros del personaje nuevo compuestos y comparados en la vista dibujada
    int heirDifferent = 0;
    int heirMirrored = 0;
    int sheets = 0; // hojas de contacto del personaje nuevo exportadas
    std::map<std::string, std::vector<std::vector<CharacterPoint>>> sockets; // acción -> cuadro -> socket: la raíz y luego uno por pieza de la receta
  };

  // Lo que se dibuja de una pieza en un cuadro: entera, o lo que queda de ella y, aparte, lo que asoma por delante de otra que la tapa.
  struct Cut {
    std::size_t piece = 0;
    bool rest = true; // el dibujo de la pieza, o lo que queda de él; false: un trozo que asoma
    Bitmap image; // sus píxeles, sobre el lienzo
    int placed = HOME; // dónde se dibuja: HOME, BOTTOM o la pieza sobre la que cruza
  };

  // Lo que se sabe de un cuadro de origen.
  struct Frame {
    std::vector<Bitmap> pieces; // una por pieza de la receta, entera; transparente si no está
    Bitmap whole; // el cuadro entero
    std::vector<Cut> cuts; // lo que se dibuja: primero un corte por pieza, y después los trozos que asoman
  };

  void Replace(std::string &text, const std::string &key, const std::string &value) {
    for (std::size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + value.size())) {
      text.replace(at, key.size(), value);
    }
  }

  std::string Expand(std::string pattern, const ActionSpec &action, const std::string &piece, int frame) {
    char number[16];
    std::snprintf(number, sizeof(number), "%02d", frame + 1);
    Replace(pattern, "{folder}", action.folder);
    Replace(pattern, "{action}", action.source);
    Replace(pattern, "{piece}", piece);
    Replace(pattern, "{frame}", number);
    return pattern;
  }

  // Lee un PNG de origen y anota su ruta, tal como la da la receta, y su huella.
  std::optional<Bitmap> Load(const fs::path &folder, const std::string &file, std::vector<CharacterSource2D> &sources, std::string &problem) {
    const std::optional<std::string> bytes = AeProject::Files::Read(folder / AeProject::Text::PathFromUtf8(file));
    if (!bytes) {
      problem = file + ": does not exist";
      return std::nullopt;
    }
    CharacterSource2D source;
    source.path = file;
    source.sha256 = Sha256Hex(*bytes);
    sources.push_back(std::move(source));
    std::string reason;
    std::optional<Bitmap> image = ReadPngBytes(*bytes, reason);
    if (!image) {
      problem = file + ": " + reason;
    }
    return image;
  }

  std::optional<CellRect> Seen(const Bitmap &image) { return OpaqueBounds(image, CellRect{0, 0, image.Width(), image.Height()}); }

  // Dónde toca una pieza a la que la sujeta: el centro de sus píxeles que son vecinos de un píxel de la otra, o están sobre él.
  std::optional<CharacterPoint> Contact(const Bitmap &piece, const Bitmap &holder) {
    long long sumX = 0;
    long long sumY = 0;
    long long count = 0;
    for (int y = 0; y < piece.Height(); ++y) {
      for (int x = 0; x < piece.Width(); ++x) {
        if (piece.At(x, y).a == 0) {
          continue;
        }
        bool touches = false;
        for (int dy = -1; dy <= 1 && !touches; ++dy) {
          for (int dx = -1; dx <= 1 && !touches; ++dx) {
            touches = holder.At(x + dx, y + dy).a != 0;
          }
        }
        if (touches) {
          sumX += x;
          sumY += y;
          ++count;
        }
      }
    }
    if (count == 0) {
      return std::nullopt;
    }
    return CharacterPoint{static_cast<int>(std::lround(static_cast<double>(sumX) / static_cast<double>(count))),
                          static_cast<int>(std::lround(static_cast<double>(sumY) / static_cast<double>(count)))};
  }

  // Qué dibujo se ve donde dos se pisan con distinto color: over[a][b] cuenta los píxeles del cuadro en los que a tapa a b.
  std::vector<std::vector<int>> Evidence(const std::vector<Bitmap> &images, const Bitmap &whole) {
    std::vector<std::vector<int>> over(images.size(), std::vector<int>(images.size(), 0));
    for (int y = 0; y < whole.Height(); ++y) {
      for (int x = 0; x < whole.Width(); ++x) {
        const Rgba seen = whole.At(x, y);
        if (seen.a == 0) {
          continue;
        }
        for (std::size_t a = 0; a < images.size(); ++a) {
          if (images[a].At(x, y).a == 0 || images[a].At(x, y) != seen) {
            continue;
          }
          for (std::size_t b = 0; b < images.size(); ++b) {
            const Rgba other = images[b].At(x, y);
            if (b != a && other.a != 0 && other != seen) {
              ++over[a][b];
            }
          }
        }
      }
    }
    return over;
  }

  // Dónde se dibuja cada dibujo de un cuadro para que se vea lo mismo que en su origen. Los primeros son las piezas, en el orden de la receta:
  // cada una va en su capa (HOME) o, si en el cuadro cruza por delante o por detrás de otra, justo encima de una pieza que no se mueve (o
  // debajo de todas, BOTTOM). Los demás son trozos de una pieza (parent) que asoman: van siempre encima de otra. Mueve las menos piezas
  // posibles y, si puede, no la que sujeta a las demás; cada dibujo, lo más cerca de su sitio. Vacío si no hay reparto que valga.
  std::optional<std::vector<int>> Arrange(const std::vector<std::vector<int>> &over, const std::vector<std::size_t> &parent, std::size_t pieces, std::size_t anchor) {
    const int count = static_cast<int>(pieces);
    const std::size_t drawn = over.size();
    // De abajo arriba: cada pieza quieta, seguida de lo que cruza justo encima de ella en el orden de la receta.
    const auto holds = [&](const std::vector<int> &placed) {
      std::vector<int> position(drawn, 0);
      int next = 0;
      for (int at = BOTTOM; at < count; ++at) {
        if (at >= 0 && placed[static_cast<std::size_t>(at)] != HOME) {
          continue;
        }
        if (at >= 0) {
          position[static_cast<std::size_t>(at)] = next++;
        }
        for (int piece = 0; piece < count; ++piece) {
          for (std::size_t d = 0; d < drawn; ++d) {
            if (static_cast<int>(parent[d]) == piece && placed[d] == at) {
              position[d] = next++;
            }
          }
        }
      }
      for (std::size_t a = 0; a < drawn; ++a) {
        for (std::size_t b = 0; b < drawn; ++b) {
          // Dos dibujos de la misma pieza no comparten capa: serían el mismo fragmento con dos dibujos en un cuadro.
          if ((over[a][b] > 0 && position[b] > position[a]) || (a != b && parent[a] == parent[b] && placed[a] == placed[b])) {
            return false;
          }
        }
      }
      return true;
    };
    std::vector<int> placed(drawn, HOME);
    for (int size = 0; size <= count; ++size) {
      for (const bool withAnchor : {false, true}) {
        for (unsigned mask = 0; mask < (1u << count); ++mask) {
          if (std::popcount(mask) != size || (((mask >> anchor) & 1u) != 0) != withAnchor) {
            continue;
          }
          std::vector<std::size_t> moved;
          std::vector<int> still{BOTTOM};
          for (int piece = 0; piece < count; ++piece) {
            if (((mask >> piece) & 1u) != 0) {
              moved.push_back(static_cast<std::size_t>(piece));
            } else {
              still.push_back(piece);
            }
          }
          for (std::size_t d = pieces; d < drawn; ++d) {
            moved.push_back(d);
          }
          std::ranges::fill(placed, HOME);
          const std::function<bool(std::size_t)> place = [&](std::size_t index) {
            if (index == moved.size()) {
              return holds(placed);
            }
            const std::size_t d = moved[index];
            const int home = static_cast<int>(parent[d]);
            std::vector<int> candidates = still;
            std::ranges::stable_sort(candidates, [home](int a, int b) { return std::abs(a - home) < std::abs(b - home); });
            for (const int candidate : candidates) {
              if (d >= pieces && candidate == home) {
                continue; // un trozo que asoma no se dibuja sobre su propia pieza
              }
              placed[d] = candidate;
              if (place(index + 1)) {
                return true;
              }
            }
            return false;
          };
          if (place(0)) {
            return placed;
          }
        }
      }
    }
    return std::nullopt;
  }

  // Parte el dibujo que hace imposible el reparto: de dos que se tapan la una a la otra, el que asoma en menos píxeles; si no hay tal par,
  // el que más cerca está de valer entre los que contradicen el orden de la receta. Lo que asoma pasa a un dibujo aparte. False si no hay qué partir.
  bool Split(std::vector<Bitmap> &images, std::vector<std::size_t> &parent, const std::vector<std::vector<int>> &over, const Bitmap &whole) {
    std::optional<std::pair<std::size_t, std::size_t>> chosen;
    for (const bool mutual : {true, false}) {
      for (std::size_t a = 0; a < images.size(); ++a) {
        for (std::size_t b = 0; b < images.size(); ++b) {
          const bool fits = mutual ? over[a][b] > 0 && over[b][a] > 0 : over[a][b] > 0 && parent[a] < parent[b];
          if (a != b && fits && (!chosen || over[a][b] < over[chosen->first][chosen->second])) {
            chosen = std::pair<std::size_t, std::size_t>(a, b);
          }
        }
      }
      if (chosen) {
        break;
      }
    }
    if (!chosen) {
      return false;
    }
    Bitmap front(whole.Width(), whole.Height());
    for (int y = 0; y < whole.Height(); ++y) {
      for (int x = 0; x < whole.Width(); ++x) {
        const Rgba mine = images[chosen->first].At(x, y);
        const Rgba other = images[chosen->second].At(x, y);
        if (mine.a != 0 && other.a != 0 && mine == whole.At(x, y) && other != mine) {
          front.Set(x, y, mine);
          images[chosen->first].Set(x, y, TRANSPARENT_PIXEL);
        }
      }
    }
    parent.push_back(parent[chosen->first]);
    images.push_back(std::move(front));
    return true;
  }
  // La capa en la que se dibuja una pieza: la suya, que se llama como ella, o la de cruce.
  std::string LayerOf(const Recipe &recipe, std::size_t piece, int placed) {
    if (placed == HOME) {
      return recipe.pieces[piece].part;
    }
    return placed == BOTTOM ? recipe.pieces[piece].part + ".under.all" : recipe.pieces[piece].part + ".over." + recipe.pieces[static_cast<std::size_t>(placed)].part;
  }

  // Pinta una región de una página en un lienzo, como la dibuja el motor: sin escalar, reflejada si la vista es el espejo.
  void Blit(Bitmap &canvas, const Bitmap &page, const CharacterDrawFragment &fragment) {
    const int left = static_cast<int>(std::lround(fragment.position.x));
    const int top = static_cast<int>(std::lround(fragment.position.y));
    for (int y = 0; y < fragment.rect.height; ++y) {
      for (int x = 0; x < fragment.rect.width; ++x) {
        const Rgba source = page.At(fragment.rect.left + x, fragment.rect.top + y);
        if (source.a == 0) {
          continue;
        }
        const int column = left + (fragment.flipped ? fragment.rect.width - 1 - x : x);
        canvas.Set(column, top + y, source.a == 255 ? source : Over(canvas.At(column, top + y), source, 100));
      }
    }
  }

  // Los mismos píxeles: el color de uno transparente no cuenta.
  bool SamePixels(const Bitmap &a, const Bitmap &b, bool mirror) {
    if (a.Width() != b.Width() || a.Height() != b.Height()) {
      return false;
    }
    for (int y = 0; y < a.Height(); ++y) {
      for (int x = 0; x < a.Width(); ++x) {
        const Rgba one = a.At(x, y);
        const Rgba other = b.At(mirror ? b.Width() - 1 - x : x, y);
        if (one.a != other.a || (one.a != 0 && one != other)) {
          return false;
        }
      }
    }
    return true;
  }

  // El arte del personaje nuevo: el mismo dibujo con otro color, mitad el suyo y mitad el del tinte.
  Bitmap Tinted(const Bitmap &image, Rgba tint) {
    Bitmap tinted(image.Width(), image.Height());
    for (int y = 0; y < image.Height(); ++y) {
      for (int x = 0; x < image.Width(); ++x) {
        const Rgba pixel = image.At(x, y);
        if (pixel.a != 0) {
          tinted.Set(x, y, Rgba{static_cast<std::uint8_t>((pixel.r + tint.r) / 2), static_cast<std::uint8_t>((pixel.g + tint.g) / 2),
                                static_cast<std::uint8_t>((pixel.b + tint.b) / 2), pixel.a});
        }
      }
    }
    return tinted;
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
    std::vector<AeProject::Problem> problems;
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {}, AeProject::ResolveMode::Plan, problems).projects) {
      games.push_back(project.descriptor);
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "validate: %s\n", AeProject::Format(problem).c_str());
    }
    return games;
  }

  // Una región de la página de las piezas: su rectángulo y su pivote.
  OrderedJson Region(int left, int top, int width, int height, CharacterPoint pivot) {
    OrderedJson region;
    region["page"] = "pieces";
    region["rect"] = OrderedJson::array({left, top, width, height});
    region["pivot"] = OrderedJson::array({pivot.x, pivot.y});
    return region;
  }

  std::string Joined(const std::vector<std::string> &problems) {
    std::string text;
    for (const std::string &problem : problems) {
      text += (text.empty() ? "" : " | ") + problem;
    }
    return text;
  }

  // Hace en root una raíz con un juego cuyo catálogo lleva las piezas de la receta, su rig, la plantilla que sale de él y la definición, que
  // acaba en un rig derivado de la plantilla, y compone cada cuadro con el motor para compararlo con su origen.
  Built Build(const Recipe &recipe, const fs::path &root, const AeProject::Catalog &generator) {
    Built built;
    const std::string version = "1.0.0";
    const std::string folder = "Characters/" + recipe.owner + "/" + version;
    const std::string page = recipe.owner + "/" + version + "/pieces.png";
    const fs::path content = root / "Content";
    const std::size_t count = recipe.pieces.size();
    const auto indexOf = [&](const std::string &name) {
      const auto found = std::ranges::find_if(recipe.pieces, [&](const PieceSpec &piece) { return piece.folder == name; });
      return found == recipe.pieces.end() ? count : static_cast<std::size_t>(found - recipe.pieces.begin());
    };
    const std::size_t anchor = indexOf(recipe.anchor);
    if (anchor == count || count > MAX_PIECES || recipe.actions.empty() || recipe.canvas.x < 1 || recipe.canvas.y < 1) {
      built.problem = "the recipe needs a canvas, actions and its anchor among at most 12 pieces";
      return built;
    }
    // Quién sujeta a cada pieza, y en qué orden se resuelven: cada una después de la que la sujeta.
    std::vector<std::size_t> holder(count, anchor);
    for (std::size_t p = 0; p < count; ++p) {
      if (!recipe.pieces[p].holder.empty() && (holder[p] = indexOf(recipe.pieces[p].holder)) == count) {
        built.problem = "the piece '" + recipe.pieces[p].folder + "' is held by '" + recipe.pieces[p].holder + "', which is not a piece of the recipe";
        return built;
      }
    }
    std::vector<std::size_t> sequence{anchor};
    for (std::size_t pass = 0; pass < count; ++pass) {
      for (std::size_t p = 0; p < count; ++p) {
        if (std::ranges::find(sequence, p) == sequence.end() && std::ranges::find(sequence, holder[p]) != sequence.end()) {
          sequence.push_back(p);
        }
      }
    }
    if (sequence.size() != count) {
      built.problem = "the pieces hold each other in a cycle";
      return built;
    }
    // El ritmo de cada acción: sin duraciones, un cuadro del clip por cuadro de origen.
    std::map<std::string, Timing> timings;
    for (const ActionSpec &action : recipe.actions) {
      if (!action.durations.empty() && (action.durations.size() != static_cast<std::size_t>(action.frames) || std::ranges::any_of(action.durations, [](int ms) { return ms < 1; }))) {
        built.problem = "the action '" + action.action + "' needs one duration above 0 for each of its frames";
        return built;
      }
      timings[action.action] = TimingOf(action);
      const Timing &timing = timings[action.action];
      if (timing.total > 0) {
        built.drift = std::max(built.drift, std::abs(static_cast<double>(timing.source.size()) * 1000.0 / timing.fps - timing.total));
      }
    }

    // 1. Las imágenes: cada pieza de cada cuadro, y el cuadro entero. Cada archivo queda anotado con su huella. Una pieza opcional puede
    // faltar en una acción: no se dibuja en ella.
    std::vector<CharacterSource2D> sources;
    std::map<std::string, std::vector<Frame>> frames; // acción -> cuadros
    for (const ActionSpec &action : recipe.actions) {
      for (int f = 0; f < action.frames; ++f) {
        Frame frame;
        for (const PieceSpec &piece : recipe.pieces) {
          const std::string file = Expand(recipe.piece, action, piece.folder, f);
          if (piece.optional && !fs::exists(recipe.folder / AeProject::Text::PathFromUtf8(file))) {
            frame.pieces.emplace_back(recipe.canvas.x, recipe.canvas.y);
            continue;
          }
          std::optional<Bitmap> image = Load(recipe.folder, file, sources, built.problem);
          if (!image || image->Width() != recipe.canvas.x || image->Height() != recipe.canvas.y) {
            built.problem = built.problem.empty() ? file + ": is not the size of the canvas" : built.problem;
            return built;
          }
          frame.pieces.push_back(std::move(*image));
        }
        const std::string file = Expand(recipe.full, action, "", f);
        std::optional<Bitmap> whole = Load(recipe.folder, file, sources, built.problem);
        if (!whole || whole->Width() != recipe.canvas.x || whole->Height() != recipe.canvas.y) {
          built.problem = built.problem.empty() ? file + ": is not the size of the canvas" : built.problem;
          return built;
        }
        frame.whole = std::move(*whole);
        frames[action.action].push_back(std::move(frame));
      }
    }
    built.sources = sources.size();

    // 2. La profundidad de cada cuadro. Las capas de cruce que hagan falta van justo encima de la pieza sobre la que cruzan. Si dos piezas
    // se tapan la una a la otra, lo que asoma de una se dibuja aparte, en su capa de cruce.
    std::set<std::pair<int, int>> crossings; // pieza sobre la que cruza (o BOTTOM) y pieza que cruza
    for (const ActionSpec &action : recipe.actions) {
      for (std::size_t f = 0; f < frames[action.action].size(); ++f) {
        Frame &frame = frames[action.action][f];
        std::vector<Bitmap> images = frame.pieces;
        std::vector<std::size_t> parent(count);
        for (std::size_t p = 0; p < count; ++p) {
          parent[p] = p;
        }
        std::optional<std::vector<int>> placed;
        for (int round = 0; round <= MAX_SPLITS && !placed; ++round) {
          const std::vector<std::vector<int>> over = Evidence(images, frame.whole);
          placed = Arrange(over, parent, count, anchor);
          if (!placed && !Split(images, parent, over, frame.whole)) {
            break;
          }
        }
        if (!placed) {
          built.problem = "in action '" + action.action + "', frame " + std::to_string(f) + ", the pieces hide each other in a way that layers cannot draw";
          return built;
        }
        bool crossed = false;
        for (std::size_t d = 0; d < images.size(); ++d) {
          Cut cut;
          cut.piece = parent[d];
          cut.rest = d < count;
          cut.image = std::move(images[d]);
          cut.placed = (*placed)[d];
          if (cut.placed != HOME) {
            crossings.emplace(cut.placed, static_cast<int>(cut.piece));
            crossed = true;
          }
          frame.cuts.push_back(std::move(cut));
        }
        built.crossed += crossed ? 1 : 0;
      }
    }
    for (int at = BOTTOM; at < static_cast<int>(count); ++at) {
      if (at >= 0) {
        built.layers.push_back(recipe.pieces[static_cast<std::size_t>(at)].part);
      }
      for (const auto &[under, piece] : crossings) {
        if (under == at) {
          built.layers.push_back(LayerOf(recipe, static_cast<std::size_t>(piece), under));
        }
      }
    }
    // 3. Los sockets de cada cuadro. El de la pieza que sujeta a las demás, en el centro de su base; el de cada una de las otras, donde toca
    // a la que la sujeta. Si en un cuadro no la toca, conserva la distancia del cuadro más cercano en que sí; si no se ve, se queda en el
    // socket de la que la sujeta.
    for (const ActionSpec &action : recipe.actions) {
      const std::vector<Frame> &list = frames[action.action];
      std::vector<std::vector<CharacterPoint>> placed(list.size(), std::vector<CharacterPoint>(count + 1, recipe.root));
      for (const std::size_t p : sequence) {
        std::vector<std::optional<CharacterPoint>> contact(list.size());
        for (std::size_t f = 0; f < list.size() && p != anchor; ++f) {
          contact[f] = Contact(list[f].pieces[p], list[f].pieces[holder[p]]);
        }
        for (std::size_t f = 0; f < list.size(); ++f) {
          const std::optional<CellRect> seen = Seen(list[f].pieces[p]);
          if (p == anchor) {
            placed[f][p + 1] = seen ? CharacterPoint{seen->x + seen->width / 2, seen->y + seen->height - 1} : recipe.root;
            continue;
          }
          const CharacterPoint held = placed[f][holder[p] + 1];
          if (!seen) {
            placed[f][p + 1] = held;
            continue;
          }
          if (contact[f]) {
            placed[f][p + 1] = *contact[f];
            continue;
          }
          // El cuadro más cercano en que la toca: primero hacia atrás.
          std::optional<std::size_t> near;
          for (std::size_t g = f; g > 0 && !near; --g) {
            if (contact[g - 1]) {
              near = g - 1;
            }
          }
          for (std::size_t g = f + 1; g < list.size() && !near; ++g) {
            if (contact[g]) {
              near = g;
            }
          }
          if (near) {
            const CharacterPoint other = placed[*near][holder[p] + 1];
            placed[f][p + 1] = CharacterPoint{held.x + contact[*near]->x - other.x, held.y + contact[*near]->y - other.y};
          } else {
            placed[f][p + 1] = CharacterPoint{seen->x + seen->width / 2, seen->y + seen->height / 2};
          }
        }
      }
      built.sockets[action.action] = std::move(placed);
    }

    // 4. El atlas: cada dibujo de cada cuadro recortado a lo que se ve, en filas. El primer píxel queda transparente: lo usa lo que no se ve.
    constexpr int ATLAS_WIDTH = 1024;
    struct Placed {
      CellRect from; // en el lienzo
      int x = 0; // en el atlas
      int y = 0;
    };
    // El dibujo de una pieza en un cuadro se llama como ella, su acción y su cuadro; un trozo que asoma añade sobre qué pieza.
    const auto regionId = [&](const Cut &cut, const ActionSpec &action, std::size_t frame) {
      const std::string base = recipe.pieces[cut.piece].part + "." + action.action + ".e." + std::to_string(frame);
      return cut.rest ? base : base + LayerOf(recipe, cut.piece, cut.placed).substr(recipe.pieces[cut.piece].part.size());
    };
    std::map<std::string, Placed> regions; // regionId -> su recorte
    int cursorX = 2;
    int cursorY = 0;
    int shelf = 1;
    for (const ActionSpec &action : recipe.actions) {
      for (std::size_t f = 0; f < frames[action.action].size(); ++f) {
        for (const Cut &cut : frames[action.action][f].cuts) {
          const std::optional<CellRect> seen = Seen(cut.image);
          if (!seen) {
            continue;
          }
          if (cursorX + seen->width > ATLAS_WIDTH) {
            cursorX = 0;
            cursorY += shelf + 1;
            shelf = 1;
          }
          Placed placed;
          placed.from = *seen;
          placed.x = cursorX;
          placed.y = cursorY;
          regions[regionId(cut, action, f)] = placed;
          cursorX += seen->width + 1;
          shelf = std::max(shelf, seen->height);
        }
      }
    }
    Bitmap atlas(ATLAS_WIDTH, cursorY + shelf + 1);
    built.atlas = CharacterPoint{atlas.Width(), atlas.Height()};
    for (const ActionSpec &action : recipe.actions) {
      for (std::size_t f = 0; f < frames[action.action].size(); ++f) {
        for (const Cut &cut : frames[action.action][f].cuts) {
          const auto found = regions.find(regionId(cut, action, f));
          if (found == regions.end()) {
            continue;
          }
          for (int y = 0; y < found->second.from.height; ++y) {
            for (int x = 0; x < found->second.from.width; ++x) {
              atlas.Set(found->second.x + x, found->second.y + y, cut.image.At(found->second.from.x + x, found->second.from.y + y));
            }
          }
        }
      }
    }
    const std::string png = PngBytes(atlas).value_or("");
    if (png.empty()) {
      built.problem = "the atlas could not be encoded as PNG";
      return built;
    }
    // 5. El rig, con las operaciones del panel: la raíz en los pies, el socket de la pieza que sujeta a las demás y de él los de las otras;
    // las capas de atrás adelante; cada acción con su vista E dibujada cuadro a cuadro, W por espejo y N y S con la misma vista de lado.
    std::string problem;
    std::optional<RigDocument> made = RigDocument::Create(recipe.rig, recipe.canvas, recipe.root, 4, "side-scroller", problem);
    if (!made) {
      built.problem = "the rig could not be created: " + problem;
      return built;
    }
    RigDocument &document = *made;
    bool done = true;
    for (const std::size_t p : sequence) {
      done = done && document.AddSocket(recipe.pieces[p].socket, p == anchor ? std::string("root") : recipe.pieces[holder[p]].socket, problem);
    }
    for (const std::string &layer : built.layers) {
      done = done && document.AddLayer(layer, problem);
    }
    for (const ActionSpec &action : recipe.actions) {
      const std::vector<int> &source = timings[action.action].source;
      done = done && document.AddAction(action.action, action.action, problem) &&
             document.AuthorView(action.action, CharacterView::E, static_cast<int>(source.size()), std::nullopt, problem);
      document.Begin("pose");
      for (std::size_t f = 0; done && f < source.size(); ++f) {
        for (std::size_t p = 0; p < count; ++p) {
          (void)document.MoveSocket(action.action, CharacterView::E, f, recipe.pieces[p].socket, built.sockets[action.action][static_cast<std::size_t>(source[f])][p + 1], false);
        }
      }
      document.End();
    }
    done = done && document.SetFallback(CharacterView::W, CharacterView::E, true, problem) && document.SetFallback(CharacterView::N, CharacterView::E, false, problem) &&
           document.SetFallback(CharacterView::S, CharacterView::E, false, problem);
    if (!done) {
      built.problem = "the rig could not be built: " + problem;
      return built;
    }
    for (const ActionSpec &action : recipe.actions) {
      const RigFrames *posed = document.Rig().Pose(action.action, CharacterView::E);
      const std::vector<int> &source = timings[action.action].source;
      for (std::size_t f = 0; f < source.size(); ++f) {
        for (std::size_t p = 0; p < count; ++p) {
          const std::optional<std::size_t> index = document.Rig().SocketIndex(recipe.pieces[p].socket);
          if (posed == nullptr || !index || (*posed)[f][*index] != built.sockets[action.action][static_cast<std::size_t>(source[f])][p + 1]) {
            built.problem = "the socket '" + recipe.pieces[p].socket + "' is not where it was measured in '" + action.action + "', frame " + std::to_string(f);
            return built;
          }
        }
      }
    }

    // 6. El catálogo de partida: los clips, el rig, una pieza por cada pieza de la receta con un dibujo por cuadro y un fragmento por capa
    // en la que se dibuja, la definición, y la lista de los archivos de origen, que viaja con cada versión.
    if (RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Taller", "--profile", "minimal@1", "--enable", "character-2d"}) != 0) {
      built.problem = "ae-project could not create the root";
      return built;
    }
    const auto characters = [&](const std::string &file) { return content / AeProject::Text::PathFromUtf8(folder + "/" + file); };
    RootFixture::Write(content / "Textures" / AeProject::Text::PathFromUtf8(page), png);
    OrderedJson manifest;
    manifest["schemaVersion"] = 1;
    manifest["catalogId"] = recipe.catalogId;
    manifest["catalogVersion"] = version;
    manifest["shared"] = false;
    manifest["imports"] = OrderedJson::array();
    manifest["definitions"] = OrderedJson::array({"definitions/" + recipe.definition + ".json"});
    manifest["parts"] = OrderedJson::array();
    manifest["rigs2d"] = OrderedJson::array({"rigs/" + recipe.rig + ".json"});
    manifest["clips2d"] = OrderedJson::array();
    RootFixture::Write(characters("rigs/" + recipe.rig + ".json"), RigBytes(document.Rig()));
    // Las piezas del personaje nuevo, si lo hay: el mismo atlas con su color, en otra página.
    const Bitmap heirAtlas = recipe.heir ? Tinted(atlas, recipe.heir->tint) : Bitmap();
    const std::string heirPng = recipe.heir ? PngBytes(heirAtlas).value_or("") : std::string();
    if (recipe.heir && heirPng.empty()) {
      built.problem = "the atlas of the new character could not be encoded as PNG";
      return built;
    }
    std::vector<SlotChange> heirSlots;
    OrderedJson slots = OrderedJson::array();
    for (std::size_t p = 0; p < count; ++p) {
      const PieceSpec &piece = recipe.pieces[p];
      const std::string blank = piece.part + ".blank";
      OrderedJson regionsJson = OrderedJson::object();
      regionsJson[blank] = Region(0, 0, 1, 1, CharacterPoint{0, 0});
      // Las capas en las que se dibuja alguna vez: la suya y las de cruce.
      std::vector<int> places{HOME};
      for (const auto &[under, crossing] : crossings) {
        if (crossing == static_cast<int>(p)) {
          places.push_back(under);
        }
      }
      OrderedJson fragments = OrderedJson::array();
      for (const int place : places) {
        OrderedJson poses = OrderedJson::object();
        for (const ActionSpec &action : recipe.actions) {
          OrderedJson list = OrderedJson::array();
          for (const int held : timings[action.action].source) {
            // Lo que esta pieza dibuja en esta capa en este cuadro, si dibuja algo. Un cuadro sostenido repite el dibujo de su origen.
            const std::size_t f = static_cast<std::size_t>(held);
            const std::vector<Cut> &cuts = frames[action.action][f].cuts;
            const auto cut = std::ranges::find_if(cuts, [&](const Cut &candidate) { return candidate.piece == p && candidate.placed == place; });
            const std::string id = cut == cuts.end() ? std::string() : regionId(*cut, action, f);
            const auto found = regions.find(id);
            if (found == regions.end()) {
              list.push_back(blank);
              continue;
            }
            // El pivote, donde está su socket: así el fragmento cae en el mismo sitio del lienzo que en su imagen de origen.
            const CharacterPoint socket = built.sockets[action.action][f][p + 1];
            regionsJson[id] = Region(found->second.x, found->second.y, found->second.from.width, found->second.from.height,
                                     CharacterPoint{socket.x - found->second.from.x, socket.y - found->second.from.y});
            list.push_back(id);
          }
          poses[action.action]["E"] = std::move(list);
        }
        OrderedJson fragment;
        fragment["fragmentId"] = LayerOf(recipe, p, place);
        fragment["layer"] = LayerOf(recipe, p, place);
        fragment["socket"] = piece.socket;
        fragment["poses"] = std::move(poses);
        fragments.push_back(std::move(fragment));
      }
      OrderedJson art;
      art["mirror"] = true;
      art["hides"] = OrderedJson::array();
      art["regions"] = std::move(regionsJson);
      art["fragments"] = std::move(fragments);
      OrderedJson part;
      part["partId"] = piece.part;
      part["slot"] = piece.part;
      part["families"] = OrderedJson::array({recipe.family});
      part["variants"] = OrderedJson::array({"standard"});
      part["channels"] = OrderedJson::array();
      part["visibilityEditable"] = false;
      part["representations"]["2d"] = std::move(art);
      RootFixture::Write(characters("parts/" + piece.part + ".json"), part.dump(2) + "\n");
      manifest["parts"].push_back("parts/" + piece.part + ".json");
      if (recipe.heir) {
        // La pieza propia del personaje nuevo: los mismos recortes en su página, con su color, y solo las acciones que deriva.
        OrderedJson own = part;
        const std::string id = recipe.heir->prefix + piece.part;
        own["partId"] = id;
        own["families"] = OrderedJson::array({recipe.heir->family});
        for (auto &region : own["representations"]["2d"]["regions"].items()) {
          region.value()["page"] = "heir";
        }
        for (OrderedJson &fragment : own["representations"]["2d"]["fragments"]) {
          OrderedJson kept = OrderedJson::object();
          for (const std::string &action : recipe.heir->actions) {
            if (fragment["poses"].contains(action)) {
              kept[action] = fragment["poses"][action];
            }
          }
          fragment["poses"] = std::move(kept);
        }
        RootFixture::Write(characters("parts/" + id + ".json"), own.dump(2) + "\n");
        manifest["parts"].push_back("parts/" + id + ".json");
        SlotChange accepted;
        accepted.slot = piece.part;
        accepted.accepts = {id};
        accepted.required = !piece.optional;
        accepted.fallback = piece.optional ? std::string() : id;
        heirSlots.push_back(std::move(accepted));
      }
      OrderedJson slot;
      slot["slot"] = piece.part;
      slot["required"] = !piece.optional;
      if (!piece.optional) {
        slot["fallback"] = piece.part;
      }
      slot["accepts"] = OrderedJson::array({piece.part});
      slots.push_back(std::move(slot));
    }
    for (const ActionSpec &action : recipe.actions) {
      OrderedJson clip;
      clip["clipId"] = action.action;
      clip["frames"] = timings[action.action].source.size();
      clip["fps"] = timings[action.action].fps;
      clip["mode"] = "loop";
      clip["mirror"] = true;
      clip["entryMarks"] = OrderedJson::array();
      clip["marks"] = OrderedJson::array();
      RootFixture::Write(characters("clips/" + action.action + ".json"), clip.dump(2) + "\n");
      manifest["clips2d"].push_back("clips/" + action.action + ".json");
    }
    OrderedJson definition;
    definition["definitionId"] = recipe.definition;
    definition["familyId"] = recipe.family;
    definition["slots"] = std::move(slots);
    definition["representations"]["2d"] = recipe.rig;
    RootFixture::Write(characters("definitions/" + recipe.definition + ".json"), definition.dump(2) + "\n");
    OrderedJson pageJson;
    pageJson["pageId"] = "pieces";
    pageJson["texture"] = page;
    pageJson["width"] = atlas.Width();
    pageJson["height"] = atlas.Height();
    pageJson["sha256"] = Sha256Hex(png);
    manifest["pages"] = OrderedJson::array({std::move(pageJson)});
    if (recipe.heir) {
      const std::string heirPage = recipe.owner + "/" + version + "/heir.png";
      RootFixture::Write(content / "Textures" / AeProject::Text::PathFromUtf8(heirPage), heirPng);
      OrderedJson heirJson;
      heirJson["pageId"] = "heir";
      heirJson["texture"] = heirPage;
      heirJson["width"] = heirAtlas.Width();
      heirJson["height"] = heirAtlas.Height();
      heirJson["sha256"] = Sha256Hex(heirPng);
      manifest["pages"].push_back(std::move(heirJson));
    }
    manifest["migrations"] = OrderedJson::array();
    RootFixture::Write(characters("catalog.json"), manifest.dump(2) + "\n");
    for (const CharacterSource2D &source : sources) {
      built.listing += source.sha256 + "  " + source.path + "\n";
    }
    const std::string listName = "sources/" + recipe.templateId + ".sha256";
    RootFixture::Write(characters(listName), built.listing);
    const AeProject::CharacterCatalogRef reference{recipe.catalogId, version, folder + "/catalog.json"};
    const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Taller"));
    RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), reference));

    // 7. La plantilla sale del rig publicado, con sus archivos de origen: la lista, y cada uno si caben en lo que cita un catálogo. Después
    // la definición pasa a un rig derivado de ella, que es como la usará un personaje nuevo.
    Workbench bench;
    int revision = 1;
    bench.Sync(root, Games(generator, root), revision);
    if (!bench.Select("Taller") || !bench.Catalog().catalog) {
      built.problem = "the catalog made from the pieces does not validate: " + Joined(bench.Catalog().problems);
      return built;
    }
    if (!bench.EditRig(recipe.rig, problem) || bench.Rig() == nullptr) {
      built.problem = "the rig could not be opened: " + problem;
      return built;
    }
    std::vector<CharacterSource2D> cited;
    CharacterSource2D list;
    list.path = listName;
    list.sha256 = Sha256Hex(built.listing);
    cited.push_back(list);
    if (sources.size() + 1 <= MAX_CITED) {
      cited.insert(cited.end(), sources.begin(), sources.end());
    }
    built.listed = cited.size();
    std::vector<std::string> problems;
    std::optional<PublishPlan> plan = bench.PlanTemplatePublish(recipe.templateId, problems, cited);
    if (!plan || !bench.PublishTemplate(generator, *plan).ok) {
      built.problem = "the rig template could not be published: " + Joined(problems);
      return built;
    }
    bench.Sync(root, Games(generator, root), ++revision);
    problems.clear();
    plan = bench.PlanTemplateApply(recipe.templateId, recipe.definition, recipe.derived, problems);
    if (!plan || !bench.PublishTemplate(generator, *plan).ok) {
      built.problem = "the rig template could not be applied to the definition: " + Joined(problems);
      return built;
    }
    bench.Sync(root, Games(generator, root), ++revision);
    built.catalog = bench.Catalog().catalog;
    const CharacterRig2D *rig = built.catalog ? built.catalog->RigOf(recipe.definition) : nullptr;
    if (rig == nullptr || rig->id != recipe.derived || rig->templateId != recipe.templateId) {
      built.problem = "the definition does not use a rig derived from the template";
      return built;
    }

    // 8. El compositor del motor, cuadro a cuadro, con todas las piezas puestas: la vista E reproduce el cuadro de origen y la W, su reflejo.
    // El espejo refleja sobre el lienzo: con los pies donde cae la raíz reflejada, el lienzo queda en su sitio.
    AnimationManager animations;
    CharacterSprite2D actor(built.catalog, recipe.definition, animations, 1);
    CharacterAppearance appearance = actor.Appearance();
    for (const PieceSpec &piece : recipe.pieces) {
      if (piece.optional) {
        CharacterSelection selection;
        selection.part = piece.part;
        selection.variant = "standard";
        appearance.slots[piece.part] = selection;
      }
    }
    CharacterProblems applying;
    if (!actor.Valid() || !actor.ApplyAppearance(appearance, applying)) {
      built.problem = "the actor cannot wear every piece";
      return built;
    }
    for (const ActionSpec &action : recipe.actions) {
      for (const CharacterView view : {CharacterView::E, CharacterView::W}) {
        if (!actor.SetAction(action.action)) {
          built.problem = "the actor cannot play '" + action.action + "'";
          return built;
        }
        actor.SetView(view);
        actor.SetFeet(sf::Vector2f(static_cast<float>(view == CharacterView::W ? recipe.canvas.x - recipe.root.x : recipe.root.x), static_cast<float>(recipe.root.y)));
        const Timing &timing = timings[action.action];
        for (int f = 0; f < static_cast<int>(timing.source.size()); ++f) {
          (void)actor.Restart();
          animations.AdvanceGroup(1, (static_cast<float>(f) + 0.5f) / static_cast<float>(timing.fps));
          (void)actor.TakeMarks();
          Bitmap canvas(recipe.canvas.x, recipe.canvas.y);
          for (const CharacterDrawFragment &fragment : actor.Fragments()) {
            Blit(canvas, atlas, fragment);
          }
          const bool same = actor.Frame() == f &&
                            SamePixels(canvas, frames[action.action][static_cast<std::size_t>(timing.source[static_cast<std::size_t>(f)])].whole, view == CharacterView::W);
          if (view == CharacterView::E) {
            ++built.frames;
            built.different += same ? 0 : 1;
          } else {
            built.mirrored += same ? 0 : 1;
          }
          if (!same && built.different + built.mirrored <= 5) {
            std::fprintf(stderr, "differs in %s: action '%s', view %s, frame %d\n", AeProject::Text::PathToUtf8(root.filename()).c_str(), action.action.c_str(),
                         std::string(CharacterViewName(view)).c_str(), f);
          }
        }
      }
    }
    if (!recipe.clipTemplates) {
      return built;
    }

    // 9. La biblioteca de clips (5E.5, 04 §19): cada acción del rig, como plantilla de clip del catálogo, todas en una versión. Cada una cita
    // la lista de archivos de origen (R37) y lleva los cuadros y la frecuencia de su clip.
    if (!bench.EditRig(recipe.derived, problem) || bench.Rig() == nullptr) {
      built.problem = "the derived rig could not be opened: " + problem;
      return built;
    }
    std::vector<ClipTemplateRequest> requests;
    for (const ActionSpec &action : recipe.actions) {
      ClipTemplateRequest request;
      request.action = action.action;
      request.templateId = action.action;
      requests.push_back(std::move(request));
    }
    std::vector<CharacterSource2D> listed;
    listed.push_back(list);
    problems.clear();
    plan = bench.PlanClipTemplatesPublish(requests, problems, listed);
    if (!plan || !bench.PublishTemplate(generator, *plan).ok) {
      built.problem = "the clip templates could not be published: " + Joined(problems);
      return built;
    }
    bench.Sync(root, Games(generator, root), ++revision);
    built.catalog = bench.Catalog().catalog;
    if (!built.catalog) {
      built.problem = "the catalog with the clip templates does not validate: " + Joined(bench.Catalog().problems);
      return built;
    }
    built.templates = built.catalog->ClipTemplates().size();
    for (const ActionSpec &action : recipe.actions) {
      const Timing &timing = timings[action.action];
      const CharacterClipTemplate2D *saved = built.catalog->FindClipTemplate(action.action);
      const CharacterRig2D *posed = built.catalog->FindRig(recipe.derived);
      const CharacterPoseFrames2D *frames2d = posed != nullptr ? posed->Pose(action.action, CharacterView::E) : nullptr;
      if (saved == nullptr || frames2d == nullptr || saved->clip.frames != static_cast<int>(timing.source.size()) ||
          std::abs(static_cast<double>(saved->clip.fps) - timing.fps) > 0.0005 || saved->sockets.size() != count + 1 ||
          saved->poses[static_cast<std::size_t>(CharacterView::E)] != *frames2d || saved->sources.size() != 1 || saved->sources[0].sha256 != list.sha256) {
        built.problem = "the clip template '" + action.action + "' does not carry the frames, the rhythm and the poses of its action";
        return built;
      }
    }
    if (!recipe.heir) {
      return built;
    }

    // 10. Un personaje nuevo con piezas propias: su rig, hecho desde cero con los mismos sockets y las mismas capas, deriva las plantillas
    // de las acciones que quiere, cada una con su clip, y su definición admite sus piezas.
    const Heir &heir = *recipe.heir;
    if (!bench.CreateRig(heir.rig, recipe.canvas, recipe.root, 4, "side-scroller", problem) || bench.Rig() == nullptr) {
      built.problem = "the rig of the new character could not be created: " + problem;
      return built;
    }
    RigDocument &own = *bench.Rig();
    done = true;
    for (const std::size_t p : sequence) {
      done = done && own.AddSocket(recipe.pieces[p].socket, p == anchor ? std::string("root") : recipe.pieces[holder[p]].socket, problem);
    }
    for (const std::string &layer : built.layers) {
      done = done && own.AddLayer(layer, problem);
    }
    for (const std::string &action : heir.actions) {
      done = done && bench.DeriveClip(action, action, heir.prefix + action, problem);
    }
    done = done && own.SetFallback(CharacterView::W, CharacterView::E, true, problem) && own.SetFallback(CharacterView::N, CharacterView::E, false, problem) &&
           own.SetFallback(CharacterView::S, CharacterView::E, false, problem);
    if (!done || !bench.CheckRig()) {
      built.problem = "the rig of the new character could not derive the clip templates: " + problem + Joined(bench.RigChecked().problems);
      return built;
    }
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    if (!plan || !bench.PublishRig(generator, *plan).ok) {
      built.problem = "the rig of the new character could not be published: " + Joined(problems);
      return built;
    }
    bench.Sync(root, Games(generator, root), ++revision);
    problems.clear();
    plan = bench.PlanDefinitionCreate(heir.definition, heir.family, heir.rig, heirSlots, problems);
    if (!plan || !bench.PublishTemplate(generator, *plan).ok) {
      built.problem = "the definition of the new character could not be published: " + Joined(problems);
      return built;
    }
    bench.Sync(root, Games(generator, root), ++revision);
    built.catalog = bench.Catalog().catalog;
    const CharacterRig2D *heirRig = built.catalog ? built.catalog->RigOf(heir.definition) : nullptr;
    if (heirRig == nullptr || heirRig->id != heir.rig) {
      built.problem = "the new character does not use its rig: " + Joined(bench.Catalog().problems);
      return built;
    }
    for (const std::string &action : heir.actions) {
      const CharacterClip2D *clip = built.catalog->ClipOf(*heirRig, action);
      if (clip == nullptr || clip->id != heir.prefix + action || clip->templateId != action || clip->frames != static_cast<int>(timings[action].source.size())) {
        built.problem = "the action '" + action + "' of the new character does not play a clip derived from its template";
        return built;
      }
    }

    // 11. El compositor del motor con el personaje nuevo: cada cuadro de lo que deriva sale como el de origen con su color, y su espejo. Y
    // su revisión visual: la hoja de contacto de cada acción.
    CharacterSprite2D heirActor(built.catalog, heir.definition, animations, 2);
    CharacterAppearance heirAppearance = heirActor.Appearance();
    for (const PieceSpec &piece : recipe.pieces) {
      if (piece.optional) {
        CharacterSelection selection;
        selection.part = heir.prefix + piece.part;
        selection.variant = "standard";
        heirAppearance.slots[piece.part] = selection;
      }
    }
    if (!heirActor.Valid() || !heirActor.ApplyAppearance(heirAppearance, applying)) {
      built.problem = "the new character cannot wear every piece";
      return built;
    }
    for (const std::string &action : heir.actions) {
      const Timing &timing = timings[action];
      for (const CharacterView view : {CharacterView::E, CharacterView::W}) {
        if (!heirActor.SetAction(action)) {
          built.problem = "the new character cannot play '" + action + "'";
          return built;
        }
        heirActor.SetView(view);
        heirActor.SetFeet(sf::Vector2f(static_cast<float>(view == CharacterView::W ? recipe.canvas.x - recipe.root.x : recipe.root.x), static_cast<float>(recipe.root.y)));
        for (int f = 0; f < static_cast<int>(timing.source.size()); ++f) {
          (void)heirActor.Restart();
          animations.AdvanceGroup(2, (static_cast<float>(f) + 0.5f) / static_cast<float>(timing.fps));
          (void)heirActor.TakeMarks();
          Bitmap canvas(recipe.canvas.x, recipe.canvas.y);
          for (const CharacterDrawFragment &fragment : heirActor.Fragments()) {
            Blit(canvas, heirAtlas, fragment);
          }
          const Bitmap expected = Tinted(frames[action][static_cast<std::size_t>(timing.source[static_cast<std::size_t>(f)])].whole, heir.tint);
          const bool same = heirActor.Frame() == f && SamePixels(canvas, expected, view == CharacterView::W);
          if (view == CharacterView::E) {
            ++built.heirFrames;
            built.heirDifferent += same ? 0 : 1;
          } else {
            built.heirMirrored += same ? 0 : 1;
          }
        }
      }
      if (bench.ExportContactSheet(heir.definition, action, CharacterView::E, 4, problem)) {
        ++built.sheets;
      }
    }
    return built;
  }

  // El muñeco de la prueba, sobre un lienzo de 24 x 20 con los pies en (11, 20): un cuerpo que sujeta una cabeza y dos brazos, y un sombrero
  // que sujeta la cabeza y solo lleva al andar. El brazo de detrás asoma por la izquierda del cuerpo y el de delante lo pisa. Al andar, el de
  // detrás no se ve en el cuadro 1, y el de delante pasa por detrás del cuerpo en el cuadro 2.
  enum class Flaw { None, StrayPixel, MutualHide };

  void Rect(Bitmap &image, int x0, int y0, int x1, int y1, Rgba color) {
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        image.Set(x, y, color);
      }
    }
  }

  Recipe DrawDoll(const fs::path &folder, Flaw flaw) {
    const Rgba bodyColor{40, 90, 160, 255};
    Recipe recipe;
    recipe.canvas = CharacterPoint{24, 20};
    recipe.root = CharacterPoint{11, 20};
    recipe.anchor = "Body";
    recipe.folder = folder;
    recipe.full = "whole/{folder}{action}/{action}{frame}.png";
    recipe.piece = "parts/{folder}{action}/{piece}/{action}{frame}.png";
    const auto piece = [&recipe](const char *name, const char *part, const char *socket, const char *holder, bool optional) {
      PieceSpec spec;
      spec.folder = name;
      spec.part = part;
      spec.socket = socket;
      spec.holder = holder;
      spec.optional = optional;
      recipe.pieces.push_back(std::move(spec));
    };
    piece("ArmBack", "arm.back", "shoulder.back", "", false);
    piece("Body", "body", "waist", "", false);
    piece("Head", "head", "neck", "", false);
    piece("ArmFront", "arm.front", "shoulder.front", "", false);
    piece("Hat", "hat", "crown", "Head", true);
    ActionSpec idle;
    idle.action = "idle";
    idle.source = "Idle";
    idle.frames = 2;
    idle.fps = 2;
    ActionSpec walk;
    walk.action = "walk";
    walk.source = "Walk";
    walk.folder = "Moves/";
    walk.frames = 3;
    walk.fps = 6;
    recipe.actions = {idle, walk};
    for (const ActionSpec &action : recipe.actions) {
      const bool walking = action.action == "walk";
      for (int frame = 0; frame < action.frames; ++frame) {
        const int bob = walking ? 0 : frame; // en reposo, el cuerpo baja un píxel en el segundo cuadro
        const int swing = walking ? frame - 1 : 0; // al andar, los brazos van de atrás adelante
        std::vector<Bitmap> pieces(5, Bitmap(24, 20));
        if (!(walking && frame == 1)) {
          Rect(pieces[0], 7 - swing, 8 + bob, 9 - swing, 13 + bob, Rgba{90, 60, 40, 255});
        }
        Rect(pieces[1], 9, 7 + bob, 14, 16 + bob, bodyColor);
        Rect(pieces[2], 10, 2 + bob, 14, 6 + bob, Rgba{230, 190, 150, 255});
        Rect(pieces[3], 12 + swing, 8 + bob, 15 + swing, 13 + bob, Rgba{200, 120, 60, 255});
        if (walking) {
          Rect(pieces[4], 9, 1, 15, 2, Rgba{60, 60, 60, 255});
        }
        // El cuadro entero: de atrás adelante, salvo el brazo de delante en el último cuadro de andar, que va detrás del cuerpo.
        const std::vector<std::size_t> order = walking && frame == 2 ? std::vector<std::size_t>{0, 3, 1, 2, 4} : std::vector<std::size_t>{0, 1, 2, 3, 4};
        Bitmap whole(24, 20);
        for (const std::size_t p : order) {
          for (int y = 0; y < 20; ++y) {
            for (int x = 0; x < 24; ++x) {
              if (pieces[p].At(x, y).a != 0) {
                whole.Set(x, y, pieces[p].At(x, y));
              }
            }
          }
        }
        if (flaw == Flaw::StrayPixel && walking && frame == 1) {
          whole.Set(0, 0, Rgba{255, 0, 0, 255}); // un píxel que no es de ninguna pieza
        }
        if (flaw == Flaw::MutualHide && !walking && frame == 0) {
          whole.Set(13, 10, bodyColor); // el cuerpo asoma por un píxel del brazo que lo pisa
        }
        for (std::size_t p = 0; p < pieces.size(); ++p) {
          if (p == 4 && !walking) {
            continue; // sin sombrero en reposo: ni carpeta
          }
          RootFixture::Write(folder / AeProject::Text::PathFromUtf8(Expand(recipe.piece, action, recipe.pieces[p].folder, frame)), PngBytes(pieces[p]).value_or(""));
        }
        RootFixture::Write(folder / AeProject::Text::PathFromUtf8(Expand(recipe.full, action, "", frame)), PngBytes(whole).value_or(""));
      }
    }
    return recipe;
  }

  // Una receta de fuera del repositorio; vacía y la causa si no vale.
  std::optional<Recipe> ReadRecipe(const fs::path &file, fs::path &output, std::string &problem) {
    const std::optional<std::string> bytes = AeProject::Files::Read(file);
    const nlohmann::json json = bytes ? nlohmann::json::parse(*bytes, nullptr, false) : nlohmann::json();
    if (!json.is_object()) {
      problem = AeProject::Text::PathToUtf8(file) + ": is not a recipe";
      return std::nullopt;
    }
    try {
      Recipe recipe;
      recipe.canvas = CharacterPoint{json.at("canvas").at(0).get<int>(), json.at("canvas").at(1).get<int>()};
      recipe.root = CharacterPoint{json.at("root").at(0).get<int>(), json.at("root").at(1).get<int>()};
      recipe.anchor = json.at("anchor").get<std::string>();
      recipe.folder = AeProject::Text::PathFromUtf8(json.at("folder").get<std::string>());
      recipe.full = json.at("full").get<std::string>();
      recipe.piece = json.at("piece").get<std::string>();
      recipe.catalogId = json.value("catalogId", recipe.catalogId);
      recipe.owner = json.value("owner", recipe.owner);
      recipe.definition = json.value("definition", recipe.definition);
      recipe.family = json.value("family", recipe.family);
      recipe.rig = json.value("rig", recipe.rig);
      recipe.derived = json.value("derived", recipe.derived);
      recipe.templateId = json.value("template", recipe.templateId);
      for (const nlohmann::json &item : json.at("pieces")) {
        PieceSpec piece;
        piece.folder = item.at("piece").get<std::string>();
        piece.part = item.at("part").get<std::string>();
        piece.socket = item.at("socket").get<std::string>();
        piece.holder = item.value("holder", std::string());
        piece.optional = item.value("optional", false);
        recipe.pieces.push_back(std::move(piece));
      }
      for (const nlohmann::json &item : json.at("actions")) {
        ActionSpec action;
        action.action = item.at("action").get<std::string>();
        action.source = item.at("source").get<std::string>();
        action.folder = item.value("folder", std::string());
        action.frames = item.at("frames").get<int>();
        action.fps = item.value("fps", 10.0);
        action.durations = item.value("durations", std::vector<int>{});
        recipe.actions.push_back(std::move(action));
      }
      recipe.clipTemplates = json.value("clipTemplates", false);
      if (json.contains("heir")) {
        const nlohmann::json &item = json.at("heir");
        Heir heir;
        heir.definition = item.at("definition").get<std::string>();
        heir.rig = item.at("rig").get<std::string>();
        heir.family = item.at("family").get<std::string>();
        heir.prefix = item.at("prefix").get<std::string>();
        heir.tint = Rgba{item.at("tint").at(0).get<std::uint8_t>(), item.at("tint").at(1).get<std::uint8_t>(), item.at("tint").at(2).get<std::uint8_t>(), 255};
        heir.actions = item.at("actions").get<std::vector<std::string>>();
        recipe.heir = std::move(heir);
      }
      output = AeProject::Text::PathFromUtf8(json.at("output").get<std::string>());
      return recipe;
    } catch (const nlohmann::json::exception &cause) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + cause.what();
      return std::nullopt;
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_pieces");
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);

  // 1. El muñeco de la prueba: cinco cuadros de cinco piezas. La plantilla compuesta con sus piezas reproduce cada cuadro, y su espejo.
  const Recipe doll = DrawDoll(workspace.Root() / "doll", Flaw::None);
  const Built built = Build(doll, workspace.Root() / "Hecho", generator);
  if (!built.problem.empty()) {
    std::fprintf(stderr, "doll: %s\n", built.problem.c_str());
  }
  EXPECT_TRUE(built.problem.empty() && built.frames == 5 && built.different == 0 && built.mirrored == 0);
  // El brazo de delante cruza por detrás del cuerpo en un cuadro: gana una capa justo encima del brazo de detrás, y no se mueve nada más.
  EXPECT_TRUE(built.crossed == 1 && built.layers == (std::vector<std::string>{"arm.back", "arm.front.over.arm.back", "body", "head", "arm.front", "hat"}));
  // Cada archivo de origen, con su huella: 23 imágenes de piezas (el sombrero, solo al andar) y 5 cuadros enteros, citados uno a uno detrás de su lista.
  EXPECT_TRUE(built.sources == 28 && built.listed == 29);
  if (built.catalog) {
    const CharacterRigTemplate2D *made = built.catalog->FindRigTemplate("humanoid.lateral");
    const CharacterRig2D *rig = built.catalog->RigOf("mannequin");
    EXPECT_TRUE(made != nullptr && made->sources.size() == 29 && made->sources[0].path == "sources/humanoid.lateral.sha256" &&
                made->sources[0].sha256 == Sha256Hex(built.listing) && made->sources[1].path == "parts/Idle/ArmBack/Idle01.png" && made->sources[1].sha256.size() == 64);
    // La lista viaja con el catálogo, versión a versión, y dice lo mismo que la plantilla.
    const std::string listing = RootFixture::Read(workspace.Root() / "Hecho" / "Content" / "Characters" / "Pieces" / built.catalog->Reference().catalogVersion / "sources" /
                                                  "humanoid.lateral.sha256");
    EXPECT_TRUE(built.catalog->Reference().catalogVersion == "1.2.0" && listing == built.listing && std::ranges::count(listing, '\n') == 28 && made != nullptr &&
                listing.find(made->sources[1].sha256 + "  parts/Idle/ArmBack/Idle01.png\n") == 0 && listing.find("  whole/Moves/Walk/Walk03.png\n") != std::string::npos);
    // El rig: la raíz, la cintura del cuerpo y de ella el cuello y los hombros, y del cuello la coronilla; E dibujada y W por espejo.
    EXPECT_TRUE(rig != nullptr && rig->id == "mannequin.lateral" && rig->templateId == "humanoid.lateral" && rig->canvas == (CharacterPoint{24, 20}) &&
                rig->root == (CharacterPoint{11, 20}) && rig->layers == built.layers && rig->sockets.size() == 6 && rig->sockets[5].id == "crown" &&
                rig->sockets[5].parent == "neck" && rig->Pose("walk", CharacterView::E) != nullptr && rig->Pose("walk", CharacterView::W) == nullptr);
    // El rig medido en las piezas sigue en el catálogo, y la plantilla es él, con otro nombre.
    EXPECT_TRUE(built.catalog->FindRig("mannequin.pieces") != nullptr && made != nullptr && made->rig.layers == built.layers && made->rig.sockets.size() == 6);
  }
  // Los sockets, donde se tocan las piezas: en reposo, el cuerpo ocupa de (9,7) a (14,16); la cabeza, de (10,2) a (14,6), y el brazo de
  // detrás, de (7,8) a (9,13). Sin sombrero, la coronilla se queda en el cuello.
  if (built.sockets.contains("idle") && built.sockets.at("idle").size() == 2) {
    const std::vector<CharacterPoint> &rest = built.sockets.at("idle")[0]; // raíz, brazo de detrás, cuerpo, cabeza, brazo de delante y sombrero
    EXPECT_TRUE(rest.size() == 6 && rest[2] == (CharacterPoint{12, 16}) && rest[3] == (CharacterPoint{12, 6}) && rest[1] == (CharacterPoint{9, 11}) &&
                rest[4] == (CharacterPoint{14, 11}) && rest[5] == rest[3]);
    // En el segundo cuadro todo baja un píxel con el cuerpo.
    EXPECT_TRUE(built.sockets.at("idle")[1][2] == (CharacterPoint{12, 17}) && built.sockets.at("idle")[1][3] == (CharacterPoint{12, 7}));
  }
  if (built.sockets.contains("walk") && built.sockets.at("walk").size() == 3 && built.catalog && built.catalog->FindArt("arm.back") != nullptr &&
      built.catalog->FindArt("arm.front") != nullptr && built.catalog->FindArt("hat") != nullptr) {
    // El sombrero toca la cabeza por arriba. El brazo que no se ve en el cuadro 1 se queda en la cintura y usa el píxel transparente.
    EXPECT_TRUE(built.sockets.at("walk")[0][5] == (CharacterPoint{12, 2}) && built.sockets.at("walk")[1][1] == built.sockets.at("walk")[1][2]);
    const CharacterPart2D &back = *built.catalog->FindArt("arm.back");
    const std::vector<std::size_t> *hidden = back.fragments[0].Frames("walk", CharacterView::E);
    EXPECT_TRUE(back.fragments.size() == 1 && hidden != nullptr && hidden->size() == 3 && back.regions[(*hidden)[1]].id == "arm.back.blank" &&
                back.regions[(*hidden)[0]].id == "arm.back.walk.e.0");
    // El brazo de delante: un fragmento en su capa y otro en la de cruce, que solo dibuja el cuadro en el que cruza.
    const CharacterPart2D &front = *built.catalog->FindArt("arm.front");
    EXPECT_TRUE(front.fragments.size() == 2 && front.fragments[0].layer == "arm.front" && front.fragments[1].layer == "arm.front.over.arm.back");
    if (front.fragments.size() == 2) {
      const std::vector<std::size_t> *home = front.fragments[0].Frames("walk", CharacterView::E);
      const std::vector<std::size_t> *cross = front.fragments[1].Frames("walk", CharacterView::E);
      const std::vector<std::size_t> *still = front.fragments[1].Frames("idle", CharacterView::E);
      EXPECT_TRUE(home != nullptr && cross != nullptr && still != nullptr && front.regions[(*home)[1]].id == "arm.front.walk.e.1" &&
                  front.regions[(*home)[2]].id == "arm.front.blank" && front.regions[(*cross)[2]].id == "arm.front.walk.e.2" &&
                  front.regions[(*cross)[1]].id == "arm.front.blank" && front.regions[(*still)[0]].id == "arm.front.blank");
    }
    // El sombrero, que en reposo no tiene imágenes, no se dibuja en él.
    const std::vector<std::size_t> *bare = built.catalog->FindArt("hat")->fragments[0].Frames("idle", CharacterView::E);
    EXPECT_TRUE(bare != nullptr && bare->size() == 2 && built.catalog->FindArt("hat")->regions[(*bare)[0]].id == "hat.blank");
  }

  // 2. Las capas salen de lo que se ve, no del orden de la receta: con las piezas en otro orden, más cruces y los mismos cuadros.
  Recipe shuffled = doll;
  std::swap(shuffled.pieces[1], shuffled.pieces[3]);
  const Built again = Build(shuffled, workspace.Root() / "Desordenado", generator);
  EXPECT_TRUE(again.problem.empty() && again.frames == 5 && again.different == 0 && again.mirrored == 0 && again.crossed > 1);

  // 3. La comparación no es de adorno: un píxel del cuadro entero que no es de ninguna pieza no sale, y lo dice ese cuadro y su espejo.
  const Built stray = Build(DrawDoll(workspace.Root() / "stray", Flaw::StrayPixel), workspace.Root() / "Sobra", generator);
  EXPECT_TRUE(stray.problem.empty() && stray.frames == 5 && stray.different == 1 && stray.mirrored == 1);
  // Dos piezas que se tapan la una a la otra en el mismo cuadro: el píxel del cuerpo que asoma por el brazo se dibuja aparte, en una capa de
  // cruce encima del brazo, y el resto del cuerpo sigue en su capa. El cuadro sale igual.
  const Built mutual = Build(DrawDoll(workspace.Root() / "mutual", Flaw::MutualHide), workspace.Root() / "Partido", generator);
  EXPECT_TRUE(mutual.problem.empty() && mutual.frames == 5 && mutual.different == 0 && mutual.mirrored == 0 && mutual.crossed == 2 &&
              mutual.layers == (std::vector<std::string>{"arm.back", "arm.front.over.arm.back", "body", "head", "arm.front", "body.over.arm.front", "hat"}));
  const CharacterPart2D *split = mutual.catalog ? mutual.catalog->FindArt("body") : nullptr;
  EXPECT_TRUE(split != nullptr && split->fragments.size() == 2 && split->fragments[1].layer == "body.over.arm.front");
  if (split != nullptr && split->fragments.size() == 2) {
    const std::vector<std::size_t> *rest = split->fragments[0].Frames("idle", CharacterView::E);
    const std::vector<std::size_t> *peek = split->fragments[1].Frames("idle", CharacterView::E);
    EXPECT_TRUE(rest != nullptr && peek != nullptr && split->regions[(*rest)[0]].id == "body.idle.e.0" && split->regions[(*peek)[0]].id == "body.idle.e.0.over.arm.front" &&
                split->regions[(*peek)[0]].rect.width == 1 && split->regions[(*peek)[0]].rect.height == 1 && split->regions[(*peek)[1]].id == "body.blank");
  }
  // Una pieza obligatoria que falta se dice con su archivo.
  Recipe missing = doll;
  PieceSpec tail;
  tail.folder = "Tail";
  tail.part = "tail";
  tail.socket = "tail";
  missing.pieces.push_back(tail);
  EXPECT_TRUE(Build(missing, workspace.Root() / "Incompleto", generator).problem == "parts/Idle/Tail/Idle01.png: does not exist");

  // 3b. La biblioteca de clips (5E.5, 04 §19): el segundo cuadro de andar dura el doble, como una duración de Aseprite. El clip pasa a
  // frecuencia uniforme con ese cuadro sostenido, y dura lo mismo. Cada acción queda como plantilla de clip, y un personaje nuevo, con
  // piezas de otro color y su propio rig, las deriva y se compone como el de origen.
  {
    Recipe timed = doll;
    timed.actions[1].durations = {100, 200, 100};
    timed.clipTemplates = true;
    Heir heir;
    heir.definition = "robot";
    heir.rig = "robot.v1";
    heir.family = "robot.lateral";
    heir.prefix = "robot.";
    heir.tint = Rgba{40, 200, 80, 255};
    heir.actions = {"idle", "walk"};
    timed.heir = heir;
    const Built library = Build(timed, workspace.Root() / "Ritmo", generator);
    if (!library.problem.empty()) {
      std::fprintf(stderr, "timed doll: %s\n", library.problem.c_str());
    }
    // Seis cuadros: dos de reposo y cuatro de andar, el segundo dos veces. 400 ms a 10 cuadros por segundo son los 400 ms de origen.
    EXPECT_TRUE(library.problem.empty() && library.frames == 6 && library.different == 0 && library.mirrored == 0 && library.drift < 0.001 && library.templates == 2);
    EXPECT_TRUE(library.heirFrames == 6 && library.heirDifferent == 0 && library.heirMirrored == 0 && library.sheets == 2);
    if (library.catalog) {
      const CharacterClip2D *walked = library.catalog->FindClip("walk");
      const CharacterClipTemplate2D *saved = library.catalog->FindClipTemplate("walk");
      const CharacterRig2D *posed = library.catalog->FindRig("mannequin.lateral");
      EXPECT_TRUE(walked != nullptr && walked->frames == 4 && walked->fps == 10.f && saved != nullptr && saved->clip.frames == 4 && saved->clip.fps == 10.f &&
                  saved->rigRevision == 1 && saved->sockets.size() == 6 && saved->sources.size() == 1 && saved->sources[0].path == "sources/humanoid.lateral.sha256");
      // El cuadro sostenido repite la pose y el dibujo de su origen.
      const CharacterPoseFrames2D *poses = posed != nullptr ? posed->Pose("walk", CharacterView::E) : nullptr;
      EXPECT_TRUE(poses != nullptr && poses->size() == 4 && (*poses)[1] == (*poses)[2] && (*poses)[0] != (*poses)[1]);
      const CharacterPart2D *front = library.catalog->FindArt("arm.front");
      const std::vector<std::size_t> *drawn = front != nullptr && !front->fragments.empty() ? front->fragments[0].Frames("walk", CharacterView::E) : nullptr;
      EXPECT_TRUE(drawn != nullptr && drawn->size() == 4 && (*drawn)[1] == (*drawn)[2] && front->regions[(*drawn)[1]].id == "arm.front.walk.e.1");
      // El personaje nuevo: su definición, su rig sin plantilla de rig, y sus dos acciones con un clip que cita la plantilla y su versión.
      const CharacterRig2D *own = library.catalog->RigOf("robot");
      const CharacterClip2D *derived = own != nullptr ? library.catalog->ClipOf(*own, "walk") : nullptr;
      CharacterProblems coverage;
      EXPECT_TRUE(own != nullptr && own->id == "robot.v1" && own->templateId.empty() && own->sockets.size() == 6 && derived != nullptr && derived->id == "robot.walk" &&
                  derived->templateId == "walk" && derived->templateVersion == "pieces@1.3.0" && derived->frames == 4 && library.catalog->Identity() == "pieces@1.5.0" &&
                  library.catalog->Model().Covers("robot", "2d", coverage) && coverage.empty());
      const CharacterPart2D *ownArm = library.catalog->FindArt("robot.arm.front");
      EXPECT_TRUE(ownArm != nullptr && library.catalog->Model().FindPart("robot.arm.front")->families == (std::vector<std::string>{"robot.lateral"}) &&
                  library.catalog->Pages().size() == 2 && library.catalog->Pages()[ownArm->regions.front().page].id == "heir");
    }
    // Una duración por cuadro, y mayor que cero.
    Recipe uneven = doll;
    uneven.actions[1].durations = {100, 200};
    EXPECT_TRUE(Build(uneven, workspace.Root() / "Desigual", generator).problem == "the action 'walk' needs one duration above 0 for each of its frames");
  }

  // 4. Con una receta de fuera del repositorio (solo en la QA): las piezas de un paquete, cuadro a cuadro.
  if (const char *file = std::getenv("AE_TEST_PIECES_RECIPE"); file != nullptr && *file != '\0') {
    fs::path output;
    std::string problem;
    const std::optional<Recipe> recipe = ReadRecipe(AeProject::Text::PathFromUtf8(file), output, problem);
    EXPECT_TRUE(recipe.has_value() && !fs::exists(output));
    if (recipe && !fs::exists(output)) {
      const Built pack = Build(*recipe, output, generator);
      int expected = 0; // los cuadros de cada clip: con duraciones, más que los de origen
      for (const ActionSpec &action : recipe->actions) {
        expected += static_cast<int>(TimingOf(action).source.size());
      }
      std::string layers;
      for (const std::string &layer : pack.layers) {
        layers += (layers.empty() ? "" : ", ") + layer;
      }
      std::printf("pieces: %zu actions, %d of %d frames compared, %d differ, %d differ mirrored, %d frames with a crossing\n", recipe->actions.size(), pack.frames, expected,
                  pack.different, pack.mirrored, pack.crossed);
      std::printf("pieces: layers %s\n", layers.c_str());
      std::printf("pieces: %zu source files, %zu cited by the template; atlas %d x %d%s%s\n", pack.sources, pack.listed, pack.atlas.x, pack.atlas.y,
                  pack.problem.empty() ? "" : "; problem: ", pack.problem.c_str());
      if (recipe->clipTemplates) {
        std::printf("pieces: %zu clip templates; the uniform rate changes the length of an action by at most %.4f ms\n", pack.templates, pack.drift);
      }
      if (recipe->heir) {
        std::printf("pieces: new character '%s': %d frames compared, %d differ, %d differ mirrored, %d contact sheets%s%s\n", recipe->heir->definition.c_str(),
                    pack.heirFrames, pack.heirDifferent, pack.heirMirrored, pack.sheets, pack.catalog ? "; catalog " : "",
                    pack.catalog ? pack.catalog->Identity().c_str() : "");
      }
      EXPECT_TRUE(pack.problem.empty() && pack.frames == expected && pack.different == 0 && pack.mirrored == 0 && pack.catalog != nullptr);
      EXPECT_TRUE(!recipe->clipTemplates || pack.templates == recipe->actions.size());
      EXPECT_TRUE(!recipe->heir || (pack.heirFrames > 0 && pack.heirDifferent == 0 && pack.heirMirrored == 0 && pack.sheets == static_cast<int>(recipe->heir->actions.size())));
    } else {
      std::fprintf(stderr, "recipe: %s\n", problem.empty() ? "the output folder already exists" : problem.c_str());
    }
  }
  return TestSupport::Result();
}
