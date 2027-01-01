#ifndef MULCIBER_UI_EXPORTER_H_
#define MULCIBER_UI_EXPORTER_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration>
#include <filesystem>
#include <memory>
#include <optional>

#include "document_model.h"
#include "plugins/export_file.h"

namespace mulciber {

// Writes the objects of a document to files in other formats, on another thread.
class Exporter : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document MEMBER document_ NOTIFY documentChanged REQUIRED)
  // For choosing a file.
  Q_PROPERTY(QStringList nameFilters READ nameFilters NOTIFY nameFiltersChanged)
  // The file that is being written, or empty.
  Q_PROPERTY(QString fileName READ fileName NOTIFY fileNameChanged)
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

 public:
  explicit Exporter(QObject* parent = nullptr);
  ~Exporter() override;
  Exporter(const Exporter&) = delete;
  Exporter& operator=(const Exporter&) = delete;

  QStringList nameFilters() const;
  QString fileName() const { return file_name_; }
  double progress() const;

  // A name beside the document, in the format that was used last.
  Q_INVOKABLE QUrl suggestedUrl(bool selection_only) const;
  // The number in nameFilters of that format.
  Q_INVOKABLE int lastFilter() const;

  // Writes the selection or everything. The extension tells the format. If it could replace a file
  // that the user hasn't seen, emits replaceQuestion() first.
  Q_INVOKABLE void exportTo(const QUrl& file, bool selection_only);
  // Writes everything to a new file for a slicer: an STL, or a 3MF without the settings of Bambu
  // Studio. Ends with exportedForSlicer() or failed().
  Q_INVOKABLE void exportForSlicer(bool as_stl);
  // Answers replaceQuestion().
  Q_INVOKABLE void continueExport(bool replace);
  Q_INVOKABLE void cancel();

 signals:
  void nameFiltersChanged();
  void documentChanged();
  void fileNameChanged();
  void progressChanged();
  void replaceQuestion(const QString& name);
  // `notice` says what was written, and what the file doesn't have.
  void exported(const QString& notice);
  // `notice` says what the file doesn't have, or is empty.
  void exportedForSlicer(const QUrl& file, const QString& notice);
  void failed(const QString& message);

 private:
  struct Request {
    ScenePtr scene;
    Selection selection;  // Empty for everything.
    std::filesystem::path path;
  };
  using Result = std::variant<ExportReport, ExportError>;

  // Shows that a file is being written.
  void Begin(const std::filesystem::path& path);
  void End();
  void Start(const Request& request);
  void Finish(const std::filesystem::path& path, const Result& result);

  DocumentModel* document_ = nullptr;
  std::optional<Request> unanswered_;
  std::shared_ptr<LoadProgress> progress_;  // Null if nothing is being written.
  QString file_name_;
  QTimer progress_timer_;
  std::string last_extension_ = "stl";
};

}  // namespace mulciber

#endif  // MULCIBER_UI_EXPORTER_H_
