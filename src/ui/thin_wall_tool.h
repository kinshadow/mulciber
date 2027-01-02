#ifndef MULCIBER_UI_THIN_WALL_TOOL_H_
#define MULCIBER_UI_THIN_WALL_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtQmlIntegration>
#include <memory>
#include <vector>

#include "core/document/thin_walls.h"
#include "document_model.h"

namespace mulciber {

// Marks where objects are thinner than a limit, which is in the settings, and says how thin (VI8).
// Changes nothing. Goes on while objects are changed, and works in the background.
class ThinWallTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A line for each object that is too thin somewhere. The thinnest come first.
  Q_PROPERTY(QStringList lines READ lines NOTIFY changed)
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)

 public:
  explicit ThinWallTool(QObject* parent = nullptr);
  ~ThinWallTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  QStringList lines() const;
  bool isWorking() const { return running_ != nullptr; }
  // In the world. Null if there are none.
  const std::shared_ptr<const std::vector<Facet>>& places() const { return places_; }

 signals:
  void documentChanged();
  void changed();

 private:
  struct Entry {
    InstanceId id;
    // What it was found for. Moving an object changes only where it is.
    std::vector<Part> parts;
    Matrix4 turned;
    double limit_mm = 0;
    std::shared_ptr<const ThinWalls> walls;  // Around the object's own origin. Never null.
    Vec3d origin;
  };
  using Entries = std::vector<Entry>;
  using Result = std::shared_ptr<const Entries>;

  void Update();
  void StopWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  double limit_mm_ = 0;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  Result entries_ = std::make_shared<const Entries>();
  std::shared_ptr<const std::vector<Facet>> places_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_THIN_WALL_TOOL_H_
