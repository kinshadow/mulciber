#ifndef MULCIBER_UI_DOCUMENT_MODEL_H_
#define MULCIBER_UI_DOCUMENT_MODEL_H_

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "clipboard.h"
#include "core/document/arrange.h"
#include "core/document/document.h"
#include "core/document/plates.h"
#include "core/io/project_index.h"
#include "core/io/project_reader.h"
#include "core/io/project_writer.h"
#include "mesh_checker.h"
#include "plate_checker.h"
#include "plugins.h"
#include "plugins/import_file.h"
#include "plugins/plugin_list.h"
#include "recovery_folder.h"

namespace mulciber {

// Gives QML access to a document.
class DocumentModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(int objectCount READ objectCount NOTIFY changed)
  Q_PROPERTY(qint64 triangleCount READ triangleCount NOTIFY changed)
  // The width and depth of each plate, in millimeters.
  Q_PROPERTY(QSizeF plateSize READ plateSize NOTIFY changed)
  // The names of the steps, such as "Add Box", or empty if there is none.
  Q_PROPERTY(QString undoName READ undoName NOTIFY changed)
  Q_PROPERTY(QString redoName READ redoName NOTIFY changed)
  // The name of the open file without its folder, or empty.
  Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
  // Empty if there is no file yet.
  Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY changed)
  // For the title. The name of the open file, or of the one that the objects were imported from.
  // May be empty.
  Q_PROPERTY(QString displayName READ displayName NOTIFY changed)
  // Where to save at first. Empty if nothing fits.
  Q_PROPERTY(QUrl suggestedUrl READ suggestedUrl NOTIFY changed)
  Q_PROPERTY(int plateCount READ plateCount NOTIFY changed)
  // How much of each is covered, from 0 to 1. Found in the background, so it can be a little late.
  Q_PROPERTY(QList<double> plateUsage READ plateUsage NOTIFY platesChecked)
  // False if there are as many as Bambu Studio can have.
  Q_PROPERTY(bool canAddPlate READ canAddPlate NOTIFY changed)
  // True if another program changed the open file, until open(), keepVersion() or replaceFile().
  Q_PROPERTY(bool wasChangedOutside READ wasChangedOutside NOTIFY outsideChangeFound)
  // What the objects were imported from, if openAgain() can read it in another way. Otherwise
  // empty.
  Q_PROPERTY(QUrl importedFile READ importedFile NOTIFY changed)
  // How it was read. The largest side is in the unit of the file.
  Q_PROPERTY(double importedUnit READ importedUnit NOTIFY changed)
  Q_PROPERTY(int importedUp READ importedUp NOTIFY changed)
  Q_PROPERTY(double importedSize READ importedSize NOTIFY changed)
  // For choosing a file to open.
  Q_PROPERTY(QStringList nameFilters READ nameFilters NOTIFY pluginsChanged)
  // The largest side of the files that unitNeeded() was about, in their own units.
  Q_PROPERTY(double unitlessSize READ unitlessSize NOTIFY unitNeeded)
  // True if closing the document would lose something.
  Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY changed)
  // False if there is nothing to save.
  Q_PROPERTY(bool canSave READ canSave NOTIFY changed)
  // The name of the file that is being saved, or empty.
  Q_PROPERTY(QString savingName READ savingName NOTIFY savingNameChanged)
  // The name of the file that is being opened, or empty.
  Q_PROPERTY(QString loadingName READ loadingName NOTIFY loadingNameChanged)
  Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
  // Of the selection, along x, y and z in millimeters: the middle, except that the height is that
  // of the lowest point. Measured from the corner of its plate. Empty if nothing is selected.
  Q_PROPERTY(QList<double> selectionPosition READ selectionPosition NOTIFY selectionBoundsChanged)
  // Along the axes that are used.
  Q_PROPERTY(QList<double> selectionSize READ selectionSize NOTIFY selectionBoundsChanged)
  // What turning and scaling goes around. A number from mulciber::Pivot.
  Q_PROPERTY(int pivot READ pivot WRITE setPivot NOTIFY arrangeOptionsChanged)
  // True if numbers are measured from origin(), and false if from the corner of a plate.
  Q_PROPERTY(bool measuresFromOrigin READ IsDesign NOTIFY originChanged)
  // True if the user chose a point for it.
  // Whether new shapes, positions and the grid are on a work plane.
  Q_PROPERTY(bool hasWorkPlane READ hasWorkPlane NOTIFY originChanged)
  Q_PROPERTY(bool hasPlacedOrigin READ hasPlacedOrigin NOTIFY originChanged)
  // Whether objects are changed along their own axes, rather than those of the plate.
  Q_PROPERTY(
      bool usesObjectAxes READ usesObjectAxes WRITE setUsesObjectAxes NOTIFY arrangeOptionsChanged)
  // The settings of the selected object if it is a primitive, whose mesh is made from them. The
  // shape is a number from mulciber::PrimitiveShape, or -1.
  Q_PROPERTY(int primitiveShape READ primitiveShape NOTIFY primitiveChanged)
  // As large as the object really is, if it was scaled: along its own x, y and z, in millimeters.
  Q_PROPERTY(QList<double> primitiveSize READ primitiveSize NOTIFY primitiveChanged)
  // 0 if the shape has no wall.
  Q_PROPERTY(double primitiveWall READ primitiveWall NOTIFY primitiveChanged)
  // How smooth it is, or 0 if it isn't round.
  Q_PROPERTY(int primitiveSides READ primitiveSides NOTIFY primitiveChanged)
  // The role of the selected part, a number from mulciber::PartRole, or -1 if whole objects are
  // selected.
  Q_PROPERTY(int selectedPartRole READ selectedPartRole NOTIFY selectedShapesChanged)
  // True if insertHole() can add a hole: one object is selected, or one of its parts.
  // Whether what is selected was drawn, and can be changed.
  Q_PROPERTY(bool hasOutline READ hasOutline NOTIFY selectedShapesChanged)
  Q_PROPERTY(bool canInsertHole READ canInsertHole NOTIFY selectedShapesChanged)
  // True if a selected object has holes that aren't cut yet.
  Q_PROPERTY(bool hasHoles READ hasHoles NOTIFY selectedShapesChanged)
  // True if a selected object can be taken apart into its parts.
  Q_PROPERTY(bool canUngroup READ canUngroup NOTIFY selectedShapesChanged)
  // True while only some objects are shown. See isolateSelection().
  Q_PROPERTY(bool isIsolated READ isIsolated NOTIFY isolationChanged)
  Q_PROPERTY(bool hasHidden READ hasHidden NOTIFY changed)
  Q_PROPERTY(bool hasLocked READ hasLocked NOTIFY changed)
  // True if something was copied or cut.
  Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
  Q_PROPERTY(double loadingProgress READ loadingProgress NOTIFY loadingProgressChanged)

 public:
  explicit DocumentModel(QObject* parent = nullptr);
  ~DocumentModel() override;

  // Keeps recovery copies in this folder. The first is made `delay` after a change. Without this
  // call, there are none.
  static void UseRecovery(std::filesystem::path folder,
                          std::chrono::milliseconds delay = std::chrono::seconds(10));

  const ScenePtr& scene() const { return document_.scene(); }
  // As they were when the project was opened or saved last.
  std::vector<Color> SavedFilaments() const;
  // Changes when the user turns plugins on or off, or installs them.
  static const PluginList& plugins() { return *Plugins::Instance().list(); }
  static const PluginListPtr& shared_plugins() { return Plugins::Instance().list(); }
  int objectCount() const;
  qint64 triangleCount() const;
  QSizeF plateSize() const { return {scene()->bed.width_mm, scene()->bed.depth_mm}; }

  // Copies that no longer exist, or are hidden or locked, are taken out. Not part of undo.
  const Selection& selection() const { return selection_; }
  // The same, in the order in which they were selected.
  const std::vector<InstanceId>& selection_order() const { return selection_order_; }
  int selectedCount() const { return static_cast<int>(selection_.size()); }
  void SetSelection(Selection selection);
  // Selects one part of an object, which can then be arranged, copied and deleted by itself, in all
  // copies of the object. selection() is the copy. If the object has only that part, or a locked
  // copy, the whole object is selected.
  void SelectPart(const InstanceId& instance, std::size_t part);
  const std::optional<std::size_t>& selected_part() const { return selected_part_; }
  int selectedPartRole() const;
  // The scene, but if a part is selected, its object has only that. So what is done to selection()
  // in this scene is done to the part.
  const ScenePtr& arranged_scene() const { return arranged_scene_ ? arranged_scene_ : scene(); }
  // The scene after a change to selection() in arranged_scene().
  std::optional<Scene> WithArranged(Scene arranged) const;
  void ToggleSelected(const InstanceId& instance);
  Q_INVOKABLE void selectAll();
  // Selects what isn't selected, and nothing else.
  Q_INVOKABLE void invertSelection();
  Q_INVOKABLE void clearSelection();
  bool canInsertHole() const;
  bool hasHoles() const;

  // The exact bounds of the selection in the world.
  const std::optional<Bounds>& selection_bounds() const { return selection_bounds_; }
  QList<double> selectionPosition() const;
  QList<double> selectionSize() const;

  // Each of these is one undo step. They do nothing if nothing is selected, or if the result would
  // be the same or of no use. `axis` is 0 for x, 1 for y and 2 for z.
  // `change` is in the world, and `name` is for the undo menu.
  void TransformSelection(const Matrix4& change, const QString& name);
  // Changes the objects in `frames`, each in its own one.
  void TransformInFrames(const Frames& frames, const Matrix4& change, const QString& name);
  // Moves the selection so that selectionPosition has this value.
  Q_INVOKABLE void moveSelectionTo(int axis, double millimeters);
  Q_INVOKABLE void rotateSelection(int axis, double degrees);
  // With `proportional`, all axes are scaled alike.
  Q_INVOKABLE void scaleSelection(int axis, double factor, bool proportional);
  Q_INVOKABLE void mirrorSelection(int axis);
  Q_INVOKABLE void settleSelection();
  // Lines up what is selected with what was selected first. `side` is a number from AlignSide.
  Q_INVOKABLE void alignSelection(int axis, int side);
  Q_INVOKABLE void spaceSelectionEvenly(int axis);
  // Moves the selection until it touches something, or else emits arranged() with the reason.
  void PushSelection(const Vec3d& direction);
  // Makes what a tool has shown the document, as one undo step. The selection stays.
  void CommitPreview(const QString& name, const Scene& scene) { Commit(name, scene); }
  // Spreads the selection, or everything if nothing is selected, over the plates. Adds plates if
  // they are needed.
  Q_INVOKABLE void arrangeOnPlates();
  Q_INVOKABLE void addPlate();
  // Counts from 0, and removes everything on the plate too. Emits arranged() with the reason if
  // that isn't possible.
  Q_INVOKABLE void removePlate(int plate);
  // Plates count from 0.
  Q_INVOKABLE void moveSelectionToPlate(int plate);
  // Turns an object so that a face lies on the plate, and selects it. See LaidOnFace().
  void LayOnFace(const InstanceId& instance, const Vec3d& normal);
  // Copies are kept until something else is copied, also when another file is opened.
  Q_INVOKABLE void copySelection();
  Q_INVOKABLE void cutSelection();
  Q_INVOKABLE void paste();
  Q_INVOKABLE void duplicateSelection();
  Q_INVOKABLE void deleteSelection();

  // One object with the parts of all selected ones.
  Q_INVOKABLE void groupSelection();
  Q_INVOKABLE void ungroupSelection();
  bool canUngroup() const;
  // Makes an object of each disconnected piece. Works in the background, and emits notSeparated()
  // if there is nothing to do. Does nothing if the document is changed meanwhile.
  Q_INVOKABLE void separateSelection();
  void Rename(ObjectId object, std::optional<std::size_t> part, const QString& name);
  // Moves the selected object up or down among those on the same plate.
  Q_INVOKABLE void moveInList(int steps);
  void MoveInList(ObjectId object, ObjectId target);
  void SetHidden(const Selection& copies, bool is_hidden);
  void SetLocked(const Selection& copies, bool is_locked);
  Q_INVOKABLE void hideSelection() { SetHidden(selection_, true); }
  // Also ends isolateSelection().
  Q_INVOKABLE void showAll();
  Q_INVOKABLE void lockSelection() { SetLocked(selection_, true); }
  Q_INVOKABLE void unlockAll();
  bool hasHidden() const;
  bool hasLocked() const;
  // Shows only what is selected, or everything as before if that is already so. Doesn't change the
  // document.
  Q_INVOKABLE void isolateSelection();
  bool isIsolated() const { return !isolated_out_.empty(); }
  // The copies in `scene`, which is this one or made from it, that aren't to be shown.
  Selection Hidden(const Scene& scene) const;

  // For a scene that is made from this one. Never used twice.
  ObjectId NewObjectId() { return document_.NewId(); }
  // The first of as many that follow each other.
  ObjectId NewObjectIds(std::uint64_t count) { return document_.NewIds(count); }
  // For FreePlace(), as the document is now.
  FreePlaceOptions PlaceOptions() const;
  // Uses a scene that was made from this one, as one undo step, and selects `selection`.
  void Apply(const QString& name, Scene scene, Selection selection);

  const ArrangeOptions& arrange_options() const { return options_; }
  int pivot() const { return static_cast<int>(options_.pivot); }
  void setPivot(int pivot);
  // Turns and scales around this point from now on.
  void UsePivotPoint(const Vec3d& point);
  bool usesObjectAxes() const { return options_.uses_object_axes; }
  void setUsesObjectAxes(bool value);
  // As the options say.
  Frames SelectionFrames() const { return MakeFrames(*arranged_scene(), selection_, options_); }
  bool canPaste() const { return clipboard_->objects().scene != nullptr; }

  // What is wrong with each mesh, as far as it was checked. Never null.
  const std::shared_ptr<const MeshReports>& reports() const { return checker_.reports(); }

  QString undoName() const;
  QString redoName() const;

  QString fileName() const;
  QUrl fileUrl() const;
  // The file that is open or being opened, whatever its format. Empty if there is none.
  QUrl OpenedFile() const;
  QString displayName() const;
  QUrl suggestedUrl() const;
  QStringList nameFilters() const;
  double unitlessSize() const;
  // Undoing back to what was saved counts as no change.
  bool hasChanges() const;
  bool canSave() const { return !scene()->objects.empty(); }
  QString savingName() const { return saving_name_; }
  QString loadingName() const { return loading_name_; }
  double loadingProgress() const;

  // Goes by the extension.
  Q_INVOKABLE bool canOpen(const QUrl& file) const;
  Q_INVOKABLE static bool isFolder(const QUrl& file);
  // Has the files that can be opened directly in a folder in place of that folder, by name.
  Q_INVOKABLE QList<QUrl> withoutFolders(const QList<QUrl>& files) const;
  // Opens a file in the background, in place of everything. Emits opened() or openFailed(), or
  // before that, unitNeeded(). Files other than 3MF are imported, so they aren't saved to.
  // If a file is already being opened, that is canceled. Does nothing while something is being
  // saved.
  Q_INVOKABLE void open(const QUrl& file);
  // Opens a file that isn't a 3MF file with a unit in millimeters, instead of what it says. `up` is
  // a number from mulciber::Up.
  Q_INVOKABLE void openAgain(const QUrl& file, double millimeters, int up);
  // Adds the objects of files to what is open, near `spot`, which is a place in the world. Reads
  // them in the background, and after a file that is being opened. Then it is one undo step, and
  // emits added(). Those that can't be read are named in addingFailed().
  Q_INVOKABLE void add(const QList<QUrl>& files, const QPointF& spot);
  // By the extension, or by the contents.
  Q_INVOKABLE bool isProject(const QUrl& file) const;
  // The number of the plate nearest to a place in the world, counting from 1.
  Q_INVOKABLE int plateNear(const QPointF& spot) const;
  int plateCount() const { return static_cast<int>(scene()->plates.size()); }
  bool canAddPlate() const;
  QList<double> plateUsage() const;
  // The copies that can't be printed where they are. As late as plateUsage().
  const std::map<InstanceId, PlateFault>& plate_faults() const {
    return plate_checker_.result().faults;
  }

  // One undo step. Objects stay in the middle, unless the document is a project for a printer. The
  // settings of that are about places on its own plate, which the file keeps.
  void SetBed(const Bed& bed);

  // From the work plane to the world, if there is one (DT11). It isn't a part of the document, and
  // lasts until another one is opened.
  const std::optional<Matrix4>& work_plane() const { return options_.plane; }
  bool hasWorkPlane() const { return options_.plane.has_value(); }
  // Of the selection, along the axes of the work plane. Nothing if there isn't one.
  const std::optional<Bounds>& bounds_on_plane() const { return bounds_on_plane_; }
  void SetWorkPlane(const std::optional<Matrix4>& plane);
  // The height of the plates or the ground, which things stand on.
  double GroundHeight() const { return PlaceOptions().ground_mm; }
  // Where numbers near a point are measured from, with the axes: the work plane, or ZeroNear().
  Matrix4 ZeroFrameNear(const Vec3d& point) const;

  // Whether the settings say that the document is shown on an endless ground instead of plates.
  static bool IsDesign();
  // In design, where the axes and all numbers begin, in the world.
  const Vec3d& origin() const { return origin_; }
  // Where numbers begin for something at this point of the world, or on this plate.
  Vec3d ZeroNear(const Vec3d& point) const;
  Vec3d ZeroOf(std::size_t plate) const;
  bool hasPlacedOrigin() const { return placed_origin_.has_value(); }
  // Until another document is opened. Isn't a change of the document.
  void PlaceOrigin(const Vec3d& point);
  // Uses the one from the settings again.
  Q_INVOKABLE void resetOrigin();
  // The plate of the printer that the open project is for, or nothing.
  std::optional<Bed> PrinterBed() const;
  void RenamePlate(std::size_t plate, const QString& name);
  void SelectPlate(std::size_t plate);
  // Also stops add(), so that nothing is added.
  Q_INVOKABLE void cancelOpening();
  // Writes to the log how long it took until the opened file was visible. Does nothing if the user
  // was asked something meanwhile.
  void LogShown();
  // Answers unitNeeded(). With 0, nothing is opened or added.
  Q_INVOKABLE void chooseUnit(double millimeters);
  QUrl importedFile() const;
  double importedUnit() const { return import_ ? import_->millimeters_per_unit : 1; }
  int importedUp() const { return static_cast<int>(import_ ? import_->up : Up::kZ); }
  double importedSize() const { return import_ ? import_->size : 0; }

  // Starts again with nothing. Doesn't ask. Does nothing while something is being saved.
  Q_INVOKABLE void clear();

  // Save in the background, and emit saved() or saveFailed(). What is changed meanwhile isn't
  // saved, and still counts as a change. Do nothing while something is being saved. If that would
  // lose something, they first emit saveQuestion().
  // save() needs a file. If another program changed the file, it emits saveConflict() instead.
  Q_INVOKABLE void save();
  // Replaces the file if it exists.
  Q_INVOKABLE void saveAs(const QUrl& file);
  // Goes on with this version, although the file has another one. save() will ask.
  Q_INVOKABLE void keepVersion();
  // Answers saveConflict(): saves in place of what the other program wrote.
  Q_INVOKABLE void replaceFile();
  // Looks now whether another program changed the file. Otherwise that is done every few seconds
  // while the app is active.
  Q_INVOKABLE void checkFile();
  bool wasChangedOutside() const { return was_changed_outside_; }

  // The recovery copies that a crash left, newest first: a list of {id, name, time}. Keeps them
  // from others until leaveRecoverable().
  Q_INVOKABLE QVariantList findRecoverable();
  // Opens a copy as open() does, but as the document that it was, with unsaved changes.
  Q_INVOKABLE void recover(const QString& id);
  // The same for one that `other` found.
  Q_INVOKABLE void recoverFrom(mulciber::DocumentModel* other, const QString& id);
  Q_INVOKABLE void deleteRecoverable(const QString& id);
  // The rest is found again at the next start.
  Q_INVOKABLE void leaveRecoverable() { recoverable_.clear(); }

  // Answers saveQuestion().
  Q_INVOKABLE void continueSaving(bool save);

  // Adds one and selects it, in the free place that is nearest to `target`.
  void AddPrimitive(PrimitiveShape shape, const Vec3d& target);
  // Adds a hole to the selected object, and selects that. See WithHole().
  void InsertHole(PrimitiveShape shape);

  // Text whose settings can be changed. The scales say how much larger it is than they say.
  struct SelectedText {
    ObjectId object{};
    std::size_t part = 0;
    std::shared_ptr<const TextShape> text;  // Never null.
    Vec3d scale;

    double up_scale() const { return text->use == TextUse::kStanding ? scale.z : scale.y; }
    double depth_scale() const { return text->use == TextUse::kStanding ? scale.y : scale.z; }
  };
  // Nothing unless one text, or copies of it, is all that is selected.
  std::optional<SelectedText> FindSelectedText() const;
  // An outline that was drawn and can be changed (DT12).
  struct SelectedOutline {
    InstanceId copy;
    std::size_t part = 0;
    std::shared_ptr<const FlatOutline> outline;  // Never null.
    Matrix4 world;                               // From its plane.
    bool is_cut = false;                         // Takes away from the object.
  };
  // Nothing unless one outline, or copies of it, is all that is selected.
  std::optional<SelectedOutline> FindSelectedOutline() const;
  bool hasOutline() const { return FindSelectedOutline().has_value(); }
  // One undo step for the selected text. With `is_typing`, it is the same step as the last one if
  // that was typing too. Returns false if there would be nothing to print, and then changes
  // nothing.
  bool ChangeText(TextShape text, bool is_typing);
  void EndTyping() { typed_scene_.reset(); }
  // Like AddPrimitive. New text looks like the one that was changed last.
  void AddText(const Vec3d& target);
  // As a part of the object. `face` goes from a flat face, where z points out of it, to the world.
  void AddTextToFace(const InstanceId& copy, const Matrix4& face, bool cuts);
  // Adds a 20 mm cube, in the middle of the first plate if that is free.
  Q_INVOKABLE void addBox();
  int primitiveShape() const;
  QList<double> primitiveSize() const;
  double primitiveWall() const;
  int primitiveSides() const;
  // Each is one undo step. Values that don't fit are replaced with the nearest that do.
  Q_INVOKABLE void setPrimitiveSize(int axis, double millimeters);
  Q_INVOKABLE void setPrimitiveWall(double millimeters);
  Q_INVOKABLE void setPrimitiveSides(int sides);
  // Adds a sphere with about this many triangles. For measuring speed.
  Q_INVOKABLE void addTestSphere(int triangles);
  // Some shapes to try out controls on, in an empty document. No recovery copies are made of it.
  Q_INVOKABLE void becomeSample();
  bool is_sample() const { return is_sample_; }
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();

 signals:
  void pluginsChanged();
  void changed();
  void selectionChanged();
  void selectionBoundsChanged();
  void arrangeOptionsChanged();
  void canPasteChanged();
  // Also for text.
  void primitiveChanged();
  // The user will want to type.
  void textAdded();
  void selectedShapesChanged();
  void isolationChanged();
  void notSeparated(const QString& message);
  void platesChecked();
  // origin(), or whether it is used.
  void originChanged();
  // `notice` says what fits nowhere. Often empty.
  void arranged(const QString& notice, bool has_new_plates);
  // reports() has more in it. Some time after changed(), since checking is done in the background.
  void meshesChecked();
  // `notice` says what the user should know about the file. Often empty.
  void opened(const QString& notice);
  void openFailed(const QString& message);
  // The file doesn't say what its unit is, and millimeters are unlikely. Waits for chooseUnit().
  // The answer is for `count` files, of which `name` is the first.
  void unitNeeded(const QString& name, int count);
  void added(const QString& notice);
  void addingFailed(const QString& message);
  void loadingNameChanged();
  void savingNameChanged();
  // Tells what saving would lose or change. Waits for continueSaving().
  void saveQuestion(const QStringList& notes);
  void saveConflict();
  void outsideChangeFound();
  // Once, until it works again.
  void recoveryFailed();
  void saved();
  void saveFailed(const QString& message);
  void loadingProgressChanged();

 private:
  void UseClipboard(std::shared_ptr<Clipboard> clipboard);
  using OpenResult = std::variant<LoadedProject, ImportedFile, LoadError>;

  void SceneChanged();
  void UpdateOrigin();
  void Select(Selection selection, std::optional<std::size_t> part);
  void UsePart(std::optional<std::size_t> part);
  // One undo step for a change to selection() in arranged_scene().
  void CommitArranged(const QString& name, Scene arranged);
  void RemoveSelection(const QString& name);
  // Adds a part to the selected object, and selects it.
  void AddPart(const Part& part, const Matrix4& world, const QString& name);
  // The only selected object, or null.
  const Object* SelectedObject() const;
  void UpdateSelectionBounds();
  void AddCopies(const Scene& source, const Selection& selection, const QString& name);
  void EndIsolation();
  // One undo step, unless nothing changed or nothing is selected.
  void CommitChange(const QString& name, Scene scene);
  // The same, but whatever is selected.
  void Commit(const QString& name, Scene scene);
  // `part` needs a name and a mesh.
  void Add(Part part, const Vec3d& target);
  // What is selected if it is one part, or copies of it, whose settings can be changed.
  struct SelectedSolid {
    ObjectId object{};
    std::size_t part = 0;
    const Part* solid = nullptr;  // Never null.
    Vec3d scale;                  // How much larger it is along its own axes.
  };
  std::optional<SelectedSolid> FindSelectedSolid() const;
  // For new text, with its words and outlines. Of text on a face, the depth is another one.
  TextShape NewText(TextUse use) const;
  struct SelectedPrimitive {
    ObjectId object{};
    std::size_t part = 0;
    Primitive primitive;
    Vec3d scale;  // How much larger it is along its own axes than its settings say.
  };
  // Nothing unless one primitive, or copies of it, is all that is selected.
  std::optional<SelectedPrimitive> FindSelectedPrimitive() const;
  // One undo step for the selected primitive, unless nothing changed.
  void ChangePrimitive(const Primitive& primitive);
  struct ImportChoice {
    double millimeters_per_unit = 1;
    Up up = Up::kZ;
    double size = 0;  // The largest side, in the unit of the file.
  };
  void Open(const QUrl& file, const std::optional<ImportChoice>& choice);
  // Reads a file in the background, unless cancelOpening() or another call comes first.
  void Read(const std::filesystem::path& path, const QString& name,
            std::function<void(OpenResult)> finish);
  // Goes on with adding_, unless something else is to be finished first.
  void ContinueAdding();
  void FinishAdding(double millimeters_per_unit);
  void FinishOpening(const std::filesystem::path& path, OpenResult result,
                     const std::optional<ImportChoice>& choice);
  void FinishImporting(double millimeters_per_unit, Up up = Up::kZ);
  // `path` is empty for objects that have no 3MF file yet.
  void Show(Scene scene, const std::filesystem::path& path);
  // Where the parts of the file are that aren't in the document. False if nowhere: another program
  // changed the file, and there is no copy of it.
  bool FindBase();
  void StartSaving(const std::filesystem::path& path);
  void SaveNow(const std::filesystem::path& path);

  // What the thread that saves gives back.
  struct SaveResult {
    std::optional<SaveError> error;
    std::optional<FileStamp> stamp;  // Of the new file.
    ProjectIndexPtr index;           // The same.
  };
  void FinishSaving(const std::filesystem::path& path, const ScenePtr& scene,
                    const SaveResult& result);

  void FinishRecovering(std::unique_ptr<RecoveryFolder> folder, OpenResult result);
  void ScheduleRecovery();
  void WriteRecovery();
  void FinishRecovery(const std::filesystem::path& file, const ScenePtr& scene, int state,
                      const SaveResult& result, std::chrono::milliseconds duration);
  void UseStamp(const std::optional<FileStamp>& found);

  Document document_;
  ScenePtr typed_scene_;           // What typing made last. Null if it ended.
  TextShape last_text_;            // Only its looks matter.
  double last_face_depth_mm_ = 1;  // Of text on a face.
  Selection selection_;
  std::vector<InstanceId> selection_order_;
  std::optional<std::size_t> selected_part_;  // In the object of the only selected copy.
  std::size_t part_count_ = 0;                // Of that object, while a part is selected.
  ScenePtr arranged_scene_;                   // Null unless a part is selected.
  Selection isolated_out_;                    // What isolateSelection() hides.
  ScenePtr isolated_scene_;                   // The one that this is about.
  bool is_separating_ = false;
  std::optional<Bounds> selection_bounds_;
  QList<double> selection_size_;
  std::optional<Bounds> bounds_on_plane_;  // Of the selection, on the work plane if there is one.
  ArrangeOptions options_;
  std::shared_ptr<Clipboard> clipboard_;  // Never null.
  std::optional<Vec3d> placed_origin_;
  Vec3d origin_;
  bool was_design_ = false;
  MeshChecker checker_;
  PlateChecker plate_checker_;
  // The file whose unit is asked for, and where it is.
  std::optional<ImportedFile> imported_;
  std::filesystem::path imported_path_;
  struct AddedFile {
    std::filesystem::path path;
    Vec3d target;
    std::optional<OpenResult> result;  // Nothing until it was read.
    // The file if its unit has to be asked for, or null.
    const ImportedFile* Unitless() const;
  };
  std::vector<AddedFile> adding_;
  std::optional<ImportChoice> import_;  // How source_path_ was read, if that is known.
  std::filesystem::path source_path_;   // What the objects were imported from. May be empty.
  std::filesystem::path path_;          // Empty if there is no file yet.
  std::optional<FileStamp> stamp_;      // Of the file at path_, when it was read or written.
  // What index_ is about: a file, and when it was read or written. Usually the one at path_, but a
  // recovery copy after a crash, or when another program changed the file.
  struct Base {
    std::filesystem::path path;
    FileStamp stamp;
  };
  Base base_;
  bool is_unsaved_ = false;  // Whatever is in saved_scene_.
  int state_number_ = 0;     // Changes when a file is opened or saved.
  bool was_changed_outside_ = false;
  bool is_checking_file_ = false;
  // What was found last, and what the user knows about.
  std::optional<FileStamp> found_stamp_;
  std::optional<FileStamp> known_stamp_;
  QTimer file_timer_;

  std::unique_ptr<RecoveryFolder> recovery_;  // Null until it is needed.
  std::vector<std::unique_ptr<RecoveryFolder>> recoverable_;
  // The present recovery copy: what has it, and its index.
  ScenePtr recovery_scene_;
  ProjectIndexPtr recovery_index_;
  bool is_writing_recovery_ = false;
  bool is_sample_ = false;
  bool has_recovery_failed_ = false;
  QTimer recovery_timer_;
  std::chrono::milliseconds recovery_delay_{0};
  // The scene that the file at path_ has. At first, the empty one.
  ScenePtr saved_scene_;
  // What hasChanges() last compared, and what it found.
  mutable std::array<ScenePtr, 2> compared_;
  mutable bool are_same_ = true;
  // Of the file at path_ if saving has to keep things in it that aren't in the document. Null if
  // WriteProject() can write everything.
  ProjectIndexPtr index_;
  std::optional<std::filesystem::path> unanswered_path_;  // While waiting for continueSaving().
  QString saving_name_;
  QString loading_name_;
  std::filesystem::path opening_path_;      // Empty if nothing is being opened.
  std::shared_ptr<LoadProgress> progress_;  // Null unless a file is being opened.
  QTimer progress_timer_;
  QElapsedTimer opening_timer_;  // Not valid if there is nothing to tell in LogShown().
  bool is_opened_ = false;       // False while the file of opening_timer_ is still being read.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_DOCUMENT_MODEL_H_
