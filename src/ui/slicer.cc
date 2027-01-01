#include "slicer.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "core/profile/command_line.h"
#include "platform/slicer.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcSlicer, "mulciber.slicer")

struct Choice {
  const char* id;
  const char* name;  // Null for the user's own.
  std::optional<KnownSlicer> known;
  // What is known to work.
  SlicerFile file;
};

// PrusaSlicer makes solid bodies of the holes in a project. Cura does too, and puts the objects of
// a plain 3MF file beside its plate.
constexpr std::array kChoices = {
    Choice{"bambustudio", "Bambu Studio", KnownSlicer::kBambuStudio, SlicerFile::kProject},
    Choice{"orcaslicer", "OrcaSlicer", KnownSlicer::kOrcaSlicer, SlicerFile::kProject},
    Choice{"prusaslicer", "PrusaSlicer", KnownSlicer::kPrusaSlicer, SlicerFile::kPlain3mf},
    Choice{"cura", "UltiMaker Cura", KnownSlicer::kCura, SlicerFile::kStl},
    // Many others are made from Bambu Studio or OrcaSlicer.
    Choice{kOwnSlicer, nullptr, std::nullopt, SlicerFile::kProject}};

QString ToQString(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.u16string());
}

const SlicerSettings& Chosen() { return UserSettings::Instance().settings().slicer; }

std::pair<std::string, std::string> KeyOf(const Choice& choice) {
  return {std::string(SystemName()), choice.id};
}

SlicerCommand CommandOf(const Choice& choice) {
  const auto found = Chosen().commands.find(KeyOf(choice));
  return found != Chosen().commands.end() ? found->second : SlicerCommand();
}

const Choice& Current() {
  for (const Choice& choice : kChoices) {
    if (Chosen().use.text == choice.id) {
      return choice;
    }
  }
  // Nothing was chosen, or something that only a later version knows.
  return CommandOf(kChoices.back()).line.empty() ? kChoices.front() : kChoices.back();
}

QString UsualLine(const Choice& choice) {
  const auto found = choice.known ? FindSlicer(*choice.known) : std::nullopt;
  return found ? QString::fromStdString(
                     CommandLineFor(QDir::toNativeSeparators(ToQString(*found)).toStdString()))
               : QString();
}

QString LineOf(const Choice& choice) {
  const std::string line = CommandOf(choice).line;
  return line.empty() ? UsualLine(choice) : QString::fromStdString(line);
}

// The file of a program, or empty. A name without a folder is looked for where the system looks
// for programs, which isn't the folder of a model.
QString FindProgram(const std::string& name) {
  const QString program = QString::fromStdString(name);
  if (QFileInfo(program).isAbsolute()) {
    return QFileInfo::exists(program) ? program : QString();
  }
  return QStandardPaths::findExecutable(program);
}

// What to start, or why that can't be done.
std::variant<CommandLine, QString> ReadyToStart(const Choice& choice) {
  const QString line = LineOf(choice);
  if (line.isEmpty()) {
    return choice.known ? Slicer::tr("%1 wasn't found. Install it, or choose its program.")
                              .arg(Slicer::name())
                        : Slicer::tr("Choose a program, or type a command line.");
  }
  auto read = ReadCommandLine(line.toStdString());
  if (const auto* const problem = std::get_if<CommandLineProblem>(&read)) {
    switch (*problem) {
      case CommandLineProblem::kEmpty:
        return Slicer::tr("The command line has to begin with a program.");
      case CommandLineProblem::kOpenQuote:
        return Slicer::tr("A quotation mark is missing in the command line.");
      case CommandLineProblem::kNoFile:
        return Slicer::tr("{file} is missing in the command line. It stands for the model.");
      case CommandLineProblem::kFileIsProgram:
        return Slicer::tr("The command line has to begin with a program, not with {file}.");
      case CommandLineProblem::kStartsAShell:
        break;
    }
    return Slicer::tr(
        "Shells and batch files can't be used, since they could take the name of a model for a "
        "command. Choose the program itself.");
  }
  auto& command = std::get<CommandLine>(read);
  const QString program = FindProgram(command.program);
  if (program.isEmpty()) {
    return Slicer::tr("“%1” wasn't found.").arg(QString::fromStdString(command.program));
  }
  // Windows also finds files that are for a shell.
  if (StartsAShell(program.toStdString())) {
    return Slicer::tr("“%1” is for a shell. Choose the program itself.").arg(program);
  }
  command.program = program.toStdString();
  return command;
}

void Change(const SlicerCommand& command) {
  SlicerSettings settings = Chosen();
  const auto key = KeyOf(Current());
  if (command == SlicerCommand()) {
    settings.commands.erase(key);
  } else {
    settings.commands.insert_or_assign(key, command);
  }
  UserSettings::Instance().SetSlicer(settings);
}

}  // namespace

Slicer::Slicer(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &Slicer::changed);
}

QString Slicer::name() {
  const Choice& choice = Current();
  if (choice.name != nullptr) {
    return choice.name;
  }
  if (const QString own = ownName(); !own.isEmpty()) {
    return own;
  }
  const auto read = ReadCommandLine(LineOf(choice).toStdString());
  const auto* const command = std::get_if<CommandLine>(&read);
  const QString file =
      command != nullptr
          ? QFileInfo(QDir::fromNativeSeparators(QString::fromStdString(command->program)))
                .completeBaseName()
          : QString();
  return file.isEmpty() ? tr("the slicer") : file;
}

QStringList Slicer::choices() {
  QStringList result;
  for (const Choice& choice : kChoices) {
    if (choice.name == nullptr) {
      result.append(tr("Other program"));
    } else {
      result.append(LineOf(choice).isEmpty() ? tr("%1 (not found)").arg(choice.name)
                                             : QString(choice.name));
    }
  }
  return result;
}

int Slicer::current() { return static_cast<int>(&Current() - kChoices.data()); }

void Slicer::setCurrent(int index) {
  if (index >= 0 && static_cast<std::size_t>(index) < kChoices.size()) {
    SlicerSettings settings = Chosen();
    settings.use = {kChoices.at(static_cast<std::size_t>(index)).id};
    UserSettings::Instance().SetSlicer(settings);
  }
}

bool Slicer::isOwn() { return !Current().known; }

QString Slicer::ownName() {
  // It may come from someone else's profile.
  return QString::fromStdString(Chosen().own_name.text).simplified();
}

void Slicer::setOwnName(const QString& name) {
  constexpr qsizetype kMaxLength = 40;
  SlicerSettings settings = Chosen();
  settings.own_name = {name.simplified().left(kMaxLength).toStdString()};
  UserSettings::Instance().SetSlicer(settings);
}

QString Slicer::commandLine() { return LineOf(Current()); }

void Slicer::setCommandLine(const QString& line) {
  const QString wanted = line.trimmed();
  if (wanted != commandLine()) {
    SlicerCommand command = CommandOf(Current());
    // The usual one isn't kept, since the program may move with its next version.
    command.line = wanted == UsualLine(Current()) ? std::string() : wanted.toStdString();
    Change(command);
  }
}

QString Slicer::problem() {
  const auto ready = ReadyToStart(Current());
  const auto* const problem = std::get_if<QString>(&ready);
  return problem != nullptr ? *problem : QString();
}

Slicer::File Slicer::file() {
  return static_cast<File>(CommandOf(Current()).file.value_or(Current().file));
}

void Slicer::setFile(File file) {
  const auto wanted = static_cast<SlicerFile>(file);
  SlicerCommand command = CommandOf(Current());
  command.file = wanted == Current().file ? std::nullopt : std::optional(wanted);
  Change(command);
}

QString Slicer::fileNote() {
  const Choice& choice = Current();
  switch (file()) {
    case Project:
      if (choice.file != SlicerFile::kProject) {
        return tr("%1 doesn't know the settings of Bambu Studio. Holes that aren't cut become "
                  "solid there.")
            .arg(name());
      }
      return choice.known == KnownSlicer::kBambuStudio
                 ? QString()
                 : tr("The saved file, with the settings that it has for Bambu Studio.");
    case Plain3mf:
      return choice.known == KnownSlicer::kCura
                 ? tr("%1 may put the objects beside its plate.").arg(name())
                 : tr("Objects with their colors, and with holes cut.");
    case Stl:
      break;
  }
  return tr("All objects as one, without colors, and with holes cut.");
}

bool Slicer::isChanged() { return CommandOf(Current()) != SlicerCommand(); }

void Slicer::chooseProgram(const QUrl& program) {
  if (program.isLocalFile()) {
    QString path = program.toLocalFile();
    // A folder, such as an app on macOS, may end with a separator.
    while (path.size() > 1 && path.endsWith('/')) {
      path.chop(1);
    }
    setCommandLine(
        QString::fromStdString(CommandLineFor(QDir::toNativeSeparators(path).toStdString())));
  }
}

void Slicer::reset() { Change({}); }

bool Slicer::open(const QUrl& file) {
  const auto ready = ReadyToStart(Current());
  const auto* const command = std::get_if<CommandLine>(&ready);
  if (command == nullptr || !file.isLocalFile()) {
    return false;
  }
  const CommandLine whole =
      WithFile(*command, QDir::toNativeSeparators(file.toLocalFile()).toStdString());
  QStringList arguments;
  for (const std::string& argument : whole.arguments) {
    arguments.append(QString::fromStdString(argument));
  }
  const bool is_started = QProcess::startDetached(QString::fromStdString(whole.program), arguments);
  qCInfo(lcSlicer) << "opened the file in the slicer, started" << is_started;
  return is_started;
}

}  // namespace mulciber
