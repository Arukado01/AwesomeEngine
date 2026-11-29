#include "ProjectGenerator/Diagnostics.h"

#include <utility>

namespace AeProject {
  std::string Format(const Problem &problem) {
    std::string text = problem.file.empty() ? std::string("ae-project") : problem.file;
    if (!problem.field.empty()) {
      text += ": field '" + problem.field + "'";
    }
    return text + ": " + problem.cause;
  }

  namespace {
    // El mensaje de la excepción resume el primer problema; la lista completa viaja aparte.
    std::string Summary(const std::vector<Problem> &problems) {
      if (problems.empty()) {
        return "ae-project failed";
      }
      std::string text = Format(problems.front());
      if (problems.size() > 1) {
        text += " (+" + std::to_string(problems.size() - 1) + " more)";
      }
      return text;
    }
  } // namespace

  Failure::Failure(FailureKind kind, std::vector<Problem> problems)
      : std::runtime_error(Summary(problems)), kind_(kind), problems_(std::move(problems)) {}

  void ThrowIfAny(const std::vector<Problem> &problems, FailureKind kind) {
    if (!problems.empty()) {
      throw Failure(kind, problems);
    }
  }
} // namespace AeProject
