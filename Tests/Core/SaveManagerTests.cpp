#include "Managers/SaveManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/FileLock.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
  namespace fs = std::filesystem;

#ifdef _WIN32
  constexpr std::string_view NEWLINE = "\r\n"; // en modo texto, Windows escribe CRLF
#else
  constexpr std::string_view NEWLINE = "\n";
#endif

  void WriteText(const fs::path &path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    EXPECT_TRUE(out.good());
  }

  std::string ReadText(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
  }

  nlohmann::json ReadJson(const fs::path &path) {
    return nlohmann::json::parse(ReadText(path));
  }

#ifdef _WIN32
  /* Windows no permite sustituir un archivo marcado como solo lectura. */
  void SetReadOnly(const fs::path &path, bool readOnly) {
    fs::permissions(path, fs::perms::owner_write,
                    readOnly ? fs::perm_options::remove : fs::perm_options::add);
  }
#endif
} // namespace

int main() {
  // 1. Sin archivo: objeto vacío; Set + destructor crea Save.json.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    {
      SaveManager saves;
      EXPECT_TRUE(saves.LoadResult().status == SaveStatus::Missing);
      EXPECT_FALSE(saves.Has("score"));
      EXPECT_TRUE(saves.Get("score", 0) == 0);
      saves.Set("score", 42);
    }

    const auto json = ReadJson(workspace.Content() / "Save.json");
    EXPECT_TRUE(json.contains("score"));
    EXPECT_TRUE(json["score"].get<int>() == 42);
  }

  // 2. Archivo existente: conserva claves y permite modificarlas.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    WriteText(workspace.Content() / "Save.json",
              R"({"Runner:High Distance":164,"engine.display":"fullscreen"})");

    {
      SaveManager saves;
      EXPECT_TRUE(saves.LoadResult());
      EXPECT_TRUE(saves.Has("Runner:High Distance"));
      EXPECT_TRUE(saves.Get("Runner:High Distance", 0) == 164);
      EXPECT_TRUE(saves.Get("engine.display", std::string{}) == "fullscreen");

      saves.Set("Runner:High Distance", 200);
      saves.Set("Tetris:High Score", 5200);
    }

    const auto json = ReadJson(workspace.Content() / "Save.json");
    EXPECT_TRUE(json["Runner:High Distance"].get<int>() == 200);
    EXPECT_TRUE(json["Tetris:High Score"].get<int>() == 5200);
    EXPECT_TRUE(json["engine.display"].get<std::string>() == "fullscreen");
  }

  // 3. Borrar una clave entre varias conserva el resto.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    WriteText(workspace.Content() / "Save.json", R"({"a":1,"b":2})");

    {
      SaveManager saves;
      saves.Erase("a");
    }

    const auto json = ReadJson(workspace.Content() / "Save.json");
    EXPECT_FALSE(json.contains("a"));
    EXPECT_TRUE(json["b"].get<int>() == 2);
  }

  // 4. Borrar la última clave se conserva al reabrir (antes reaparecía).
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    WriteText(workspace.Content() / "Save.json", R"({"only":1})");

    {
      SaveManager saves;
      saves.Erase("only");
    }

    EXPECT_TRUE(ReadJson(workspace.Content() / "Save.json") == nlohmann::json::object());
    SaveManager reopened;
    EXPECT_FALSE(reopened.Has("only"));
  }

  // 5. Clear también se conserva (antes volvían todas las claves).
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    WriteText(workspace.Content() / "Save.json", R"({"a":1,"b":2})");

    {
      SaveManager saves;
      saves.Clear();
    }

    EXPECT_TRUE(ReadJson(workspace.Content() / "Save.json") == nlohmann::json::object());
    SaveManager reopened;
    EXPECT_FALSE(reopened.Has("a"));
    EXPECT_FALSE(reopened.Has("b"));
  }

  // 6. Dañado, truncado o que no es un objeto: se diagnostica, no tumba el juego y no se sobrescribe.
  for (const std::string_view broken : {"{ invalid", R"({"Runner:High Distance": 16)", "[1,2,3]", "42", "null"}) {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    WriteText(file, broken);

    {
      SaveManager saves;
      EXPECT_TRUE(saves.LoadResult().status == SaveStatus::InvalidData);
      EXPECT_TRUE(saves.LoadResult().message.find("Save.json") != std::string::npos);
      EXPECT_TRUE(saves.Get("Runner:High Distance", 7) == 7); // se juega con los valores por defecto

      saves.Set("Runner:High Distance", 999);
      EXPECT_TRUE(saves.Flush().status == SaveStatus::InvalidData);
    } // el destructor tampoco lo sobrescribe

    EXPECT_TRUE(ReadText(file) == broken);
    EXPECT_FALSE(fs::exists(workspace.Content() / "Save.json.tmp"));
  }

  // 7. Sin archivo y sin cambios: no se crea Save.json.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    {
      SaveManager saves;
      EXPECT_FALSE(saves.Has("missing"));
    }

    EXPECT_FALSE(fs::exists(workspace.Content() / "Save.json"));
  }

  // 8. Un archivo vacío no tiene nada que perder: se trata como nuevo.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    WriteText(file, "  \r\n");

    SaveManager saves;
    EXPECT_TRUE(saves.LoadResult().status == SaveStatus::Missing);
    saves.Set("score", 1);
    EXPECT_TRUE(saves.Flush());
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 1);
  }

  // 9. Flush escribe en el momento; sin cambios pendientes no toca el disco.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    SaveManager saves;
    saves.Set("Tetris:High Score", 5200);
    EXPECT_TRUE(saves.Flush());
    EXPECT_TRUE(SaveManager().Get("Tetris:High Score", 0) == 5200); // otro lector ya lo ve

    fs::remove(file);
    EXPECT_TRUE(saves.Flush()); // nada pendiente: no recrea el archivo
    saves.Erase("clave-que-no-existe");
    EXPECT_TRUE(saves.Flush());
    EXPECT_FALSE(fs::exists(file));
  }

  // 10. El formato anterior se lee y se vuelve a escribir igual, byte a byte.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    const std::string eol(NEWLINE);
    const std::string legacy = "{" + eol +
                               "    \"Runner:High Distance\": 164," + eol +
                               "    \"engine.display\": {" + eol +
                               "        \"fullscreen\": false" + eol +
                               "    }" + eol +
                               "}";
    WriteText(file, legacy);

    {
      SaveManager saves;
      saves.Set("Runner:High Distance", 164); // marca un cambio y obliga a reescribir
    }

    EXPECT_TRUE(ReadText(file) == legacy);
  }

  // 11. Escritura interrumpida por un cierre brusco: el temporal a medias nunca se lee.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    const fs::path temporary = workspace.Content() / "Save.json.tmp";
    WriteText(file, R"({"score":10})");
    WriteText(temporary, R"({"score": 9)"); // lo que dejaría un proceso que murió escribiendo

    SaveManager saves;
    EXPECT_TRUE(saves.Get("score", 0) == 10);
    saves.Set("score", 11);
    EXPECT_TRUE(saves.Flush());
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 11);
    EXPECT_FALSE(fs::exists(temporary));
  }

  // 12. Si no se puede escribir el temporal, el guardado anterior ni se toca.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    WriteText(file, R"({"score":1})");
    fs::create_directory(workspace.Content() / "Save.json.tmp"); // una carpeta ocupa la ruta del temporal

    SaveManager saves;
    saves.Set("score", 2);
    EXPECT_TRUE(saves.Flush().status == SaveStatus::IoError);
    EXPECT_TRUE(ReadText(file) == R"({"score":1})");

    fs::remove(workspace.Content() / "Save.json.tmp");
    EXPECT_TRUE(saves.Flush()); // el cambio seguía pendiente
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 2);
  }

  // 13. Un solo escritor: con el bloqueo tomado, Flush informa Busy y no toca nada.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    const fs::path lockFile = workspace.Content() / "Save.json.lock";
    WriteText(file, R"({"score":1})");
    SaveManager saves;
    saves.Set("score", 2);

    {
      const FileLock otherWriter(lockFile);
      EXPECT_TRUE(otherWriter.Held());
      const FileLock second(lockFile);
      EXPECT_FALSE(second.Held());
      EXPECT_TRUE(second.Busy());
      EXPECT_TRUE(saves.Flush().status == SaveStatus::Busy);
      EXPECT_TRUE(ReadText(file) == R"({"score":1})");
    }

    EXPECT_TRUE(saves.Flush()); // bloqueo liberado
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 2);
#ifdef _WIN32
    EXPECT_FALSE(fs::exists(lockFile)); // Windows borra el .lock al soltarlo
#endif
  }

  // 14. Texto que no es UTF-8: error con diagnóstico, sin cerrar el programa ni dañar el archivo.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    WriteText(file, R"({"score":1})");

    {
      SaveManager saves;
      saves.Set("name", std::string("\xF1"
                                    "and\xFA")); // "ñandú" codificado en Latin-1
      EXPECT_TRUE(saves.Flush().status == SaveStatus::InvalidData);
    } // el destructor tampoco puede lanzar

    EXPECT_TRUE(ReadText(file) == R"({"score":1})");
  }

#ifdef _WIN32
  // 15. Windows: si la sustitución falla, el guardado anterior queda intacto y se puede reintentar.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    const fs::path temporary = workspace.Content() / "Save.json.tmp";
    WriteText(file, R"({"score":1})");
    SaveManager saves;
    saves.Set("score", 2);

    SetReadOnly(file, true); // falla justo en el paso de sustituir
    EXPECT_TRUE(saves.Flush().status == SaveStatus::IoError);
    EXPECT_TRUE(ReadText(file) == R"({"score":1})");
    EXPECT_FALSE(fs::exists(temporary));
    SetReadOnly(file, false);

    {
      std::ifstream otherProgram(file); // un editor o un antivirus con el archivo abierto
      EXPECT_TRUE(saves.Flush().status == SaveStatus::IoError);
    }
    EXPECT_TRUE(ReadText(file) == R"({"score":1})");
    EXPECT_FALSE(fs::exists(temporary));

    EXPECT_TRUE(saves.Flush());
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 2);
  }

  // 15b. Windows: otro programa tiene abierto Save.json solo un instante, como el antivirus que analiza lo recién escrito (H-59).
  // Guardar espera a que lo suelte en vez de perder la partida.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Save.json";
    WriteText(file, R"({"score":1})");
    SaveManager saves;
    saves.Set("score", 2);
    auto scanned = std::make_shared<std::ifstream>(file, std::ios::binary);
    std::thread scanner([scanned] {
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      scanned->close();
    });
    const SaveResult saved = saves.Flush();
    scanner.join();
    EXPECT_TRUE(saved.status == SaveStatus::Ok);
    if (!saved) {
      std::fprintf(stderr, "flush: %s\n", saved.message.c_str());
    }
    EXPECT_TRUE(ReadJson(file)["score"].get<int>() == 2);
    EXPECT_FALSE(fs::exists(workspace.Content() / "Save.json.tmp"));
  }

  // 16. Windows: si Save.json existe pero no se puede leer, tampoco se sobrescribe.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    fs::create_directory(workspace.Content() / "Save.json"); // imposible de abrir como archivo

    SaveManager saves;
    EXPECT_TRUE(saves.LoadResult().status == SaveStatus::IoError);
    saves.Set("score", 1);
    const SaveResult result = saves.Flush();
    EXPECT_TRUE(result.status == SaveStatus::IoError);
    EXPECT_TRUE(result.message.find("blocked") != std::string::npos);
    saves.Clear();
  }
#endif

  // 17. Slots: documentos independientes, con versión y separados de las claves de usuario.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    SaveManager saves;
    saves.Set("score", 5);
    EXPECT_TRUE(saves.Flush());
    const std::string userKeys = ReadText(workspace.Content() / "Save.json");

    EXPECT_TRUE(saves.ReadSlot("campaign", 2).result.status == SaveStatus::Missing);
    const nlohmann::json campaign = {{"turn", 12}, {"money", 300}, {"units", {"a", "b"}}};
    EXPECT_TRUE(saves.WriteSlot("campaign", 2, campaign));
    EXPECT_TRUE(saves.WriteSlot("mission-record", 1, {{"best", 91}}));
    EXPECT_TRUE(saves.WriteSlot("save", 1, {{"x", 1}})); // no choca con Save.json: otra carpeta

    const SlotDocument loaded = saves.ReadSlot("campaign", 2);
    EXPECT_TRUE(loaded.result);
    EXPECT_TRUE(loaded.version == 2);
    EXPECT_TRUE(loaded.data == campaign);
    EXPECT_TRUE(saves.ReadSlot("mission-record", 1).data["best"].get<int>() == 91);

    const auto envelope = ReadJson(workspace.Content() / "Slots" / "campaign.json");
    EXPECT_TRUE(envelope["schemaVersion"].get<int>() == 2);
    EXPECT_TRUE(ReadText(workspace.Content() / "Save.json") == userKeys);
  }

  // 18. Una versión antigua se entrega tal cual (migrar es cosa del juego) y se puede actualizar.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    SaveManager saves;
    EXPECT_TRUE(saves.WriteSlot("campaign", 1, {{"turn", 3}}));

    const SlotDocument old = saves.ReadSlot("campaign", 3);
    EXPECT_TRUE(old.result);
    EXPECT_TRUE(old.version == 1);
    EXPECT_TRUE(saves.WriteSlot("campaign", 3, {{"turn", 3}, {"seed", 77}}));
    EXPECT_TRUE(saves.ReadSlot("campaign", 3).version == 3);
  }

  // 19. Versión futura: ni se interpreta ni se pisa.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Slots" / "campaign.json";
    fs::create_directories(file.parent_path());
    const std::string_view future = R"({"schemaVersion":99,"data":{"turn":40,"newThing":true}})";
    WriteText(file, future);

    SaveManager saves;
    const SlotDocument read = saves.ReadSlot("campaign", 2);
    EXPECT_TRUE(read.result.status == SaveStatus::FutureVersion);
    EXPECT_TRUE(read.version == 99);
    EXPECT_TRUE(read.data.is_null());
    EXPECT_TRUE(saves.WriteSlot("campaign", 2, {{"turn", 1}}).status == SaveStatus::FutureVersion);
    EXPECT_TRUE(ReadText(file) == future);
  }

  // 20. Slot dañado o sin sobre válido: se diagnostica y se conserva.
  for (const std::string_view broken : {"{ broken", R"({"turn":12})", R"({"data":{}})",
                                        R"({"schemaVersion":"2","data":{}})", R"({"schemaVersion":0,"data":{}})",
                                        R"({"schemaVersion":2})"}) {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path file = workspace.Content() / "Slots" / "campaign.json";
    fs::create_directories(file.parent_path());
    WriteText(file, broken);

    SaveManager saves;
    EXPECT_TRUE(saves.ReadSlot("campaign", 2).result.status == SaveStatus::InvalidData);
    EXPECT_TRUE(saves.WriteSlot("campaign", 2, {{"turn", 1}}).status == SaveStatus::InvalidData);
    EXPECT_TRUE(ReadText(file) == broken);
  }

  // 21. El slot anterior sobrevive a un fallo, y el bloqueo es por slot.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path slots = workspace.Content() / "Slots";
    SaveManager saves;
    EXPECT_TRUE(saves.WriteSlot("campaign", 1, {{"turn", 1}}));
    const std::string previous = ReadText(slots / "campaign.json");

    fs::create_directory(slots / "campaign.json.tmp");
    EXPECT_TRUE(saves.WriteSlot("campaign", 1, {{"turn", 2}}).status == SaveStatus::IoError);
    EXPECT_TRUE(ReadText(slots / "campaign.json") == previous);
    fs::remove(slots / "campaign.json.tmp");

    const FileLock otherWriter(slots / "campaign.json.lock");
    EXPECT_TRUE(saves.WriteSlot("campaign", 1, {{"turn", 2}}).status == SaveStatus::Busy);
    EXPECT_TRUE(ReadText(slots / "campaign.json") == previous);
    EXPECT_TRUE(saves.WriteSlot("settings", 1, {{"volume", 3}})); // otro slot no se ve afectado
  }

  // 22. Nombres de slot y versiones no admitidos: no se crea nada, ni fuera ni dentro.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    SaveManager saves;
    const std::string names[] = {"", "../escape", "a/b", "a\\b", "a.b", "Campaign", std::string(65, 'a')};
    for (const std::string &name : names) {
      EXPECT_TRUE(saves.WriteSlot(name, 1, {{"x", 1}}).status == SaveStatus::InvalidArgument);
      EXPECT_TRUE(saves.ReadSlot(name, 1).result.status == SaveStatus::InvalidArgument);
    }
    EXPECT_TRUE(saves.WriteSlot("ok", 0, {{"x", 1}}).status == SaveStatus::InvalidArgument);
    EXPECT_TRUE(saves.ReadSlot("ok", 0).result.status == SaveStatus::InvalidArgument);
    EXPECT_FALSE(fs::exists(workspace.Content() / "Slots"));
    EXPECT_FALSE(fs::exists(workspace.Content() / "escape.json"));
  }

  // 23. Raíz inyectable: todo vive bajo la carpeta indicada y Content/ no se toca.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    const fs::path root = workspace.Root() / "profile-b";
    {
      SaveManager saves(root);
      saves.Set("score", 3);
      EXPECT_TRUE(saves.WriteSlot("campaign", 1, {{"turn", 1}}));
    }

    EXPECT_TRUE(ReadJson(root / "Save.json")["score"].get<int>() == 3);
    EXPECT_TRUE(fs::exists(root / "Slots" / "campaign.json"));
    EXPECT_FALSE(fs::exists(workspace.Content() / "Save.json"));
    EXPECT_FALSE(fs::exists(workspace.Content() / "Slots"));
  }

  // 24. Consultas de las herramientas (4C.8): las claves en memoria, lo pendiente de escribir y los slots, sin tocar el disco.
  {
    TestSupport::TempWorkspace workspace("ae_save_tests");
    WriteText(workspace.Content() / "Save.json", R"({"Runner:High Distance":164})");
    const std::string before = ReadText(workspace.Content() / "Save.json");
    {
      SaveManager saves;
      EXPECT_TRUE(saves.Slots().empty()); // sin carpeta de slots
      EXPECT_FALSE(saves.HasPendingChanges());
      EXPECT_TRUE(saves.Values() == nlohmann::json({{"Runner:High Distance", 164}}));

      saves.Set("Tetris:High Score", 5200);
      saves.Erase("Runner:High Distance");
      EXPECT_TRUE(saves.HasPendingChanges());
      EXPECT_TRUE(saves.Values() == nlohmann::json({{"Tetris:High Score", 5200}}));
      EXPECT_TRUE(ReadText(workspace.Content() / "Save.json") == before); // consultar no escribe

      EXPECT_TRUE(saves.WriteSlot("zeta", 1, {{"turn", 2}}));
      EXPECT_TRUE(saves.WriteSlot("alfa-1", 3, {{"turn", 1}}));
      const fs::path slots = workspace.Content() / "Slots";
      WriteText(slots / "Con espacios.json", "{}"); // nombre que ReadSlot rechazaría
      WriteText(slots / "beta.json.tmp", "{}"); // temporal de una escritura a medias
      WriteText(slots / "notas.txt", "x");
      fs::create_directories(slots / "carpeta.json");
      EXPECT_TRUE(saves.Slots() == std::vector<std::string>({"alfa-1", "zeta"}));

      EXPECT_TRUE(saves.Flush());
      EXPECT_FALSE(saves.HasPendingChanges());
    }
    EXPECT_TRUE(ReadJson(workspace.Content() / "Save.json") == nlohmann::json({{"Tetris:High Score", 5200}}));
  }

  return TestSupport::Result();
}
