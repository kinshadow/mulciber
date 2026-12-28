#ifndef MULCIBER_UI_TEXT_SETTINGS_H_
#define MULCIBER_UI_TEXT_SETTINGS_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <memory>
#include <optional>

#include "document_model.h"

namespace mulciber {

// The settings of the selected text (PR6, ME4). Changing one makes its solid again, as one undo
// step.
class TextSettings : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Whether one text, or copies of it, is all that is selected.
  Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
  // Setting it over and over is one undo step until endTyping().
  Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)
  Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
  Q_PROPERTY(QString font READ font WRITE setFont NOTIFY changed)
  // Whether the font isn't on this computer. Then the text can only change with another one.
  Q_PROPERTY(bool isFontMissing READ isFontMissing NOTIFY changed)
  Q_PROPERTY(bool isBold READ isBold WRITE setBold NOTIFY changed)
  Q_PROPERTY(bool isItalic READ isItalic WRITE setItalic NOTIFY changed)
  // Whether it lies against a face of an object.
  Q_PROPERTY(bool isOnFace READ isOnFace NOTIFY changed)
  // Standing, or cut into the face.
  Q_PROPERTY(bool isOtherWay READ isOtherWay WRITE setOtherWay NOTIFY changed)
  // A number from TextAlign.
  Q_PROPERTY(int align READ align WRITE setAlign NOTIFY changed)
  // Of a capital letter, in millimeters.
  Q_PROPERTY(double height READ height WRITE setHeight NOTIFY changed)
  Q_PROPERTY(double depth READ depth WRITE setDepth NOTIFY changed)
  // In percent of the height.
  Q_PROPERTY(double letterGap READ letterGap WRITE setLetterGap NOTIFY changed)
  // In percent of what the font wants.
  Q_PROPERTY(double lineDistance READ lineDistance WRITE setLineDistance NOTIFY changed)
  // What is wrong with the last change. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  explicit TextSettings(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool hasText() const { return selected_.has_value(); }
  QString text() const { return QString::fromStdString(shape().text); }
  void setText(const QString& text);
  static QStringList fonts();
  QString font() const { return QString::fromStdString(shape().font); }
  void setFont(const QString& family);
  bool isFontMissing() const;
  bool isBold() const { return shape().is_bold; }
  void setBold(bool value);
  bool isItalic() const { return shape().is_italic; }
  void setItalic(bool value);
  bool isOnFace() const;
  bool isOtherWay() const;
  void setOtherWay(bool value);
  int align() const { return static_cast<int>(shape().align); }
  void setAlign(int align);
  double height() const;
  void setHeight(double millimeters);
  double depth() const;
  void setDepth(double millimeters);
  double letterGap() const { return shape().letter_gap * 100; }
  void setLetterGap(double percent);
  double lineDistance() const { return shape().line_distance * 100; }
  void setLineDistance(double percent);
  QString problem() const { return problem_; }

  // What is typed next is another undo step.
  Q_INVOKABLE void endTyping();

 signals:
  void documentChanged();
  void changed();

 private:
  // Never changes. That of an empty text if none is selected.
  const TextShape& shape() const;
  void Refresh();
  void Change(TextShape shape, bool is_typing = false);
  // Also makes the outlines again.
  void ChangeLetters(TextShape shape, bool is_typing = false);

  QPointer<DocumentModel> document_;
  std::optional<DocumentModel::SelectedText> selected_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_TEXT_SETTINGS_H_
