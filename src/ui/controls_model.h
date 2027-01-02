#ifndef MULCIBER_UI_CONTROLS_MODEL_H_
#define MULCIBER_UI_CONTROLS_MODEL_H_

#include <QAbstractListModel>
#include <QString>
#include <QVariantList>
#include <QtQmlIntegration>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

// An action in words, such as "Zoom to fit".
QString NameOfAction(std::string_view id);

// Every action with its inputs, for changing them. Only those that fit the search are rows.
class ControlsModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  // Words that must be in the name, the group or an input.
  Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
  // Shows only the action that has this input, unless empty.
  Q_PROPERTY(QString searchedInput READ searchedInput WRITE setSearchedInput NOTIFY searchChanged)
  Q_PROPERTY(int count READ count NOTIFY countChanged)
  // True if any action differs from its default.
  Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY inputsChanged)
  // The sets that there are to start from. Each has "name" and "about".
  Q_PROPERTY(QVariantList presets READ presets CONSTANT)
  // The number of the one that is in use, or -1 if the user has changed something.
  Q_PROPERTY(int preset READ preset NOTIFY inputsChanged)

 public:
  enum Role {
    kAction = Qt::UserRole,
    kName,
    kGroup,
    kInputs,     // A list of {input, text}.
    kIsChanged,  // Differs from the default.
  };

  explicit ControlsModel(QObject* parent = nullptr);

  QString search() const { return search_; }
  void setSearch(const QString& search);
  QString searchedInput() const { return searched_input_; }
  void setSearchedInput(const QString& input);
  int count() const { return static_cast<int>(rows_.size()); }
  static bool hasChanges();
  static QVariantList presets();
  static int preset();

  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  Q_INVOKABLE static QString nameOf(const QString& action);
  // An input in words.
  Q_INVOKABLE static QString textOf(const QString& input);
  // The ID of the action that has an input, or empty.
  Q_INVOKABLE static QString ownerOf(const QString& input, const QString& beside = {});
  // Why an action can't have an input, or empty.
  Q_INVOKABLE static QString problemWith(const QString& action, const QString& input);
  // What can start an action, without held keys: a list of {input, text}.
  Q_INVOKABLE static QVariantList choicesFor(const QString& action);
  // True if it is started by Ctrl, Shift or Alt alone.
  Q_INVOKABLE static bool isWhileHeld(const QString& action);

  // Takes the input from the action that has it, if any.
  Q_INVOKABLE static void add(const QString& action, const QString& input);
  Q_INVOKABLE static void remove(const QString& action, const QString& input);
  // Back to the defaults. Returns what the user should know, or nothing: a default stays with
  // another action if the user gave it to that.
  Q_INVOKABLE static QString reset(const QString& action);
  Q_INVOKABLE static QString resetGroup(const QString& group);
  Q_INVOKABLE static void resetAll();
  // Replaces all inputs.
  Q_INVOKABLE static void usePreset(int number);

 signals:
  void searchChanged();
  void countChanged();
  void inputsChanged();

 private:
  struct Row {
    std::string id;
    QString name;
    QString group;

    friend bool operator==(const Row&, const Row&) = default;
  };

  // Also the tools of the plugins that are in use.
  static std::vector<Row> AllRows();
  void Rebuild();
  std::vector<Row> FindRows() const;
  static QString Reset(const std::vector<std::string>& actions);

  QString search_;
  QString searched_input_;
  std::vector<Row> rows_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_CONTROLS_MODEL_H_
