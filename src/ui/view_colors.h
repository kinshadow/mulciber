#ifndef MULCIBER_UI_VIEW_COLORS_H_
#define MULCIBER_UI_VIEW_COLORS_H_

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

#include "core/profile/settings.h"
#include "core/view/view_colors.h"

class QJSEngine;
class QQmlEngine;

namespace mulciber {

struct ViewColorItem {
  Q_GADGET
  QML_VALUE_TYPE(viewColorItem)
  Q_PROPERTY(QString name MEMBER name CONSTANT)
  Q_PROPERTY(QColor color MEMBER color CONSTANT)
  // Or else the usual one.
  Q_PROPERTY(bool isOwn MEMBER is_own CONSTANT)
  // Where it can hardly be seen, or empty (U20).
  Q_PROPERTY(QString warning MEMBER warning CONSTANT)

 public:
  QString name;
  QColor color;
  bool is_own = false;
  QString warning;
};

// The colors of the view (U19): the user's own, or the usual ones. Some of those follow the
// system. Changes are for the look that is shown, light or dark.
class ViewColors : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QColor selection READ selection NOTIFY changed)
  Q_PROPERTY(QColor object READ object NOTIFY changed)
  Q_PROPERTY(QColor unpainted READ unpainted NOTIFY changed)
  Q_PROPERTY(QColor background READ background NOTIFY changed)
  Q_PROPERTY(QColor grid READ grid NOTIFY changed)
  Q_PROPERTY(QColor xAxis READ xAxis NOTIFY changed)
  Q_PROPERTY(QColor yAxis READ yAxis NOTIFY changed)
  Q_PROPERTY(QColor zAxis READ zAxis NOTIFY changed)
  Q_PROPERTY(QColor cut READ cut NOTIFY changed)
  Q_PROPERTY(QColor hole READ hole NOTIFY changed)
  Q_PROPERTY(QColor overhang READ overhang NOTIFY changed)
  Q_PROPERTY(QColor opening READ opening NOTIFY changed)
  Q_PROPERTY(QColor sharedEdge READ sharedEdge NOTIFY changed)
  Q_PROPERTY(QColor crossing READ crossing NOTIFY changed)
  Q_PROPERTY(QColor repaired READ repaired NOTIFY changed)
  // For what is written on the background, or marks something there.
  Q_PROPERTY(QColor ink READ ink NOTIFY changed)
  Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
  // In the order of ViewColor.
  Q_PROPERTY(QList<mulciber::ViewColorItem> items READ items NOTIFY changed)
  Q_PROPERTY(bool hasOwn READ hasOwn NOTIFY changed)  // In either look.
  // The names of the sets for people who can't see all colors.
  Q_PROPERTY(QStringList sets READ sets CONSTANT)

 public:
  static ViewColors& Instance();
  static ViewColors* create(QQmlEngine* engine, QJSEngine* script_engine);

  QColor selection() const { return Of(ViewColor::kSelection); }
  QColor object() const { return Of(ViewColor::kObject); }
  QColor unpainted() const { return Of(ViewColor::kUnpainted); }
  QColor background() const { return Of(ViewColor::kBackground); }
  QColor grid() const { return Of(ViewColor::kGrid); }
  QColor xAxis() const { return Of(ViewColor::kXAxis); }
  QColor yAxis() const { return Of(ViewColor::kYAxis); }
  QColor zAxis() const { return Of(ViewColor::kZAxis); }
  QColor cut() const { return Of(ViewColor::kCut); }
  QColor hole() const { return Of(ViewColor::kHole); }
  QColor overhang() const { return Of(ViewColor::kOverhang); }
  QColor opening() const { return Of(ViewColor::kOpening); }
  QColor sharedEdge() const { return Of(ViewColor::kSharedEdge); }
  QColor crossing() const { return Of(ViewColor::kCrossing); }
  QColor repaired() const { return Of(ViewColor::kRepaired); }
  QColor ink() const;
  static bool isDark();
  QList<ViewColorItem> items() const;
  static bool hasOwn();
  static QStringList sets();

  static QString NameOf(ViewColor color);
  static QColor Of(ViewColor color);

  Q_INVOKABLE static void change(int index, const QColor& color);
  // Back to the usual one.
  Q_INVOKABLE static void reset(int index);
  // The next two are for light and dark.
  Q_INVOKABLE static void resetAll();
  Q_INVOKABLE static void useSet(int index);

  bool eventFilter(QObject* watched, QEvent* event) override;

 signals:
  void changed();

 private:
  explicit ViewColors(QObject* parent);

  ViewColorSettings shown_;  // At the last change.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEW_COLORS_H_
