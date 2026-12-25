#ifndef MULCIBER_UI_DOCUMENT_MODEL_H_
#define MULCIBER_UI_DOCUMENT_MODEL_H_

#include <QObject>
#include <QString>
#include <QtQmlIntegration>

#include "core/document/document.h"

namespace mulciber {

// Gives QML access to a document.
class DocumentModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(int objectCount READ objectCount NOTIFY changed)
  Q_PROPERTY(qint64 triangleCount READ triangleCount NOTIFY changed)
  // The names of the steps, such as "Add Box", or empty if there is none.
  Q_PROPERTY(QString undoName READ undoName NOTIFY changed)
  Q_PROPERTY(QString redoName READ redoName NOTIFY changed)

 public:
  using QObject::QObject;

  const ScenePtr& scene() const { return document_.scene(); }
  int objectCount() const;
  qint64 triangleCount() const;
  QString undoName() const;
  QString redoName() const;

  // Adds a 20 mm cube to the right of what is there.
  Q_INVOKABLE void addBox();
  // Adds a sphere with about this many triangles. For measuring speed.
  Q_INVOKABLE void addTestSphere(int triangles);
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();

 signals:
  void changed();

 private:
  void Add(const QString& name, MeshPtr mesh);

  Document document_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_DOCUMENT_MODEL_H_
