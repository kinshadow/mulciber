#ifndef MULCIBER_UI_TOOL_ICON_H_
#define MULCIBER_UI_TOOL_ICON_H_

#include <QColor>
#include <QQuickPaintedItem>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

namespace mulciber {

// The picture of a command in the toolbar (U9). Drawn from lines, so that it is sharp at every
// size, in the colors of the window. All of them are our own drawings.
class ToolIcon : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  // The ID of an action in core/input/input_map.h, or one of a few others for menus. Draws nothing
  // if there is no picture for it.
  Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed REQUIRED)
  // Of the lines.
  Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
  // Of what the command is about, such as what is left of two shapes.
  Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY changed)

 public:
  explicit ToolIcon(QQuickItem* parent = nullptr);

  QString name() const { return name_; }
  void setName(const QString& name);
  QColor color() const { return color_; }
  void setColor(const QColor& color);
  QColor accent() const { return accent_; }
  void setAccent(const QColor& accent);

  // All that there are.
  Q_INVOKABLE static QStringList names();

  void paint(QPainter* painter) override;

 signals:
  void changed();

 private:
  QString name_;
  QColor color_ = Qt::black;
  QColor accent_ = Qt::blue;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_TOOL_ICON_H_
