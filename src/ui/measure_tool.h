#ifndef MULCIBER_UI_MEASURE_TOOL_H_
#define MULCIBER_UI_MEASURE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "core/document/measure.h"
#include "core/geometry/mesh_features.h"
#include "core/view/pick.h"
#include "document_model.h"

namespace mulciber {

// Measures between two things that were clicked, and says how large each is. Changes nothing. What
// was clicked is forgotten when the document changes.
class MeasureTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // What a click is for. A number from Target.
  Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
  // What was clicked, with its size. At most two.
  Q_PROPERTY(QStringList things READ things NOTIFY changed)
  // What was measured between them, and the values with their units.
  Q_PROPERTY(QStringList names READ names NOTIFY changed)
  Q_PROPERTY(QStringList values READ values NOTIFY changed)
  // The shortest distance, or empty.
  Q_PROPERTY(QString distance READ distance NOTIFY changed)
  // Size, volume and surface of what is selected, or empty.
  Q_PROPERTY(QString selectionText READ selectionText NOTIFY changed)
  // True while something is being worked out.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)

 public:
  // The numbers are used in QML.
  enum class Target { kFeatures, kPoints, kObjects };

  explicit MeasureTool(QObject* parent = nullptr);
  ~MeasureTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  bool isActive() const { return is_active_; }
  void setActive(bool active);
  int target() const { return static_cast<int>(target_); }
  void setTarget(int target);
  QStringList things() const;
  QStringList names() const;
  QStringList values() const;
  QString distance() const;
  QString selectionText() const;
  bool isWorking() const { return running_ != nullptr || !waiting_clicks_.empty(); }

  // Forgets what was clicked.
  Q_INVOKABLE void clear();

  // What is under the pointer. Corners and edges within `reach_mm` count too. A third click begins
  // again.
  void Hover(const std::optional<PickHit>& hit, double reach_mm);
  void Click(const PickHit& hit, double reach_mm);

  // To show in the view: what was clicked, and what would be.
  const std::vector<MeasuredThing>& clicked() const { return clicked_; }
  const std::optional<MeasuredThing>& hovered() const { return hovered_; }
  std::optional<NearestPoints> line() const;

 signals:
  void documentChanged();
  void changed();

 private:
  struct Place {
    PickHit hit;
    double reach_mm = 0;
  };
  using Features = std::shared_ptr<const MeshFeatures>;
  using StopFlag = std::shared_ptr<std::atomic<bool>>;

  // Nothing if the mesh was not looked at yet. Then that is started, and FeaturesReady() is called
  // later.
  std::optional<MeasuredThing> ThingAt(const Place& place);
  void FeaturesReady(const MeshPtr& mesh, const Features& features);
  // Those that needn't wait any more, in the order of the clicks.
  void UseWaitingClicks();
  void Add(const MeasuredThing& thing);
  void StartMeasuring();
  void StopMeasuring();
  void DocumentChanged();
  void UpdateAmounts();
  QString Describe(const MeasuredThing& thing) const;
  QString PositionText(const Vec3d& point) const;

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  Target target_ = Target::kFeatures;
  std::map<MeshPtr, Features> features_;  // Null while it is being made.
  std::vector<MeasuredThing> clicked_;    // At most two.
  std::optional<MeasuredThing> hovered_;
  std::optional<Place> hovered_place_;
  std::vector<Place> waiting_clicks_;  // Until the features are ready. The oldest is first.
  StopFlag running_;                   // Null while nothing is being measured.
  std::optional<Measurement> measurement_;
  std::optional<Amounts> amounts_;  // Of the selection.
  bool is_closed_ = true;           // All of what is selected, as far as it is known.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MEASURE_TOOL_H_
