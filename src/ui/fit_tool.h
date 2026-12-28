#ifndef MULCIBER_UI_FIT_TOOL_H_
#define MULCIBER_UI_FIT_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <memory>
#include <optional>
#include <vector>

#include "core/document/fit.h"
#include "document_model.h"

namespace mulciber {

// Shows where objects overlap, or are nearer to each other than a chosen gap (DT15). Changes
// nothing. Goes on while objects are moved, and works in the background.
class FitTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // In millimeters.
  Q_PROPERTY(double gap READ gap WRITE setGap NOTIFY changed)
  // A line for each pair, with overlaps first.
  Q_PROPERTY(QStringList pairs READ pairs NOTIFY changed)
  Q_PROPERTY(int overlapCount READ overlapCount NOTIFY changed)
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // Whether only pairs with something selected are checked.
  Q_PROPERTY(bool isAboutSelection READ isAboutSelection NOTIFY changed)

 public:
  using Surface = std::shared_ptr<const std::vector<Facet>>;

  explicit FitTool(QObject* parent = nullptr);
  ~FitTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  double gap() const { return gap_; }
  void setGap(double millimeters);
  QStringList pairs() const;
  int overlapCount() const;
  bool isWorking() const { return running_ != nullptr; }
  bool isAboutSelection() const { return document_ && !document_->selection().empty(); }

  // To show in the view. Null if there is none.
  const Surface& overlaps() const { return overlaps_; }
  const Surface& near_places() const { return near_; }

 signals:
  void documentChanged();
  void changed();

 private:
  using Result = std::shared_ptr<const std::optional<std::vector<FitPair>>>;

  void Update();
  void StopWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  double gap_ = 0.2;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  std::vector<FitPair> pairs_;              // Without their surfaces.
  Surface overlaps_;
  Surface near_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FIT_TOOL_H_
