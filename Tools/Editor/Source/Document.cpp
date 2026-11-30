#include "Editor/Document.h"

#include "Editor/Storage.h"
#include "ProjectGenerator/Text.h"

#include <utility>

namespace AeEditor {
  namespace {
    constexpr const char *VERSION_FIELD = "schemaVersion";

    std::string Name(const std::filesystem::path &file) { return AeProject::Text::PathToUtf8(file); }
  } // namespace

  Document::Document(std::filesystem::path file, int schemaVersion) : file_(std::move(file)), schemaVersion_(schemaVersion) {}

  DocumentResult Document::Load(nlohmann::json &data) {
    inspected_ = true;
    Storage::ReadResult read = Storage::Read(file_);
    if (read.status == Storage::ReadStatus::IoError) {
      found_ = DocumentStatus::IoError;
      return {found_, std::move(read.message)};
    }
    if (read.status == Storage::ReadStatus::Missing || read.bytes.empty()) {
      found_ = DocumentStatus::Missing; // un archivo vacío no guarda nada que proteger
      return {found_, {}};
    }

    nlohmann::json parsed;
    try {
      parsed = nlohmann::json::parse(read.bytes);
    } catch (const nlohmann::json::parse_error &cause) {
      found_ = DocumentStatus::Damaged;
      return {found_, Name(file_) + ": not valid JSON (" + cause.what() + ")"};
    }
    if (!parsed.is_object()) {
      found_ = DocumentStatus::Damaged;
      return {found_, Name(file_) + ": expected a JSON object"};
    }
    const auto version = parsed.find(VERSION_FIELD);
    if (version == parsed.end() || !version->is_number_integer() || version->get<long long>() < 1) {
      found_ = DocumentStatus::Damaged;
      return {found_, Name(file_) + ": field '" + VERSION_FIELD + "': missing or not a positive integer"};
    }
    if (version->get<long long>() > schemaVersion_) {
      found_ = DocumentStatus::FutureVersion;
      return {found_, Name(file_) + ": written by a newer editor (schemaVersion " + std::to_string(version->get<long long>()) +
                          ", this editor reads up to " + std::to_string(schemaVersion_) + "); it is left untouched"};
    }

    data = std::move(parsed);
    found_ = DocumentStatus::Ok;
    return {found_, {}};
  }

  DocumentResult Document::Save(nlohmann::json data) {
    if (!inspected_) {
      nlohmann::json ignored;
      (void)Load(ignored); // nunca se sustituye un archivo sin haber mirado antes qué contiene
    }
    if (found_ == DocumentStatus::FutureVersion) {
      return {found_, Name(file_) + ": written by a newer editor; not replaced"};
    }

    std::string notice;
    if (found_ == DocumentStatus::Damaged || found_ == DocumentStatus::IoError) {
      // Lo que no se entiende se conserva con otro nombre: guardar no puede destruir lo que el usuario quizá quiera recuperar.
      std::string error;
      const std::optional<std::filesystem::path> kept = Storage::SetAside(file_, error);
      if (!kept) {
        return {DocumentStatus::IoError, error + "; the unreadable file was not replaced"};
      }
      notice = Name(file_) + ": the unreadable file was kept as " + Name(kept->filename());
    }

    data[VERSION_FIELD] = schemaVersion_;
    // error_handler_t::replace: un texto con bytes que no son UTF-8 no puede impedir guardar el resto.
    std::string error = Storage::Replace(file_, data.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
    if (!error.empty()) {
      return {DocumentStatus::IoError, std::move(error)};
    }
    found_ = DocumentStatus::Ok;
    return {DocumentStatus::Ok, std::move(notice)};
  }
} // namespace AeEditor
