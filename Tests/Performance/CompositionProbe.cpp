// Sonda del compositor con 1, 32 y 128 actores.
#include "Core/EngineConfig.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "Managers/ResourceManager.h"
#include "Utils/Sha256.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/OpenGL.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "PerfProbe.h"

namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;
  using PerfProbe::Clock;

  constexpr AnimationGroup GROUP = 9;
  constexpr int LAYERS = 8; // capas visibles de cada actor
  constexpr int WARMUP = 120; // cuadros de calentamiento antes de medir
  constexpr int MEASURED = 600; // diez segundos a 60 FPS
  constexpr int CYCLES = 10; // ciclos de crear, jugar un segundo y destruir
  constexpr float DT = 1.f / 60.f;
  const sf::Vector2u TARGET_SIZE{1280, 720}; // el contenido fijo, del tamaño del diseño del motor

  std::string Bytes(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  }

  void Write(const fs::path &path, const Json &json) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary | std::ios::trunc) << json.dump(2) << "\n";
  }

  // Catálogo de ocho piezas con vistas propias y espejadas.
  void BuildCatalog(const fs::path &content) {
    const fs::path meta = content / "Characters/Perf/1.0.0";
    sf::Image page({256, 128}, sf::Color::Transparent);
    const std::vector<std::string> views = {"S", "SE", "E", "NE", "N"};
    Json manifest = {{"schemaVersion", 1}, {"catalogId", "perf"}, {"catalogVersion", "1.0.0"}, {"shared", false}, {"imports", Json::array()},
                     {"definitions", {"definitions/body.json"}}, {"parts", Json::array()}, {"rigs2d", {"rigs/perf.v1.json"}},
                     {"clips2d", {"clips/idle.json", "clips/walk.json"}}, {"migrations", Json::array()}};
    Json slots = Json::array();
    Json layers = Json::array();
    for (int layer = 0; layer < LAYERS; ++layer) {
      const std::string id = "part" + std::to_string(layer);
      layers.push_back("l" + std::to_string(layer));
      Json regions = Json::object();
      Json poses = Json::object();
      for (std::size_t v = 0; v < views.size(); ++v) {
        const int x = static_cast<int>(v) * 16 + (layer % 2) * 128;
        const int y = (layer / 2) * 16 + (layer >= 4 ? 64 : 0);
        for (int j = 0; j < 14; ++j) {
          for (int i = 0; i < 14; ++i) {
            page.setPixel({static_cast<unsigned>(x + 1 + i), static_cast<unsigned>(y + 1 + j)},
                          sf::Color(static_cast<std::uint8_t>(40 + layer * 25), 200, static_cast<std::uint8_t>(60 + v * 30)));
          }
        }
        std::string lower = views[v];
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string region = id + "." + lower; // IDs en minúsculas y vistas en mayúsculas
        regions[region] = {{"page", "atlas"}, {"rect", {x, y, 16, 16}}, {"pivot", {8, 15}}};
        poses["idle"][views[v]] = Json(std::vector<std::string>(2, region));
        poses["walk"][views[v]] = Json(std::vector<std::string>(8, region));
      }
      Json part = {{"partId", id}, {"slot", "s" + std::to_string(layer)}, {"families", {"perf"}}, {"variants", {"standard"}},
                   {"channels", layer % 2 == 0 ? Json({"tint"}) : Json::array()}, {"visibilityEditable", true},
                   {"representations", {{"2d", {{"mirror", true}, {"hides", Json::array()}, {"regions", regions},
                                                {"fragments", {{{"fragmentId", "f"}, {"layer", "l" + std::to_string(layer)}, {"socket", layer < 4 ? "body" : "head"},
                                                                {"channel", layer % 2 == 0 ? "tint" : ""}, {"poses", poses}}}}}}}}};
      if (layer % 2 != 0) {
        part["representations"]["2d"]["fragments"][0].erase("channel"); // una pieza sin canal no lleva la clave
      }
      Write(meta / ("parts/" + id + ".json"), part);
      manifest["parts"].push_back("parts/" + id + ".json");
      slots.push_back({{"slot", "s" + std::to_string(layer)}, {"required", true}, {"fallback", id}, {"accepts", {id}}});
    }
    Write(meta / "definitions/body.json", {{"definitionId", "body"}, {"familyId", "perf"}, {"slots", slots}, {"representations", {{"2d", "perf.v1"}}}});
    Json order = Json::object();
    Json rigPoses = Json::object();
    for (const std::string &view : views) {
      order[view] = layers;
      for (const auto &[action, frames] : {std::pair{"idle", 2}, std::pair{"walk", 8}}) {
        Json list = Json::array();
        for (int f = 0; f < frames; ++f) {
          list.push_back({{"body", {24, 40 + f % 2}}, {"head", {24, 22 + f % 2}}});
        }
        rigPoses[action][view] = list;
      }
    }
    Write(meta / "rigs/perf.v1.json",
          {{"rigId", "perf.v1"}, {"revision", 1}, {"projection", "topdown"}, {"scale", 1}, {"canvas", {48, 64}}, {"root", {24, 58}}, {"directions", 8},
           {"hysteresis", 5}, {"sockets", {{{"socketId", "body"}}, {{"socketId", "head"}, {"parent", "body"}}}}, {"layers", layers}, {"order", order},
           {"actions", {{"idle", "idle"}, {"walk", "walk"}}}, {"poses", rigPoses},
           {"fallbacks", {{{"view", "SW"}, {"from", "SE"}, {"operation", "mirror"}}, {{"view", "W"}, {"from", "E"}, {"operation", "mirror"}},
                          {{"view", "NW"}, {"from", "NE"}, {"operation", "mirror"}}}}});
    Write(meta / "clips/idle.json", {{"clipId", "idle"}, {"frames", 2}, {"fps", 2}, {"mode", "loop"}, {"mirror", true}});
    Write(meta / "clips/walk.json", {{"clipId", "walk"}, {"frames", 8}, {"fps", 8}, {"mode", "loop"}, {"mirror", true},
                                     {"marks", {{{"frame", 2}, {"markId", "step"}}, {{"frame", 6}, {"markId", "step"}}}}});
    const fs::path png = content / "Textures/Perf/1.0.0/atlas.png";
    fs::create_directories(png.parent_path());
    (void)page.saveToFile(png);
    manifest["pages"] = {{{"pageId", "atlas"}, {"texture", "Perf/1.0.0/atlas.png"}, {"width", 256}, {"height", 128}, {"sha256", Sha256Hex(Bytes(png))}}};
    Write(meta / "catalog.json", manifest);
  }

  // Lo medido en un escenario.
  struct Result {
    std::vector<double> update, draw, frame, draws;
    unsigned long long readOps = 0, readBytes = 0;
    std::size_t texturesBefore = 0, texturesAfter = 0, animators = 0;
  };

  Result Scenario(const std::shared_ptr<const CharacterCatalog2D> &catalog, const std::shared_ptr<const CharacterAtlas2D> &atlas, ResourceManager &resources,
                  sf::RenderTexture &target, int actors, std::FILE *csv, CharacterProblems &problems) {
    AnimationManager animations;
    std::vector<std::unique_ptr<CharacterSprite2D>> sprites;
    for (int i = 0; i < actors; ++i) {
      auto sprite = std::make_unique<CharacterSprite2D>(catalog, "body", animations, GROUP, atlas);
      CharacterAppearance appearance = sprite->Appearance();
      for (auto &[slot, selection] : appearance.slots) {
        for (auto &[channel, color] : selection.colors) {
          color = CharacterColor{static_cast<std::uint8_t>(80 + (i * 37) % 160), 120, 200, 255};
        }
      }
      sprite->ApplyAppearance(appearance, problems);
      sprite->SetAction(i % 2 == 0 ? "walk" : "idle");
      sprite->SetFeet({40.f + static_cast<float>((i % 16) * 76), 90.f + static_cast<float>((i / 16) * 80)});
      sprites.push_back(std::move(sprite));
    }
    Result result;
    result.animators = animations.Count();
    IO_COUNTERS before{};
    for (int f = 0; f < WARMUP + MEASURED; ++f) {
      if (f == WARMUP) {
        before = PerfProbe::Io();
        result.texturesBefore = resources.Loaded().textures.size();
      }
      const auto t0 = Clock::now();
      // Escena con rumbo que gira y acción cambiante.
      for (int i = 0; i < actors; ++i) {
        sprites[static_cast<std::size_t>(i)]->SetHeading(static_cast<float>(f * 3 + i * 45));
        if (f % 90 == 0) {
          sprites[static_cast<std::size_t>(i)]->SetAction((f / 90 + i) % 2 == 0 ? "walk" : "idle");
        }
      }
      animations.AdvanceGroup(GROUP, DT);
      for (auto &sprite : sprites) {
        (void)sprite->TakeMarks();
      }
      const auto t1 = Clock::now();
      target.clear(sf::Color(30, 30, 40));
      for (const auto &sprite : sprites) {
        target.draw(*sprite);
      }
      target.display();
      const auto t2 = Clock::now();
      glFinish(); // la GPU termina y cuenta en el cuadro
      const auto t3 = Clock::now();
      // Cuenta las llamadas de dibujo fuera del tiempo.
      std::size_t frameDraws = 0;
      for (const auto &sprite : sprites) {
        frameDraws += sprite->Fragments().size();
      }
      if (f >= WARMUP) {
        result.update.push_back(PerfProbe::Milli(t1 - t0));
        result.draw.push_back(PerfProbe::Milli(t2 - t1));
        result.frame.push_back(PerfProbe::Milli(t3 - t0));
        result.draws.push_back(static_cast<double>(frameDraws));
        std::fprintf(csv, "%d,%d,%.4f,%.4f,%.4f,%zu\n", actors, f - WARMUP, result.update.back(), result.draw.back(), result.frame.back(), frameDraws);
      }
    }
    const IO_COUNTERS after = PerfProbe::Io();
    result.readOps = after.ReadOperationCount - before.ReadOperationCount;
    result.readBytes = after.ReadTransferCount - before.ReadTransferCount;
    result.texturesAfter = resources.Loaded().textures.size();
    return result;
  }
} // namespace

int main(int argc, char **argv) {
  const fs::path out = fs::absolute(argc > 1 ? fs::path(argv[1]) : fs::current_path());
  const fs::path work = out / "probe-work";
  PerfProbe::Trace trace(out);
  std::FILE *csv = std::fopen((out / "probe-frames.csv").string().c_str(), "w");
  if (!trace.Ok() || !csv) {
    std::fprintf(stderr, "cannot write to %s\n", out.string().c_str());
    return 2;
  }
  std::fprintf(csv, "actors,frame,update_ms,draw_ms,frame_ms,draws\n");
  int code = 0;
  {
    fs::remove_all(work);
    fs::create_directories(work / "Content");
    fs::current_path(work); // ResourceManager lee Content/Textures/ del directorio de trabajo
    BuildCatalog(work / "Content");
    CharacterProblems problems;
    const auto catalog = CharacterCatalog2D::Load("Content", {"perf", "1.0.0", "Characters/Perf/1.0.0/catalog.json"}, problems);
    ResourceManager resources;
    const auto atlas = catalog ? CharacterAtlas2D::Load(catalog, resources, problems) : nullptr;
    if (!catalog || !atlas) {
      for (const CharacterProblem &problem : problems) {
        std::fprintf(stderr, "%s\n", DescribeCharacterProblem(problem).c_str());
      }
      fs::current_path(out);
      std::fclose(csv);
      return 2;
    }
    std::size_t atlasBytes = 0;
    for (const CharacterPage2D &page : catalog->Pages()) {
      atlasBytes += static_cast<std::size_t>(page.size.x) * static_cast<std::size_t>(page.size.y) * 4;
    }
    sf::RenderTexture target(TARGET_SIZE);
    trace.Line("composition probe: %ux%u render texture, %d visible layers per actor, %d warm-up and %d measured frames at 1/60 s; glFinish after each", TARGET_SIZE.x,
               TARGET_SIZE.y, LAYERS, WARMUP, MEASURED);
    trace.Line("atlas: %zu page(s), %zu bytes of texture memory", catalog->Pages().size(), atlasBytes);
    for (const int actors : {1, 32, 128}) {
      const Result r = Scenario(catalog, atlas, resources, target, actors, csv, problems);
      const std::string name = "composicion-" + std::to_string(actors);
      trace.Add(name, "actualizar_ms", r.update);
      trace.Add(name, "dibujo_ms", r.draw);
      trace.Add(name, "cuadro_ms", r.frame);
      trace.Add(name, "dibujos", r.draws);
      trace.Add(name, "lecturas_tras_precarga_ops", static_cast<double>(r.readOps));
      trace.Add(name, "lecturas_tras_precarga_bytes", static_cast<double>(r.readBytes));
      trace.Add(name, "texturas_nuevas", static_cast<double>(r.texturesAfter) - static_cast<double>(r.texturesBefore));
      trace.Add(name, "animadores", static_cast<double>(r.animators));
      trace.Line("actors %3d | animators %3zu | update p50 %.3f p95 %.3f ms | draw p50 %.3f p95 %.3f ms | frame p50 %.3f p95 %.3f ms | draws/frame %.1f | "
                 "disk reads after preload %llu ops %llu bytes | textures %zu -> %zu",
                 actors, r.animators, PerfProbe::Percentile(r.update, 0.5), PerfProbe::Percentile(r.update, 0.95), PerfProbe::Percentile(r.draw, 0.5),
                 PerfProbe::Percentile(r.draw, 0.95), PerfProbe::Percentile(r.frame, 0.5), PerfProbe::Percentile(r.frame, 0.95), PerfProbe::Percentile(r.draws, 0.5),
                 r.readOps, r.readBytes, r.texturesBefore, r.texturesAfter);
    }
    // Diez ciclos de 128 actores sin que nada crezca.
    std::vector<std::size_t> memory;
    std::size_t leftAnimators = 0;
    for (int cycle = 0; cycle < CYCLES; ++cycle) {
      AnimationManager animations;
      {
        std::vector<std::unique_ptr<CharacterSprite2D>> sprites;
        for (int i = 0; i < 128; ++i) {
          sprites.push_back(std::make_unique<CharacterSprite2D>(catalog, "body", animations, GROUP, atlas));
          sprites.back()->SetAction("walk");
        }
        for (int f = 0; f < 60; ++f) {
          animations.AdvanceGroup(GROUP, DT);
          target.clear();
          for (const auto &sprite : sprites) {
            target.draw(*sprite);
          }
          target.display();
        }
      }
      glFinish();
      memory.push_back(PerfProbe::PrivateBytes());
      leftAnimators = std::max(leftAnimators, animations.Count());
      trace.Line("cycle %d: animators after destroying %zu | private bytes %zu | textures %zu", cycle + 1, animations.Count(), memory.back(),
                 resources.Loaded().textures.size());
    }
    // Compara medianas de memoria de las dos mitades.
    const double early = PerfProbe::Median({memory.begin() + 1, memory.begin() + CYCLES / 2});
    const double late = PerfProbe::Median({memory.begin() + CYCLES / 2, memory.end()});
    trace.Add("ciclos-128", "animadores_tras_destruir", static_cast<double>(leftAnimators));
    trace.Add("ciclos-128", "crecimiento_retenido_mb", (late - early) / (1024.0 * 1024.0));
    trace.Add("ciclos-128", "texturas", static_cast<double>(resources.Loaded().textures.size()));
    trace.Line("retained growth: median of cycles %d-%d minus median of cycles 2-%d = %.0f bytes", CYCLES / 2 + 1, CYCLES, CYCLES / 2, late - early);
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "%s\n", DescribeCharacterProblem(problem).c_str());
      code = 1; // una apariencia que no se aplicó invalida la medida
    }
  }
  fs::current_path(out);
  std::fclose(csv);
  std::error_code ignored;
  fs::remove_all(work, ignored);
  return code;
}
