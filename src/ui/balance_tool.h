#ifndef MULCIBER_UI_BALANCE_TOOL_H_
#define MULCIBER_UI_BALANCE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <memory>
#include <optional>
#include <vector>

#include "core/document/balance.h"
#include "document_model.h"

namespace mulciber {

// Shows the center of mass of what is selected, or of everything, and warns if something would fall
// over (DT17). Changes nothing. Goes on while objects are moved, and works in the background.
class BalanceTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A line for each object. Those that would fall over come first.
  Q_PROPERTY(QStringList lines READ lines NOTIFY changed)
  // How many would fall over by themselves.
  Q_PROPERTY(int fallingCount READ fallingCount NOTIFY changed)
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)

 public:
  struct Entry {
    InstanceId id;
    std::optional<Balance> balance;  // Nothing if the object isn't closed.
  };

  explicit BalanceTool(QObject* parent = nullptr);
  ~BalanceTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  QStringList lines() const;
  int fallingCount() const;
  bool isWorking() const { return running_ != nullptr; }

  const std::vector<Entry>& entries() const { return entries_; }
  double ground() const { return ground_; }

 signals:
  void documentChanged();
  void changed();

 private:
  using Result = std::shared_ptr<const std::vector<Entry>>;

  void Update();
  void StopWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);
  QString Describe(const Entry& entry) const;

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  std::vector<Entry> entries_;
  double ground_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_BALANCE_TOOL_H_
