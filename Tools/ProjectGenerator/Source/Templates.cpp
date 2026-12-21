#include "ProjectGenerator/Templates.h"

#include "JsonFields.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <array>
#include <optional>

namespace AeProject {
  namespace {
    // Papeles obligatorios de toda plantilla.
    constexpr std::array<std::string_view, 8> ROLES = {"projectCMake", "projectConfig", "config",     "types",
                                                       "header",       "source",        "partHeader", "partSource"};

    // Evita que Git para Windows pase los JSON a CRLF.
    constexpr std::string_view GIT_ATTRIBUTES = "# Los JSON del proyecto van con finales de línea LF, como los escribe el editor.\n"
                                                "*.json text eol=lf\n";

    using Values = std::vector<std::pair<std::string_view, std::string_view>>;

    // Sustituye marcadores y rechaza cualquier @NOMBRE@ sin valor.
    std::string Fill(std::string_view text, const Values &values, const std::string &file) {
      std::string filled(text);
      for (const auto &[name, value] : values) {
        const std::string marker = "@" + std::string(name) + "@";
        for (std::size_t at = filled.find(marker); at != std::string::npos; at = filled.find(marker, at + value.size())) {
          filled.replace(at, marker.size(), value);
        }
      }
      for (std::size_t at = filled.find('@'); at != std::string::npos; at = filled.find('@', at + 1)) {
        std::size_t end = at + 1;
        while (end < filled.size() && ((filled[end] >= 'A' && filled[end] <= 'Z') || filled[end] == '_')) {
          ++end;
        }
        if (end > at + 1 && end < filled.size() && filled[end] == '@') {
          throw Failure(FailureKind::Invalid, {{file, "", "unknown placeholder " + filled.substr(at, end - at + 1)}});
        }
      }
      return filled;
    }

    std::string TemplateFile(std::string_view key, std::string_view name) {
      return "Templates/" + std::string(key) + "/" + std::string(name);
    }
  } // namespace

  SourcePaths PathsFor(std::string_view id) {
    const std::string name(id);
    return {"Games/Include/Config/" + name + "Config.h", "Games/Include/Types/" + name + "Types.h",
            "Games/Include/" + name + ".h", "Games/Source/" + name + ".cpp"};
  }

  std::pair<std::string, std::string> PartPaths(std::string_view id, std::string_view part) {
    const std::string folder = std::string(id) + "/" + std::string(part);
    return {"Games/Include/" + folder + ".h", "Games/Source/" + folder + ".cpp"};
  }

  std::string DescriptorPath(std::string_view id) { return "Games/Projects/" + std::string(id) + ".json"; }

  Template LoadTemplate(const std::filesystem::path &toolRoot, std::string_view key) {
    Template plate;
    plate.key = key;
    const std::string file = TemplateFile(key, "template.json");
    const std::filesystem::path folder = toolRoot / "Templates" / Text::PathFromUtf8(key);
    std::vector<Problem> problems;

    const auto bytes = Files::Read(folder / "template.json");
    if (!bytes) {
      throw Failure(FailureKind::Invalid, {{file, "", "is missing: the template is not part of this catalog"}});
    }
    const auto json = JsonFields::Parse(*bytes, file, problems);
    if (!json || !json->is_object()) {
      problems.push_back({file, "", "must be a JSON object"});
      throw Failure(FailureKind::Invalid, problems);
    }
    JsonFields::RejectUnknown(*json, {"id", "version", "summary", "defaultControls", "files", "content"}, file, "", problems);
    const auto id = JsonFields::String(*json, "id", true, file, "", problems);
    const auto version = JsonFields::Integer(*json, "version", 1, 1000, file, "", problems);
    if (id && version && *id + "@" + std::to_string(*version) != key) {
      problems.push_back({file, "id", "describes '" + *id + "@" + std::to_string(*version) + "' but lives in '" + plate.key + "'"});
    }
    plate.summary = JsonFields::String(*json, "summary", true, file, "", problems).value_or("");
    plate.defaultControls = JsonFields::String(*json, "defaultControls", true, file, "", problems).value_or("");

    const JsonFields::Json *files = JsonFields::Field(*json, "files", true, file, "", problems);
    if (files && !files->is_object()) {
      problems.push_back({file, "files", "must map each role to a file of the template"});
    } else if (files) {
      for (auto it = files->begin(); it != files->end(); ++it) {
        if (std::ranges::find(ROLES, it.key()) == ROLES.end()) {
          problems.push_back({file, "files." + it.key(), "unknown role"});
        }
      }
      for (const std::string_view role : ROLES) {
        const auto name = JsonFields::String(*files, role, true, file, "files", problems);
        if (!name) {
          continue;
        }
        // Nombre relativo que no sale de la plantilla.
        if (name->empty() || name->find('/') != std::string::npos || name->find('\\') != std::string::npos ||
            name->starts_with(".")) {
          problems.push_back({file, "files." + std::string(role), "must be a file name inside the template folder"});
          continue;
        }
        if (const auto text = Files::Read(folder / Text::PathFromUtf8(*name))) {
          plate.texts.emplace(std::string(role), Text::NormalizeNewlines(*text)); // el checkout puede traer CRLF
        } else {
          problems.push_back({TemplateFile(key, *name), "", "is missing (role '" + std::string(role) + "')"});
        }
      }
    }

    // Contenido opcional, siempre en la carpeta del proyecto.
    if (const JsonFields::Json *content = JsonFields::Field(*json, "content", false, file, "", problems)) {
      if (!content->is_object()) {
        problems.push_back({file, "content", "must map each path under Content/ to a file of the template"});
      } else {
        for (auto it = content->begin(); it != content->end(); ++it) {
          const std::string field = "content." + it.key();
          const std::string path = it.key();
          const std::size_t first = path.find('/');
          if (const std::string problem = Text::RelativePathProblem(path); !problem.empty()) {
            problems.push_back({file, field, "the path " + problem});
            continue;
          }
          // Cada proyecto guarda su contenido en su carpeta de ID.
          if (first == std::string::npos || path.compare(first, 6, "/@ID@/") != 0 || path.size() <= first + 6) {
            problems.push_back({file, field, "must be <type>/@ID@/<file>, inside the project's own folder of Content/"});
            continue;
          }
          const auto name = it.value().is_string() ? std::optional(it.value().get<std::string>()) : std::nullopt;
          if (!name || name->empty() || name->find('/') != std::string::npos || name->find('\\') != std::string::npos ||
              name->starts_with(".")) {
            problems.push_back({file, field, "must name a file inside the template folder"});
            continue;
          }
          if (const auto text = Files::Read(folder / Text::PathFromUtf8(*name))) {
            plate.content.emplace_back(path, Text::NormalizeNewlines(*text));
          } else {
            problems.push_back({TemplateFile(key, *name), "", "is missing (content '" + path + "')"});
          }
        }
      }
    }
    ThrowIfAny(problems);
    return plate;
  }

  void CheckTemplate(const std::filesystem::path &toolRoot, std::string_view key, const std::string &profileFile,
                     std::vector<Problem> &problems) {
    try {
      LoadTemplate(toolRoot, key);
    } catch (const Failure &failure) {
      for (const Problem &problem : failure.Problems()) {
        problems.push_back({profileFile, "template", "template '" + std::string(key) + "' is unusable: " + Format(problem)});
      }
    }
  }

  std::vector<PlannedFile> RenderProject(const Template &plate, const Descriptor &descriptor, std::string_view projectName) {
    const Values values = {{"ID", descriptor.id}, {"PROJECT", projectName}, {"TEMPLATE", plate.key}};
    const auto fill = [&](std::string_view role) {
      return Fill(plate.texts.at(std::string(role)), values, TemplateFile(plate.key, role));
    };
    const SourcePaths paths = PathsFor(descriptor.id);

    // Publica raíz, cabeceras y después las fuentes.
    std::vector<PlannedFile> files = {
        {"CMakeLists.txt", fill("projectCMake"), FileRole::Root},
        {"Content/Config.json", fill("projectConfig"), FileRole::Root},
        {".gitattributes", std::string(GIT_ATTRIBUTES), FileRole::Root},
        {paths.config, fill("config"), FileRole::Header},
        {paths.types, fill("types"), FileRole::Header},
        {paths.header, fill("header"), FileRole::Header},
    };
    for (const std::string &part : descriptor.parts) {
      files.push_back(RenderPart(plate, descriptor.id, part).front());
    }
    files.push_back({paths.source, fill("source"), FileRole::Source});
    for (const std::string &part : descriptor.parts) {
      files.push_back(RenderPart(plate, descriptor.id, part).back());
    }
    // Contenido tras las fuentes y antes del descriptor.
    for (const auto &[path, text] : plate.content) {
      files.push_back({"Content/" + Fill(path, values, TemplateFile(plate.key, "template.json")),
                       Fill(text, values, TemplateFile(plate.key, path)), FileRole::Content});
    }
    return files;
  }

  std::vector<PlannedFile> RenderPart(const Template &plate, std::string_view id, std::string_view part) {
    const Values values = {{"ID", id}, {"PART", part}, {"TEMPLATE", plate.key}};
    const auto [header, source] = PartPaths(id, part);
    return {
        {header, Fill(plate.texts.at("partHeader"), values, TemplateFile(plate.key, "partHeader")), FileRole::Header},
        {source, Fill(plate.texts.at("partSource"), values, TemplateFile(plate.key, "partSource")), FileRole::Source},
    };
  }
} // namespace AeProject
