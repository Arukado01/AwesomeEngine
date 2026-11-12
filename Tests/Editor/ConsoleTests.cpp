#include "Editor/ConsoleLog.h"
#include "TestSupport.h"

#include <spdlog/spdlog.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {
  using AeEditor::ConsoleFilter;
  using AeEditor::ConsoleLog;
  using AeEditor::LogEntry;
  using AeEditor::LogLevel;

  std::vector<std::string> Texts(const std::vector<LogEntry> &entries) {
    std::vector<std::string> texts;
    for (const LogEntry &entry : entries) {
      texts.push_back(entry.text);
    }
    return texts;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // Los mensajes se conservan en orden de llegada, cada uno con su nivel y un número que no se repite.
  {
    ConsoleLog log;
    EXPECT_TRUE(log.Size() == 0 && log.LastSequence() == 0);
    log.Add(LogLevel::Info, "uno");
    log.Add(LogLevel::Warning, "dos");
    log.Add(LogLevel::Error, "tres");
    const std::vector<LogEntry> all = log.Filtered({});
    EXPECT_TRUE(Texts(all) == (std::vector<std::string>{"uno", "dos", "tres"}));
    EXPECT_TRUE(all[0].level == LogLevel::Info && all[1].level == LogLevel::Warning && all[2].level == LogLevel::Error);
    EXPECT_TRUE(all[0].sequence == 1 && all[1].sequence == 2 && all[2].sequence == 3 && log.LastSequence() == 3);
  }

  // Con la consola llena se descartan los más antiguos; la numeración sigue, así el panel sabe que llegó algo nuevo.
  {
    ConsoleLog log(3);
    for (int i = 1; i <= 5; ++i) {
      log.Add(LogLevel::Info, "mensaje " + std::to_string(i));
    }
    EXPECT_TRUE(log.Size() == 3);
    EXPECT_TRUE(Texts(log.Filtered({})) == (std::vector<std::string>{"mensaje 3", "mensaje 4", "mensaje 5"}));
    EXPECT_TRUE(log.LastSequence() == 5);
    log.Clear();
    EXPECT_TRUE(log.Size() == 0 && log.LastSequence() == 5);
    log.Add(LogLevel::Info, "después de limpiar");
    EXPECT_TRUE(log.Filtered({}).front().sequence == 6);
  }

  // Filtro por nivel mínimo y por texto, sin distinguir mayúsculas.
  {
    ConsoleLog log;
    log.Add(LogLevel::Debug, "detalle interno");
    log.Add(LogLevel::Info, "Editor folder: C:/Users/Autor");
    log.Add(LogLevel::Warning, "Damaged session file, kept as it is");
    log.Add(LogLevel::Error, "The session could not be saved");
    EXPECT_TRUE(log.Filtered({LogLevel::Debug, ""}).size() == 4);
    EXPECT_TRUE(log.Filtered({LogLevel::Info, ""}).size() == 3);
    EXPECT_TRUE(log.Filtered({LogLevel::Warning, ""}).size() == 2);
    EXPECT_TRUE(log.Filtered({LogLevel::Error, ""}).size() == 1);
    EXPECT_TRUE(log.Filtered({LogLevel::Debug, "SESSION"}).size() == 2);
    EXPECT_TRUE(log.Filtered({LogLevel::Error, "session"}).size() == 1);
    EXPECT_TRUE(log.Filtered({LogLevel::Debug, "no está"}).empty());
    EXPECT_TRUE(AeEditor::Matches(LogEntry{1, LogLevel::Info, {}, "Hola"}, ConsoleFilter{LogLevel::Info, "hol"}));
    EXPECT_FALSE(AeEditor::Matches(LogEntry{1, LogLevel::Info, {}, "Hola"}, ConsoleFilter{LogLevel::Warning, ""}));
  }

  // Una línea lleva la hora, el nivel y el texto: es lo que se ve y lo que copia el botón Copiar.
  {
    ConsoleLog log;
    log.Add(LogLevel::Warning, "texto con eñe");
    const std::string line = AeEditor::FormatLine(log.Filtered({}).front());
    EXPECT_TRUE(line.size() > 9 && line[2] == ':' && line[5] == ':' && line[8] == ' ');
    EXPECT_TRUE(line.find("[warning] texto con eñe") == 9);
  }

  // Mientras exista la captura, lo que escriben LOG_INFO y compañía (spdlog) llega a la consola con su nivel.
  {
    const auto log = std::make_shared<ConsoleLog>();
    {
      const AeEditor::ConsoleCapture capture(log);
      spdlog::info("carga {}", 1);
      spdlog::warn("aviso {}", 2);
      spdlog::error("fallo {}", 3);
      spdlog::critical("grave");
      const std::vector<LogEntry> all = log->Filtered({});
      EXPECT_TRUE(Texts(all) == (std::vector<std::string>{"carga 1", "aviso 2", "fallo 3", "grave"}));
      EXPECT_TRUE(all[0].level == LogLevel::Info && all[1].level == LogLevel::Warning && all[2].level == LogLevel::Error && all[3].level == LogLevel::Error);
    }
    spdlog::info("ya sin captura");
    EXPECT_TRUE(log->Size() == 4);

    // Dos capturas seguidas no duplican mensajes: la primera se retiró del registro.
    const AeEditor::ConsoleCapture second(log);
    spdlog::info("una sola vez");
    EXPECT_TRUE(log->Size() == 5);
  }

  // Varios hilos a la vez (los procesos hijos escribirán así): no se pierde ni se repite ningún mensaje.
  {
    ConsoleLog log(10000);
    std::vector<std::thread> writers;
    for (int writer = 0; writer < 4; ++writer) {
      writers.emplace_back([&log, writer] {
        for (int i = 0; i < 500; ++i) {
          log.Add(LogLevel::Info, std::to_string(writer) + ":" + std::to_string(i));
        }
      });
    }
    for (std::thread &writer : writers) {
      writer.join();
    }
    const std::vector<LogEntry> all = log.Filtered({});
    std::set<std::uint64_t> sequences;
    std::set<std::string> texts;
    for (const LogEntry &entry : all) {
      sequences.insert(entry.sequence);
      texts.insert(entry.text);
    }
    EXPECT_TRUE(all.size() == 2000 && sequences.size() == 2000 && texts.size() == 2000);
  }

  return TestSupport::Result();
}
