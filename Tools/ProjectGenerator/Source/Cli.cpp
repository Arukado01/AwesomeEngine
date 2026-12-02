#include "ProjectGenerator/Cli.h"

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Registry.h"
#include "ProjectGenerator/Text.h"
#include "ProjectGenerator/Trash.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>
#include <ostream>
#include <set>
#include <stdexcept>

namespace AeProject {
  namespace {
    constexpr std::string_view USAGE = R"(usage: ae-project <command> [options]

  list [--all]                        profiles by context and modules (--all adds the planned ones)
  describe --profile <id@version>     everything a profile declares
  describe --module <id>              everything a module declares
  plan --id <ID> --profile <id@version> [create options]
                                      resolve and show the exact paths without writing anything
  create --id <ID> --profile <id@version> [--enable <module>]... [--disable <module>]...
         [--part <Name>]... [--title <text>] [--controls <text>] [--hidden] [--order <n>]
         [--project <name>] [--root <dir>]
                                      publish the four author files, the parts and the descriptor;
                                      --order fixes the menu position, --project names the CMake
                                      project and executable of a new root (default: the ID)
  add-part --id <ID> --part <Name> [--root <dir>]
                                      add a Games/{Include,Source}/<ID>/<Name> pair to a project
  remove --id <ID> [--root <dir>]
                                      retire a project from its root: its descriptor and sources move to
                                      Games/Projects/.ae-trash/<ID>-<time>/; nothing is deleted
  restore --id <ID> [--from <name>] [--root <dir>]
                                      bring a removed project back (the newest copy, or --from <name>);
                                      after an interrupted remove, undo it
  validate [--all | --id <ID>] [--root <dir>]
                                      check descriptors, files, collisions and capabilities
  registry [--root <dir>] [--out <dir>]
                                      write Generated/ProjectRegistry.{h,cpp} (internal build step)

common options: --catalog <Tools/ProjectGenerator folder>  --option NAME=ON|OFF
exit codes: 0 ok, 1 invalid input, 2 conflict (author files kept), 3 file system error
)";

    // Opciones que admite cada comando: de valor único, repetibles e interruptores.
    struct CommandSpec {
      std::string_view name; // comando, por ejemplo "create"
      std::vector<std::string_view> single; // opciones con un único valor
      std::vector<std::string_view> repeated; // opciones que se pueden repetir
      std::vector<std::string_view> flags; // interruptores sin valor
    };

    const std::vector<CommandSpec> &Specs() {
      static const std::vector<CommandSpec> specs = {
          {"list", {"--catalog"}, {}, {"--all"}},
          {"describe", {"--catalog", "--profile", "--module"}, {}, {}},
          {"plan",
           {"--catalog", "--root", "--id", "--profile", "--title", "--controls", "--order", "--project"},
           {"--enable", "--disable", "--part", "--option"},
           {"--hidden"}},
          {"create",
           {"--catalog", "--root", "--id", "--profile", "--title", "--controls", "--order", "--project"},
           {"--enable", "--disable", "--part", "--option"},
           {"--hidden"}},
          {"add-part", {"--catalog", "--root", "--id", "--part"}, {}, {}},
          {"remove", {"--catalog", "--root", "--id"}, {}, {}},
          {"restore", {"--catalog", "--root", "--id", "--from"}, {}, {}},
          {"validate", {"--catalog", "--root", "--id"}, {"--option"}, {"--all"}},
          {"registry", {"--catalog", "--root", "--out"}, {"--option"}, {}},
      };
      return specs;
    }

    // Error de uso: se responde con la ayuda en lugar de con un diagnóstico de archivo.
    class UsageError : public std::runtime_error {
    public:
      using std::runtime_error::runtime_error;
    };

    struct Arguments {
      std::string command; // primer argumento
      std::map<std::string, std::string> single; // opción -> valor
      std::map<std::string, std::vector<std::string>> repeated; // opción -> valores en el orden recibido
      std::set<std::string> flags; // interruptores presentes

      bool Has(const std::string &name) const { return single.contains(name) || flags.contains(name); }
      std::string Value(const std::string &name, const std::string &fallback = "") const {
        const auto found = single.find(name);
        return found == single.end() ? fallback : found->second;
      }
      std::vector<std::string> Values(const std::string &name) const {
        const auto found = repeated.find(name);
        return found == repeated.end() ? std::vector<std::string>{} : found->second;
      }
    };

    template <typename List> bool Lists(const List &list, std::string_view name) {
      return std::ranges::find(list, name) != list.end();
    }

    Arguments Parse(const std::vector<std::string> &raw) {
      Arguments args;
      args.command = raw.front();
      const auto spec = std::ranges::find(Specs(), std::string_view(args.command), &CommandSpec::name);
      if (spec == Specs().end()) {
        throw UsageError("unknown command '" + args.command + "'");
      }
      for (std::size_t i = 1; i < raw.size(); ++i) {
        const std::string &name = raw[i];
        if (Lists(spec->flags, name)) {
          args.flags.insert(name);
          continue;
        }
        const bool single = Lists(spec->single, name);
        if (!single && !Lists(spec->repeated, name)) {
          throw UsageError("'" + name + "' is not an option of '" + args.command + "'");
        }
        if (i + 1 >= raw.size()) {
          throw UsageError(name + " needs a value");
        }
        const std::string &value = raw[++i];
        if (!single) {
          args.repeated[name].push_back(value);
        } else if (!args.single.emplace(name, value).second) {
          throw UsageError(name + " can only be given once");
        }
      }
      return args;
    }

    std::string Join(const std::vector<std::string> &items, std::string_view separator = ", ") {
      std::string text;
      for (const std::string &item : items) {
        text += (text.empty() ? "" : std::string(separator)) + item;
      }
      return text.empty() ? "(none)" : text;
    }

    std::string Pad(const std::string &text, std::size_t width) {
      return text.size() >= width ? text + " " : text + std::string(width - text.size(), ' ');
    }

    std::string Quoted(const std::string &text) { return nlohmann::json(text).dump(); } // escapa saltos y comillas

    std::string Status(bool available, const std::string &phase, std::string_view verb) {
      return available ? "available" : "planned (phase " + phase + "): cannot be " + std::string(verb) + " yet";
    }

    Catalog OpenCatalog(const Arguments &args, const CliDefaults &defaults) {
      return LoadCatalog(args.Has("--catalog") ? Text::PathFromUtf8(args.Value("--catalog")) : defaults.catalog);
    }

    std::filesystem::path Root(const Arguments &args) {
      return args.Has("--root") ? Text::PathFromUtf8(args.Value("--root")) : std::filesystem::current_path();
    }

    // Opciones del build de la herramienta, y encima las que pase el comando (registry las recibe de CMake).
    Options BuildOptions(const Arguments &args, const CliDefaults &defaults, const Catalog &catalog) {
      std::vector<std::string> assignments = defaults.options;
      for (const std::string &assignment : args.Values("--option")) {
        assignments.push_back(assignment);
      }
      std::vector<Problem> problems;
      const Options options = ParseOptions(assignments, catalog, problems);
      ThrowIfAny(problems);
      return options;
    }

    // Lista ordenada y sin repetidos: dos órdenes de --enable producen el mismo descriptor.
    std::vector<std::string> Sorted(std::vector<std::string> values, const std::string &flag) {
      std::ranges::sort(values);
      if (const auto repeated = std::ranges::adjacent_find(values); repeated != values.end()) {
        throw Failure(FailureKind::Invalid, {{"(command line)", flag, "repeats '" + *repeated + "'"}});
      }
      return values;
    }

    Descriptor DescriptorFromArguments(const Arguments &args, const Catalog &catalog) {
      if (!args.Has("--id") || !args.Has("--profile")) {
        throw UsageError(args.command + " needs --id <ID> and --profile <id@version> (see ae-project list)");
      }
      // Los repetidos se avisan aquí con el nombre de la opción; el descriptor lo construye la misma función que usa el editor.
      AuthorRequest request;
      request.id = args.Value("--id");
      request.profile = args.Value("--profile");
      request.enable = Sorted(args.Values("--enable"), "--enable");
      request.disable = Sorted(args.Values("--disable"), "--disable");
      request.parts = Sorted(args.Values("--part"), "--part");
      request.hidden = args.flags.contains("--hidden");
      if (args.Has("--order")) {
        // Solo dígitos: "3", no "3.5" ni "+3"; el rango lo comprueba la validación del descriptor.
        const std::string order = args.Value("--order");
        if (order.empty() || order.size() > 6 || !std::ranges::all_of(order, [](char c) { return c >= '0' && c <= '9'; })) {
          throw Failure(FailureKind::Invalid, {{"(command line)", "--order", "'" + order + "' must be a whole number between 1 and " +
                                                                                 std::to_string(MAX_MENU_ORDER)}});
        }
        request.order = std::stoi(order);
      }
      if (args.Has("--title")) {
        request.title = args.Value("--title");
      }
      if (args.Has("--controls")) {
        request.controls = args.Value("--controls");
      }
      return DescriptorFromRequest(request, catalog);
    }

    int List(const Arguments &args, const CliDefaults &defaults, std::ostream &out) {
      const Catalog catalog = OpenCatalog(args, defaults);
      const bool all = args.flags.contains("--all");
      std::size_t hidden = 0;
      out << "catalog v" << catalog.catalogVersion << ": " << catalog.summary << "\n\nprofiles\n";
      std::map<std::string, std::vector<const Profile *>> contexts;
      for (const auto &[key, profile] : catalog.profiles) {
        contexts[profile.context].push_back(&profile);
      }
      for (const auto &[context, profiles] : contexts) {
        std::string lines;
        for (const Profile *profile : profiles) {
          if (!profile->available && !all) {
            ++hidden;
            continue;
          }
          lines += "    " + Pad(profile->Key(), 22) + Status(profile->available, profile->phase, "selected") + "\n" +
                   "      " + profile->summary + "\n";
        }
        if (!lines.empty()) {
          out << "  " << context << "\n" << lines;
        }
      }
      out << "\nmodules\n";
      for (const auto &[id, module] : catalog.modules) {
        if (!module.available && !all) {
          ++hidden;
          continue;
        }
        out << "  " << Pad(id, 18) << Pad("v" + std::to_string(module.version), 4)
            << Status(module.available, module.phase, "enabled") << "\n      " << module.summary << "\n";
      }
      if (hidden > 0) {
        out << "\n" << hidden << " planned entries hidden; use --all to see them with the phase that publishes them\n";
      }
      return EXIT_OK;
    }

    int Describe(const Arguments &args, const CliDefaults &defaults, std::ostream &out) {
      const Catalog catalog = OpenCatalog(args, defaults);
      const auto named = [&](const std::vector<std::string> &ids) {
        std::vector<std::string> labels;
        for (const std::string &id : ids) {
          const Module *module = catalog.FindModule(id);
          labels.push_back(module && !module->available ? id + " (planned, phase " + module->phase + ")" : id);
        }
        return Join(labels);
      };
      if (args.Has("--profile") == args.Has("--module")) {
        throw UsageError("describe needs exactly one of --profile <id@version> or --module <id>");
      }
      if (args.Has("--profile")) {
        const Profile *profile = catalog.FindProfile(args.Value("--profile"));
        if (!profile) {
          throw Failure(FailureKind::Invalid, {{"(command line)", "--profile", "unknown profile '" + args.Value("--profile") + "'"}});
        }
        out << "profile " << profile->Key() << ": " << Status(profile->available, profile->phase, "selected") << "\n"
            << "  context          " << profile->context << "\n"
            << "  template         " << profile->templateId << "\n"
            << "  required         " << named(profile->required) << "\n"
            << "  defaults         " << named(profile->defaults) << "\n"
            << "  optional         " << named(profile->optional) << "\n"
            << "  summary          " << profile->summary << "\n"
            << "  example          " << profile->example << "\n"
            << "  acceptance test  " << profile->acceptanceTest << "\n";
        return EXIT_OK;
      }
      const Module *module = catalog.FindModule(args.Value("--module"));
      if (!module) {
        throw Failure(FailureKind::Invalid, {{"(command line)", "--module", "unknown module '" + args.Value("--module") + "'"}});
      }
      const Binding *binding = FindBinding(module->binding);
      std::vector<std::string> users;
      for (const auto &[key, profile] : catalog.profiles) {
        for (const auto &[list, label] : {std::pair{&profile.required, "required"}, std::pair{&profile.defaults, "default"},
                                          std::pair{&profile.optional, "optional"}}) {
          if (Lists(*list, module->id)) {
            users.push_back(key + " (" + label + ")");
          }
        }
      }
      out << "module " << module->id << " v" << module->version << ": " << Status(module->available, module->phase, "enabled") << "\n"
          << "  requires         " << named(module->dependencies) << "\n"
          << "  conflicts        " << named(module->conflicts) << "\n"
          << "  build options    " << Join(module->buildOptions) << "\n"
          << "  binding          " << module->binding
          << (binding && !binding->header.empty() ? " (" + std::string(binding->header) + ")" : std::string()) << "\n"
          << "  profiles         " << Join(users) << "\n"
          << "  summary          " << module->summary << "\n"
          << "  example          " << module->example << "\n"
          << "  acceptance test  " << module->acceptanceTest << "\n";
      return EXIT_OK;
    }

    CreateRequest RequestFromArguments(const Arguments &args, const CliDefaults &defaults, const Catalog &catalog) {
      return {Root(args), DescriptorFromArguments(args, catalog), BuildOptions(args, defaults, catalog), args.Value("--project")};
    }

    int Plan(const Arguments &args, const CliDefaults &defaults, std::ostream &out) {
      const Catalog catalog = OpenCatalog(args, defaults);
      const CreateRequest request = RequestFromArguments(args, defaults, catalog);
      const CreatePlan plan = PlanCreate(catalog, request);
      const Descriptor &descriptor = request.descriptor;

      out << "plan for " << descriptor.id << " (profile " << descriptor.profile << ", catalog v" << catalog.catalogVersion
          << ", " << DescribeOptions(request.options) << ")\n\ncapabilities in dependency order\n";
      for (const ResolvedModule &module : plan.resolution.modules) {
        out << "  " << Pad(module.id, 18) << ReasonText(module) << "\n";
      }
      out << "build options: " << Join(plan.resolution.requiredOptions) << "\n";
      if (!plan.resolution.pendingOptions.empty()) {
        out << "pending: this build must be configured with " << Join(plan.resolution.pendingOptions) << " set to ON before create\n";
      }
      out << "\nmenu\n  visible   " << (descriptor.menu.visible ? "yes" : "no (registered by name only)") << "\n"
          << "  order     " << (descriptor.menu.order ? std::to_string(*descriptor.menu.order) : std::string("after the ordered entries, by ID")) << "\n"
          << "  title     " << Quoted(descriptor.menu.title) << "\n"
          << "  controls  " << Quoted(descriptor.menu.controls) << "\n";
      out << "\nproject " << (request.projectName.empty() ? descriptor.id : request.projectName)
          << " (CMake project and executable; only used when the root has no CMakeLists.txt yet)\n";
      out << "\nfiles under " << Text::PathToUtf8(request.root) << "\n";
      for (const FilePlan &entry : plan.files) {
        out << "  " << Pad(FileStatusLabel(entry.status), 11) << entry.file.path
            << (entry.file.role == FileRole::Descriptor ? "  (published last: marks the project complete)"
                : entry.file.role == FileRole::Content  ? "  (content: an existing file is kept as it is)"
                                                         : "")
            << "\n";
      }
      if (plan.complete) {
        out << "\nthe same descriptor is already published: create will not change anything\n";
      } else if (plan.recovering) {
        out << "\nan interrupted create with these options was found: create will publish only the missing files\n";
      }
      for (const Problem &problem : plan.conflicts) {
        out << "conflict: " << Format(problem) << "\n";
      }
      out << "\ndescriptor " << DescriptorPath(descriptor.id) << "\n" << plan.descriptorBytes;
      return plan.conflicts.empty() ? EXIT_OK : EXIT_CONFLICT;
    }

    void PrintReport(std::ostream &out, const std::string &command, const std::string &subject, const PublishReport &report) {
      static const std::map<Outcome, std::string> OUTCOMES = {
          {Outcome::Created, "done"}, {Outcome::Recovered, "recovered an interrupted run"}, {Outcome::Unchanged, "already published, nothing changed"}};
      out << "ae-project " << command << ": " << subject << " " << OUTCOMES.at(report.outcome) << "\n";
      for (const std::string &path : report.published) {
        out << "  published  " << path << "\n";
      }
      for (const std::string &path : report.kept) {
        out << "  kept       " << path << "\n";
      }
    }

    int CommandCreate(const Arguments &args, const CliDefaults &defaults, std::ostream &out, const StepHook &hook) {
      const Catalog catalog = OpenCatalog(args, defaults);
      const CreateRequest request = RequestFromArguments(args, defaults, catalog);
      PrintReport(out, "create", request.descriptor.id, Create(catalog, request, hook));
      return EXIT_OK;
    }

    int CommandAddPart(const Arguments &args, const CliDefaults &defaults, std::ostream &out, const StepHook &hook) {
      if (!args.Has("--id") || !args.Has("--part")) {
        throw UsageError("add-part needs --id <ID> and --part <Name>");
      }
      const Catalog catalog = OpenCatalog(args, defaults);
      const std::string subject = args.Value("--id") + "/" + args.Value("--part");
      PrintReport(out, "add-part", subject, AddPart(catalog, Root(args), args.Value("--id"), args.Value("--part"), hook));
      return EXIT_OK;
    }

    // remove y restore mueven archivos sin borrar ninguno: se dice cuáles y en qué carpeta de .ae-trash quedan o estaban.
    void PrintMoves(std::ostream &out, const std::string &command, const std::string &id, const PublishReport &report) {
      const std::map<Outcome, std::string> outcomes = {
          {Outcome::Created, "done"}, {Outcome::Recovered, command == "remove" ? "finished an interrupted remove" : "undid or finished an interrupted run"},
          {Outcome::Unchanged, "nothing to do"}};
      out << "ae-project " << command << ": " << id << " " << outcomes.at(report.outcome) << " (Games/Projects/.ae-trash/" << report.trash << ")\n";
      for (const std::string &path : report.published) {
        out << "  moved      " << path << "\n";
      }
      for (const std::string &path : report.kept) {
        out << "  in place   " << path << "\n";
      }
    }

    int CommandRemove(const Arguments &args, std::ostream &out, const StepHook &hook) {
      if (!args.Has("--id")) {
        throw UsageError("remove needs --id <ID>");
      }
      PrintMoves(out, "remove", args.Value("--id"), Remove(Root(args), args.Value("--id"), hook));
      return EXIT_OK;
    }

    int CommandRestore(const Arguments &args, std::ostream &out, const StepHook &hook) {
      if (!args.Has("--id")) {
        throw UsageError("restore needs --id <ID>");
      }
      PrintMoves(out, "restore", args.Value("--id"), Restore(Root(args), args.Value("--id"), args.Has("--from") ? args.Value("--from") : std::string(), hook));
      return EXIT_OK;
    }

    int Validate(const Arguments &args, const CliDefaults &defaults, std::ostream &out) {
      if (args.Has("--id") && args.flags.contains("--all")) {
        throw UsageError("validate takes either --all or --id <ID>");
      }
      const Catalog catalog = OpenCatalog(args, defaults);
      const Options options = BuildOptions(args, defaults, catalog);
      const std::filesystem::path root = Root(args);
      std::vector<Problem> problems;
      const ProjectSet set = LoadProjects(catalog, root, options, ResolveMode::Strict, problems);
      std::size_t count = set.projects.size();
      if (args.Has("--id")) {
        const std::string file = DescriptorPath(args.Value("--id"));
        std::erase_if(problems, [&](const Problem &problem) { return problem.file != file; });
        if (!Files::Read(root / Text::PathFromUtf8(file))) {
          problems.push_back({file, "", "does not exist"});
        }
        count = problems.empty() ? 1 : 0;
      }
      ThrowIfAny(problems);
      out << "ae-project validate: " << count << " project(s) valid in " << Text::PathToUtf8(root) << " (catalog v"
          << catalog.catalogVersion << ", " << DescribeOptions(options) << ")\n";
      return EXIT_OK;
    }

    int Registry(const Arguments &args, const CliDefaults &defaults, std::ostream &out, const StepHook &hook) {
      const Catalog catalog = OpenCatalog(args, defaults);
      const std::filesystem::path root = Root(args);
      const std::filesystem::path folder = args.Has("--out") ? Text::PathFromUtf8(args.Value("--out")) : root / "Generated";
      const RegistryReport report = WriteRegistry(catalog, {root, folder, BuildOptions(args, defaults, catalog)}, hook);
      out << "ae-project registry: " << report.projects << " project(s) -> " << Text::PathToUtf8(folder)
          << "; written: " << Join(report.written) << "; unchanged: " << Join(report.unchanged);
      if (!report.removed.empty()) {
        out << "; removed: " << Join(report.removed);
      }
      out << "\n";
      return EXIT_OK;
    }
  } // namespace

  int RunCli(const std::vector<std::string> &arguments, const CliDefaults &defaults, std::ostream &out,
             std::ostream &err, const StepHook &hook) {
    try {
      if (arguments.empty()) {
        err << USAGE;
        return EXIT_INVALID;
      }
      if (arguments.front() == "help" || arguments.front() == "--help" || arguments.front() == "-h") {
        out << USAGE;
        return EXIT_OK;
      }
      const Arguments args = Parse(arguments);
      if (args.command == "list") {
        return List(args, defaults, out);
      }
      if (args.command == "describe") {
        return Describe(args, defaults, out);
      }
      if (args.command == "plan") {
        return Plan(args, defaults, out);
      }
      if (args.command == "create") {
        return CommandCreate(args, defaults, out, hook);
      }
      if (args.command == "add-part") {
        return CommandAddPart(args, defaults, out, hook);
      }
      if (args.command == "validate") {
        return Validate(args, defaults, out);
      }
      if (args.command == "remove") {
        return CommandRemove(args, out, hook);
      }
      if (args.command == "restore") {
        return CommandRestore(args, out, hook);
      }
      return Registry(args, defaults, out, hook);
    } catch (const UsageError &error) {
      err << "ae-project: " << error.what() << "\n\n" << USAGE;
      return EXIT_INVALID;
    } catch (const Failure &failure) {
      const bool conflict = failure.Kind() == FailureKind::Conflict;
      for (const Problem &problem : failure.Problems()) {
        err << (conflict ? "conflict: " : "error: ") << Format(problem) << "\n";
      }
      if (conflict) {
        err << "no author file was overwritten; resolve the conflict and run the command again\n";
      }
      return failure.Kind() == FailureKind::Invalid ? EXIT_INVALID : conflict ? EXIT_CONFLICT : EXIT_IO;
    } catch (const std::exception &error) {
      err << "error: " << error.what() << "\n";
      return EXIT_IO;
    }
  }
} // namespace AeProject
