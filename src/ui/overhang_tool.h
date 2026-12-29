#ifndef MULCIBER_UI_OVERHANG_TOOL_H_
#define MULCIBER_UI_OVERHANG_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <memory>
#include <vector>

#include "core/document/overhang.h"
#include "document_model.h"

namespace mulciber {

// Says how much of each object needs support, while the view marks where (VI7). The angle is in the
// settings. Changes nothing. Goes on while objects are moved, and works in the background.
class OverhangTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A line for each object that has overhangs. Those with the most come first.
  Q_PROPERTY(QStringList lines READ lines NOTIFY changed)
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)

 public:
  struct Entry {
    InstanceId id;
    Overhangs overhangs;
  };

  explicit OverhangTool(QObject* parent = nullptr);
  ~OverhangTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  QStringList lines() const;
  bool isWorking() const { return running_ != nullptr; }

 signals:
  void documentChanged();
  void changed();

 private:
  using Result = std::shared_ptr<const std::vector<Entry>>;

  void Update();
  void StopWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  std::vector<Entry> entries_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OVERHANG_TOOL_H_
