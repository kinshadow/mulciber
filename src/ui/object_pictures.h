#ifndef MULCIBER_UI_OBJECT_PICTURES_H_
#define MULCIBER_UI_OBJECT_PICTURES_H_

#include <QImage>
#include <QObject>
#include <QTimer>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/document/document.h"
#include "core/view/picture.h"

namespace mulciber {

// Small pictures of objects and their parts, for the object list (SE7). They are drawn in the
// background, one after the other, so that large models hold nothing up.
class ObjectPictures : public QObject {
  Q_OBJECT

 public:
  explicit ObjectPictures(QObject* parent = nullptr);

  // Starts drawing what looks different than before, and forgets what is gone.
  void Update(const Scene& scene);

  // Of a copy, or of one part of it. The one from before a change until the new one is there. Null
  // if there is none yet.
  QImage Of(const InstanceId& id, std::optional<std::size_t> part) const;

 signals:
  void drawn();

 private:
  using Look = std::vector<PicturedPart>;
  using Key = std::pair<InstanceId, std::optional<std::size_t>>;
  struct Picture {
    Look look;
    QImage image;
  };
  using PicturePtr = std::shared_ptr<Picture>;

  // `like` can be null, or a picture that may look the same.
  PicturePtr KeepOrMake(const Key& key, Look look, const PicturePtr& like);
  void DrawNext();

  std::map<Key, PicturePtr> pictures_;
  std::deque<std::weak_ptr<Picture>> waiting_;
  bool is_drawing_ = false;
  QTimer start_timer_;  // So that dragging and typing don't cause a picture for every step.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OBJECT_PICTURES_H_
