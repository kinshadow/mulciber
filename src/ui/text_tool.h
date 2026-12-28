#ifndef MULCIBER_UI_TEXT_TOOL_H_
#define MULCIBER_UI_TEXT_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>

#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Puts text on a flat face that is clicked, raised or cut in (ME4). The text becomes a part of the
// object. TextSettings changes it from then on.
class TextTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  Q_PROPERTY(bool cuts READ cuts WRITE setCuts NOTIFY changed)
  // Why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  explicit TextTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool cuts() const { return cuts_; }
  void setCuts(bool value);
  QString problem() const { return problem_; }

  void back() { setActive(false); }
  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  // Adds the text there, and ends.
  void Click(const PickHit& hit);
  // The face, to show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }

 signals:
  void documentChanged();
  void changed();

 private:
  void Forget();
  void UseWaitingClick();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  bool cuts_ = false;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_TEXT_TOOL_H_
