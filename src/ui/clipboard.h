#ifndef MULCIBER_UI_CLIPBOARD_H_
#define MULCIBER_UI_CLIPBOARD_H_

#include <QObject>
#include <memory>
#include <utility>

#include "core/document/document.h"

namespace mulciber {

struct CopiedObjects {
  ScenePtr scene;  // What `selection` is about. Null if nothing was copied.
  Selection selection;
  bool is_part = false;  // Only the first part of it, such as a hole.
};

// What was copied. All windows share one, so that objects can go from one to another. Other
// programs don't see it.
class Clipboard : public QObject {
  Q_OBJECT

 public:
  static const std::shared_ptr<Clipboard>& Shared() {
    static const auto shared = std::make_shared<Clipboard>();
    return shared;
  }

  const CopiedObjects& objects() const { return objects_; }
  void Set(CopiedObjects objects) {
    objects_ = std::move(objects);
    emit changed();
  }

 signals:
  void changed();

 private:
  CopiedObjects objects_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_CLIPBOARD_H_
