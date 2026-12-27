#ifndef MULCIBER_UI_PLATE_OPTIONS_H_
#define MULCIBER_UI_PLATE_OPTIONS_H_

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>
#include <optional>
#include <string>
#include <vector>

#include "core/document/printers.h"
#include "document_model.h"

namespace mulciber {

// The size of the plates of a document, the plates that the user has given a name, and the settings
// for how plates are used and shown. Lengths are in millimeters.
class PlateOptions : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Those of common printers, and then the user's own.
  Q_PROPERTY(QStringList names READ names NOTIFY changed)
  // The one with the size of the document's plates, or -1.
  Q_PROPERTY(int current READ current NOTIFY changed)
  Q_PROPERTY(bool isOwn READ isOwn NOTIFY changed)
  Q_PROPERTY(double width READ width NOTIFY changed)
  Q_PROPERTY(double depth READ depth NOTIFY changed)
  Q_PROPERTY(double height READ height NOTIFY changed)
  Q_PROPERTY(bool isRound READ isRound NOTIFY changed)
  // Each has the distances of its front left corner from that of the plate, its width and its
  // depth.
  Q_PROPERTY(QVariantList blockedAreas READ blockedAreas NOTIFY changed)
  // True if new documents have this plate.
  Q_PROPERTY(bool isDefault READ isDefault NOTIFY changed)
  // True if the document is a project with a printer, whose plate it keeps.
  Q_PROPERTY(bool hasPrinter READ hasPrinter NOTIFY changed)
  // True if the plate of that printer is shown.
  Q_PROPERTY(bool showsPrinter READ showsPrinter NOTIFY changed)

  Q_PROPERTY(double margin READ margin WRITE setMargin NOTIFY changed)
  Q_PROPERTY(double gap READ gap WRITE setGap NOTIFY changed)
  Q_PROPERTY(bool addsPlates READ addsPlates WRITE setAddsPlates NOTIFY changed)
  Q_PROPERTY(bool showsGrid READ showsGrid WRITE setShowsGrid NOTIFY changed)
  Q_PROPERTY(double gridStep READ gridStep WRITE setGridStep NOTIFY changed)
  Q_PROPERTY(bool showsNames READ showsNames WRITE setShowsNames NOTIFY changed)
  Q_PROPERTY(bool showsSize READ showsSize WRITE setShowsSize NOTIFY changed)
  Q_PROPERTY(bool showsHeight READ showsHeight WRITE setShowsHeight NOTIFY changed)
  Q_PROPERTY(bool hasColor READ hasColor NOTIFY changed)
  Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)

 public:
  explicit PlateOptions(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  QStringList names() const;
  int current() const;
  bool isOwn() const;
  double width() const { return bed().width_mm; }
  double depth() const { return bed().depth_mm; }
  double height() const { return bed().height_mm; }
  bool isRound() const { return bed().is_round; }
  QVariantList blockedAreas() const;
  bool isDefault() const;
  bool hasPrinter() const;
  bool showsPrinter() const;

  double margin() const { return settings().margin.mm; }
  void setMargin(double value);
  double gap() const { return settings().gap.mm; }
  void setGap(double value);
  bool addsPlates() const { return settings().add_plates; }
  void setAddsPlates(bool value);
  bool showsGrid() const { return settings().show_grid; }
  void setShowsGrid(bool value);
  double gridStep() const { return settings().grid_step.mm; }
  void setGridStep(double value);
  bool showsNames() const { return settings().show_names; }
  void setShowsNames(bool value);
  bool showsSize() const { return settings().show_size; }
  void setShowsSize(bool value);
  bool showsHeight() const { return settings().show_height; }
  void setShowsHeight(bool value);
  bool hasColor() const { return !settings().color.text.empty(); }
  QColor color() const { return QString::fromStdString(settings().color.text); }
  void setColor(const QColor& color);

  // Each of these is an undo step of the document, unless nothing changes. Sizes that no printer
  // could have are ignored.
  Q_INVOKABLE void choose(int index);
  Q_INVOKABLE void setSize(double width, double depth, double height);
  Q_INVOKABLE void setRound(bool is_round);
  Q_INVOKABLE void addArea();
  Q_INVOKABLE void setArea(int index, double left, double front, double width, double depth);
  Q_INVOKABLE void removeArea(int index);
  Q_INVOKABLE void showPrinter();

  // Keeps the document's plate under this name. Replaces an own one with the same name. False if
  // the name can't be used.
  Q_INVOKABLE bool saveAs(const QString& name);
  // Forgets the current one, if it is an own one.
  Q_INVOKABLE void removeOwn();
  Q_INVOKABLE void useAsDefault();
  Q_INVOKABLE void useUsualColor();

 signals:
  void documentChanged();
  void changed();

 private:
  static const PlateSettings& settings();
  const Bed& bed() const;
  void Use(const Bed& bed);
  static std::vector<NamedBed> All();

  QPointer<DocumentModel> document_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PLATE_OPTIONS_H_
