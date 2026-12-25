#ifndef MULCIBER_UI_FORMATTER_H_
#define MULCIBER_UI_FORMATTER_H_

#include <QObject>
#include <QString>
#include <QtQmlIntegration>

namespace mulciber {

// Gives QML access to the formatting functions in core/.
class Formatter : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON

 public:
  using QObject::QObject;

  Q_INVOKABLE static QString duration(qint64 milliseconds);
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FORMATTER_H_
