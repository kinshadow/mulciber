#include "object_pictures.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "background.h"
#include "view_colors.h"

namespace mulciber {
namespace {

// Enough for the largest ones in the list on a screen with twice the usual pixels.
constexpr int kSize = 96;
constexpr int kPauseMs = 80;

Color ToColor(const QColor& color) {
  return {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
          static_cast<std::uint8_t>(color.blue())};
}

PicturedPart Pictured(const Scene& scene, const Part& part, const Matrix4& turned) {
  PicturedPart result{part.mesh, turned * part.transform, {}};
  // As the viewport shows it.
  result.color = part.role == PartRole::kNegative
                     ? ToColor(ViewColors::Of(ViewColor::kHole))
                     : scene.PartColor(part).value_or(ToColor(ViewColors::Of(ViewColor::kObject)));
  if (part.role != PartRole::kNegative && part.surface && !part.surface->empty()) {
    result.surface = part.surface;
    result.filaments = scene.filaments;
  }
  return result;
}

QImage Draw(const std::vector<PicturedPart>& look) {
  const std::vector<std::uint8_t> pixels = DrawPicture(look, kSize);
  QImage image(kSize, kSize, QImage::Format_RGBA8888);
  for (int y = 0; y < kSize; ++y) {
    constexpr std::size_t kLine = std::size_t{kSize} * 4;
    std::memcpy(image.scanLine(y), &pixels[static_cast<std::size_t>(y) * kLine], kLine);
  }
  return image;
}

}  // namespace

ObjectPictures::ObjectPictures(QObject* parent) : QObject(parent) {
  start_timer_.setSingleShot(true);
  start_timer_.setInterval(kPauseMs);
  connect(&start_timer_, &QTimer::timeout, this, &ObjectPictures::DrawNext);
}

void ObjectPictures::Update(const Scene& scene) {
  std::map<Key, PicturePtr> kept;
  for (const Object& object : scene.objects) {
    PicturePtr last;
    std::vector<PicturePtr> last_parts(object.parts.size());
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      // Turned as it is on the plate. Where it is there makes no difference.
      Matrix4 turned = object.instances[i].transform;
      for (std::size_t row = 0; row < 3; ++row) {
        turned.at(row, 3) = 0;
      }
      Look look;
      for (const Part& part : object.parts) {
        // Holes and modifiers aren't printed, but are all that some objects have.
        if (part.role == PartRole::kNormal) {
          look.push_back(Pictured(scene, part, turned));
        }
      }
      if (look.empty()) {
        for (const Part& part : object.parts) {
          look.push_back(Pictured(scene, part, turned));
        }
      }
      last = KeepOrMake({id, std::nullopt}, std::move(look), last);
      kept.emplace(Key{id, std::nullopt}, last);
      // The list has no rows for the parts of others.
      for (std::size_t part = 0; object.parts.size() > 1 && part < object.parts.size(); ++part) {
        PicturePtr& last_part = last_parts[part];
        last_part =
            KeepOrMake({id, part}, {Pictured(scene, object.parts[part], turned)}, last_part);
        kept.emplace(Key{id, part}, last_part);
      }
    }
  }
  pictures_ = std::move(kept);
  if (!waiting_.empty() && !is_drawing_ && !start_timer_.isActive()) {
    start_timer_.start();
  }
}

ObjectPictures::PicturePtr ObjectPictures::KeepOrMake(const Key& key, Look look,
                                                      const PicturePtr& like) {
  if (like && like->look == look) {
    return like;
  }
  const auto known = pictures_.find(key);
  if (known != pictures_.end() && known->second->look == look) {
    return known->second;
  }
  auto picture = std::make_shared<Picture>(
      Picture{std::move(look), known != pictures_.end() ? known->second->image : QImage()});
  waiting_.push_back(picture);
  return picture;
}

void ObjectPictures::DrawNext() {
  PicturePtr next;
  while (!next && !waiting_.empty()) {
    next = waiting_.front().lock();  // Null if it is no longer needed.
    waiting_.pop_front();
  }
  if (!next) {
    return;
  }
  is_drawing_ = true;
  RunInBackground<QImage>(
      this, [look = next->look] { return Draw(look); },
      [this, picture = std::weak_ptr(next)](const QImage& image) {
        is_drawing_ = false;
        if (const PicturePtr found = picture.lock()) {
          found->image = image;
          emit drawn();
        }
        DrawNext();
      });
}

QImage ObjectPictures::Of(const InstanceId& id, std::optional<std::size_t> part) const {
  const auto found = pictures_.find({id, part});
  return found != pictures_.end() ? found->second->image : QImage();
}

}  // namespace mulciber
