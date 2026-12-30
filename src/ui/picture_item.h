#ifndef MULCIBER_UI_PICTURE_ITEM_H_
#define MULCIBER_UI_PICTURE_ITEM_H_

#include <QImage>
#include <QQuickPaintedItem>
#include <QVariant>
#include <QtQmlIntegration>

namespace mulciber {

// Shows a QImage, as large as it fits.
class PictureItem : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  // Anything else than a QImage shows nothing.
  Q_PROPERTY(QVariant image READ image WRITE setImage NOTIFY imageChanged)
  Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY imageChanged)

 public:
  explicit PictureItem(QQuickItem* parent = nullptr);

  QVariant image() const { return image_; }
  void setImage(const QVariant& image);
  bool isEmpty() const { return image_.isNull(); }

  void paint(QPainter* painter) override;

 signals:
  void imageChanged();

 private:
  QImage image_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PICTURE_ITEM_H_
