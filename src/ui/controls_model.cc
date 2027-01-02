#include "controls_model.h"

#include <QCoreApplication>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "controls.h"
#include "core/input/input_map.h"
#include "core/input/input_presets.h"
#include "plugins.h"
#include "user_settings.h"

namespace mulciber {
namespace {

struct ActionText {
  std::string_view id;
  const char* group;
  const char* name;
};

constexpr const char* kFiles = QT_TRANSLATE_NOOP("Actions", "Files");
constexpr const char* kEditing = QT_TRANSLATE_NOOP("Actions", "Editing");
constexpr const char* kSelection = QT_TRANSLATE_NOOP("Actions", "Selection");
constexpr const char* kCamera = QT_TRANSLATE_NOOP("Actions", "Camera");
constexpr const char* kViews = QT_TRANSLATE_NOOP("Actions", "Views");
constexpr const char* kArranging = QT_TRANSLATE_NOOP("Actions", "Move, rotate, scale");
constexpr const char* kMesh = QT_TRANSLATE_NOOP("Actions", "Mesh editing");
constexpr const char* kSolids = QT_TRANSLATE_NOOP("Actions", "Shapes and solids");

// A test checks that none is missing.
constexpr std::array kTexts = {
    ActionText{action::kNew, kFiles, QT_TRANSLATE_NOOP("Actions", "New project")},
    ActionText{action::kNewWindow, kFiles, QT_TRANSLATE_NOOP("Actions", "New window")},
    ActionText{action::kOpenInNewWindow, kFiles,
               QT_TRANSLATE_NOOP("Actions", "Open in a new window")},
    ActionText{action::kCloseWindow, kFiles, QT_TRANSLATE_NOOP("Actions", "Close the window")},
    ActionText{action::kOpen, kFiles, QT_TRANSLATE_NOOP("Actions", "Open")},
    ActionText{action::kOpenAgain, kFiles,
               QT_TRANSLATE_NOOP("Actions", "Open again with another unit or direction")},
    ActionText{action::kAddFiles, kFiles, QT_TRANSLATE_NOOP("Actions", "Add files")},
    ActionText{action::kSave, kFiles, QT_TRANSLATE_NOOP("Actions", "Save")},
    ActionText{action::kSaveAs, kFiles, QT_TRANSLATE_NOOP("Actions", "Save as")},
    ActionText{action::kExport, kFiles, QT_TRANSLATE_NOOP("Actions", "Export everything")},
    ActionText{action::kExportSelection, kFiles,
               QT_TRANSLATE_NOOP("Actions", "Export the selection")},
    ActionText{action::kOpenInSlicer, kFiles, QT_TRANSLATE_NOOP("Actions", "Open in the slicer")},
    ActionText{action::kQuit, kFiles, QT_TRANSLATE_NOOP("Actions", "Quit")},
    ActionText{action::kUndo, kEditing, QT_TRANSLATE_NOOP("Actions", "Undo")},
    ActionText{action::kRedo, kEditing, QT_TRANSLATE_NOOP("Actions", "Redo")},
    ActionText{action::kCut, kEditing, QT_TRANSLATE_NOOP("Actions", "Cut")},
    ActionText{action::kCopy, kEditing, QT_TRANSLATE_NOOP("Actions", "Copy")},
    ActionText{action::kPaste, kEditing, QT_TRANSLATE_NOOP("Actions", "Paste")},
    ActionText{action::kDuplicate, kEditing, QT_TRANSLATE_NOOP("Actions", "Duplicate")},
    ActionText{action::kMakeCopies, kEditing, QT_TRANSLATE_NOOP("Actions", "Make copies")},
    ActionText{action::kDelete, kEditing, QT_TRANSLATE_NOOP("Actions", "Delete")},
    ActionText{action::kRename, kEditing, QT_TRANSLATE_NOOP("Actions", "Rename")},
    ActionText{action::kGroup, kEditing, QT_TRANSLATE_NOOP("Actions", "Group")},
    ActionText{action::kUngroup, kEditing, QT_TRANSLATE_NOOP("Actions", "Ungroup")},
    ActionText{action::kSeparate, kEditing, QT_TRANSLATE_NOOP("Actions", "Separate pieces")},
    ActionText{action::kLock, kEditing, QT_TRANSLATE_NOOP("Actions", "Lock")},
    ActionText{action::kUnlockAll, kEditing, QT_TRANSLATE_NOOP("Actions", "Unlock all")},
    ActionText{action::kMoveUp, kEditing, QT_TRANSLATE_NOOP("Actions", "Move up in the list")},
    ActionText{action::kMoveDown, kEditing, QT_TRANSLATE_NOOP("Actions", "Move down in the list")},
    ActionText{action::kSettings, kEditing, QT_TRANSLATE_NOOP("Actions", "Settings")},
    ActionText{action::kCustomizeControls, kEditing,
               QT_TRANSLATE_NOOP("Actions", "Customize controls")},
    ActionText{action::kPlugins, kEditing, QT_TRANSLATE_NOOP("Actions", "Plugins")},
    ActionText{action::kCheckForUpdates, kEditing,
               QT_TRANSLATE_NOOP("Actions", "Check for updates")},
    ActionText{action::kShowLog, kEditing, QT_TRANSLATE_NOOP("Actions", "Show the log file")},
    ActionText{action::kAbout, kEditing, QT_TRANSLATE_NOOP("Actions", "About Mulciber")},
    ActionText{action::kSelect, kSelection, QT_TRANSLATE_NOOP("Actions", "Select")},
    ActionText{action::kToggleSelected, kSelection,
               QT_TRANSLATE_NOOP("Actions", "Add to the selection or remove from it")},
    ActionText{action::kSelectBox, kSelection, QT_TRANSLATE_NOOP("Actions", "Select with a box")},
    ActionText{action::kSelectFaces, kSelection, QT_TRANSLATE_NOOP("Actions", "Select faces")},
    ActionText{action::kSelectAll, kSelection, QT_TRANSLATE_NOOP("Actions", "Select all")},
    ActionText{action::kInvertSelection, kSelection,
               QT_TRANSLATE_NOOP("Actions", "Invert the selection")},
    ActionText{action::kClearSelection, kSelection,
               QT_TRANSLATE_NOOP("Actions", "Clear the selection or cancel")},
    ActionText{action::kEditMesh, kMesh, QT_TRANSLATE_NOOP("Actions", "Edit the mesh")},
    ActionText{action::kMeshVertices, kMesh, QT_TRANSLATE_NOOP("Actions", "Select vertices")},
    ActionText{action::kMeshEdges, kMesh, QT_TRANSLATE_NOOP("Actions", "Select edges")},
    ActionText{action::kMeshTriangles, kMesh, QT_TRANSLATE_NOOP("Actions", "Select triangles")},
    ActionText{action::kMeshShells, kMesh, QT_TRANSLATE_NOOP("Actions", "Select shells")},
    ActionText{action::kMeshBrush, kMesh, QT_TRANSLATE_NOOP("Actions", "Use the brush")},
    ActionText{action::kMeshBrushAdd, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Brush: select or paint")},
    ActionText{action::kMeshBrushRemove, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Brush: unselect or remove painting")},
    ActionText{action::kMeshBrushSize, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Brush: change the size")},
    ActionText{action::kMeshBrushBigger, kMesh, QT_TRANSLATE_NOOP("Actions", "Brush: bigger")},
    ActionText{action::kMeshBrushSmaller, kMesh, QT_TRANSLATE_NOOP("Actions", "Brush: smaller")},
    ActionText{action::kMeshGrow, kMesh, QT_TRANSLATE_NOOP("Actions", "Grow the selection")},
    ActionText{action::kMeshShrink, kMesh, QT_TRANSLATE_NOOP("Actions", "Shrink the selection")},
    ActionText{action::kMeshConnected, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Select all that is connected")},
    ActionText{action::kMeshLasso, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Draw a free line instead of a box")},
    ActionText{action::kMeshSaveSelection, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Save the selection under a name")},
    ActionText{action::kMeshExtract, kMesh, QT_TRANSLATE_NOOP("Actions", "Extract the selection")},
    ActionText{action::kMeshExtrude, kMesh, QT_TRANSLATE_NOOP("Actions", "Extrude the selection")},
    ActionText{action::kMeshLineUp, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Line up or flatten the selection")},
    ActionText{action::kMeshMerge, kMesh, QT_TRANSLATE_NOOP("Actions", "Merge vertices")},
    ActionText{action::kMeshAddFaces, kMesh, QT_TRANSLATE_NOOP("Actions", "Add faces")},
    ActionText{action::kMeshDivide, kMesh, QT_TRANSLATE_NOOP("Actions", "Divide the selection")},
    ActionText{action::kMeshRemesh, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Make even triangles of the selection")},
    ActionText{action::kMeshSimplify, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Simplify the selection")},
    ActionText{action::kMeshSmooth, kMesh, QT_TRANSLATE_NOOP("Actions", "Smooth the selection")},
    ActionText{action::kMeshNextFault, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Select the next fault")},
    ActionText{action::kMeshPreviousFault, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Select the previous fault")},
    ActionText{action::kMeshAllFaults, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Select all faults of a kind")},
    ActionText{action::kMeshStitch, kMesh, QT_TRANSLATE_NOOP("Actions", "Stitch open edges")},
    ActionText{action::kMeshFillHoles, kMesh, QT_TRANSLATE_NOOP("Actions", "Fill holes")},
    ActionText{action::kMeshTurnFaces, kMesh, QT_TRANSLATE_NOOP("Actions", "Turn faces over")},
    ActionText{action::kMeshRemoveFaulty, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Remove double and flat triangles")},
    ActionText{action::kMeshSplitShared, kMesh,
               QT_TRANSLATE_NOOP("Actions", "Separate shared edges")},
    ActionText{action::kMeshResolve, kMesh, QT_TRANSLATE_NOOP("Actions", "Resolve crossings")},
    ActionText{action::kMeshWrap, kMesh, QT_TRANSLATE_NOOP("Actions", "Rebuild surface")},
    ActionText{action::kMeshThicken, kMesh, QT_TRANSLATE_NOOP("Actions", "Thicken surface")},
    ActionText{action::kMeshLeave, kMesh, QT_TRANSLATE_NOOP("Actions", "Leave mesh editing")},
    ActionText{action::kOrbit, kCamera, QT_TRANSLATE_NOOP("Actions", "Orbit")},
    ActionText{action::kPan, kCamera, QT_TRANSLATE_NOOP("Actions", "Pan")},
    ActionText{action::kZoom, kCamera, QT_TRANSLATE_NOOP("Actions", "Zoom")},
    ActionText{action::kOrbitLeft, kCamera, QT_TRANSLATE_NOOP("Actions", "Orbit left")},
    ActionText{action::kOrbitRight, kCamera, QT_TRANSLATE_NOOP("Actions", "Orbit right")},
    ActionText{action::kOrbitUp, kCamera, QT_TRANSLATE_NOOP("Actions", "Orbit up")},
    ActionText{action::kOrbitDown, kCamera, QT_TRANSLATE_NOOP("Actions", "Orbit down")},
    ActionText{action::kPanLeft, kCamera, QT_TRANSLATE_NOOP("Actions", "Pan left")},
    ActionText{action::kPanRight, kCamera, QT_TRANSLATE_NOOP("Actions", "Pan right")},
    ActionText{action::kPanUp, kCamera, QT_TRANSLATE_NOOP("Actions", "Pan up")},
    ActionText{action::kPanDown, kCamera, QT_TRANSLATE_NOOP("Actions", "Pan down")},
    ActionText{action::kZoomIn, kCamera, QT_TRANSLATE_NOOP("Actions", "Zoom in")},
    ActionText{action::kZoomOut, kCamera, QT_TRANSLATE_NOOP("Actions", "Zoom out")},
    ActionText{action::kZoomToFit, kCamera, QT_TRANSLATE_NOOP("Actions", "Zoom to fit")},
    ActionText{action::kZoomToSelection, kCamera,
               QT_TRANSLATE_NOOP("Actions", "Zoom to the selection")},
    ActionText{action::kFront, kViews, QT_TRANSLATE_NOOP("Actions", "Front")},
    ActionText{action::kBack, kViews, QT_TRANSLATE_NOOP("Actions", "Back")},
    ActionText{action::kLeft, kViews, QT_TRANSLATE_NOOP("Actions", "Left")},
    ActionText{action::kRight, kViews, QT_TRANSLATE_NOOP("Actions", "Right")},
    ActionText{action::kTop, kViews, QT_TRANSLATE_NOOP("Actions", "Top")},
    ActionText{action::kBottom, kViews, QT_TRANSLATE_NOOP("Actions", "Bottom")},
    ActionText{action::kIsometric, kViews, QT_TRANSLATE_NOOP("Actions", "Isometric")},
    ActionText{action::kSwitchProjection, kViews,
               QT_TRANSLATE_NOOP("Actions", "Perspective or orthographic")},
    ActionText{action::kShaded, kViews, QT_TRANSLATE_NOOP("Actions", "Shaded")},
    ActionText{action::kEdges, kViews, QT_TRANSLATE_NOOP("Actions", "Shaded with edges")},
    ActionText{action::kWireframe, kViews, QT_TRANSLATE_NOOP("Actions", "Wireframe")},
    ActionText{action::kXray, kViews, QT_TRANSLATE_NOOP("Actions", "X-ray")},
    ActionText{action::kSmoothShading, kViews,
               QT_TRANSLATE_NOOP("Actions", "Flat or smooth shading")},
    ActionText{action::kSection, kViews, QT_TRANSLATE_NOOP("Actions", "Section")},
    ActionText{action::kMeasure, kViews, QT_TRANSLATE_NOOP("Actions", "Measure")},
    ActionText{action::kDimensions, kViews, QT_TRANSLATE_NOOP("Actions", "Show dimensions or not")},
    ActionText{action::kWorkPlane, kViews, QT_TRANSLATE_NOOP("Actions", "Choose a work plane")},
    ActionText{action::kCheckFit, kViews, QT_TRANSLATE_NOOP("Actions", "Check fit")},
    ActionText{action::kBalance, kViews, QT_TRANSLATE_NOOP("Actions", "Show the center of mass")},
    ActionText{action::kOverhangs, kViews, QT_TRANSLATE_NOOP("Actions", "Show overhangs")},
    ActionText{action::kThinWalls, kViews, QT_TRANSLATE_NOOP("Actions", "Show thin walls")},
    ActionText{action::kSwitchMode, kViews,
               QT_TRANSLATE_NOOP("Actions", "Switch between print preview and design")},
    ActionText{action::kNextPainting, kViews,
               QT_TRANSLATE_NOOP("Actions", "Show the next kind of painting")},
    ActionText{action::kPlaceOrigin, kViews, QT_TRANSLATE_NOOP("Actions", "Place the origin")},
    ActionText{action::kGroundSettings, kViews, QT_TRANSLATE_NOOP("Actions", "Ground settings")},
    ActionText{action::kSnapToObjects, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Snap to objects or not")},
    ActionText{action::kSnapToGrid, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Snap to the grid or not")},
    ActionText{action::kShowToolNames, kViews,
               QT_TRANSLATE_NOOP("Actions", "Show or hide names in the toolbar")},
    ActionText{action::kShowTooltips, kViews, QT_TRANSLATE_NOOP("Actions", "Show tooltips or not")},
    ActionText{action::kShowCube, kViews,
               QT_TRANSLATE_NOOP("Actions", "Show the view cube or not")},
    ActionText{action::kDarkForNow, kViews, QT_TRANSLATE_NOOP("Actions", "Dark or light for now")},
    ActionText{action::kShowObjectList, kViews,
               QT_TRANSLATE_NOOP("Actions", "Show or hide the object list")},
    ActionText{action::kShowFaults, kViews, QT_TRANSLATE_NOOP("Actions", "Show faults or not")},
    ActionText{action::kHide, kViews, QT_TRANSLATE_NOOP("Actions", "Hide")},
    ActionText{action::kShowAll, kViews, QT_TRANSLATE_NOOP("Actions", "Show everything")},
    ActionText{action::kIsolate, kViews, QT_TRANSLATE_NOOP("Actions", "Show only selection")},
    ActionText{action::kMoveTool, kArranging, QT_TRANSLATE_NOOP("Actions", "Move")},
    ActionText{action::kRotateTool, kArranging, QT_TRANSLATE_NOOP("Actions", "Rotate")},
    ActionText{action::kScaleTool, kArranging, QT_TRANSLATE_NOOP("Actions", "Scale")},
    ActionText{action::kSwitchAxes, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Plate's axes or the object's")},
    ActionText{action::kPlacePivot, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Place rotation center")},
    ActionText{action::kWithoutSnapping, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Without snapping while held")},
    ActionText{action::kSettle, kArranging, QT_TRANSLATE_NOOP("Actions", "Settle on the plate")},
    ActionText{action::kPlaceAgainst, kArranging, QT_TRANSLATE_NOOP("Actions", "Place against")},
    ActionText{action::kLayFace, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Lay a face on the plate")},
    ActionText{action::kArrange, kArranging, QT_TRANSLATE_NOOP("Actions", "Auto-arrange")},
    ActionText{action::kAddPlate, kArranging, QT_TRANSLATE_NOOP("Actions", "Add a plate")},
    ActionText{action::kPlateSettings, kArranging, QT_TRANSLATE_NOOP("Actions", "Plate settings")},
    ActionText{action::kAlignLeft, kArranging, QT_TRANSLATE_NOOP("Actions", "Align left sides")},
    ActionText{action::kAlignMiddleX, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Align middles, left to right")},
    ActionText{action::kAlignRight, kArranging, QT_TRANSLATE_NOOP("Actions", "Align right sides")},
    ActionText{action::kAlignFront, kArranging, QT_TRANSLATE_NOOP("Actions", "Align front sides")},
    ActionText{action::kAlignMiddleY, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Align middles, front to back")},
    ActionText{action::kAlignBack, kArranging, QT_TRANSLATE_NOOP("Actions", "Align back sides")},
    ActionText{action::kAlignBottom, kArranging, QT_TRANSLATE_NOOP("Actions", "Align bottoms")},
    ActionText{action::kAlignMiddleZ, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Align middles, bottom to top")},
    ActionText{action::kAlignTop, kArranging, QT_TRANSLATE_NOOP("Actions", "Align tops")},
    ActionText{action::kEqualGapsX, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Equal gaps, left to right")},
    ActionText{action::kEqualGapsY, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Equal gaps, front to back")},
    ActionText{action::kEqualGapsZ, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Equal gaps, bottom to top")},
    ActionText{action::kPushLeft, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push left until it touches")},
    ActionText{action::kPushRight, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push right until it touches")},
    ActionText{action::kPushFront, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push to the front until it touches")},
    ActionText{action::kPushBack, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push to the back until it touches")},
    ActionText{action::kPushDown, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push down until it touches")},
    ActionText{action::kPushUp, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Push up until it touches")},
    ActionText{action::kMirrorX, kArranging, QT_TRANSLATE_NOOP("Actions", "Mirror left to right")},
    ActionText{action::kMirrorY, kArranging, QT_TRANSLATE_NOOP("Actions", "Mirror front to back")},
    ActionText{action::kMirrorZ, kArranging, QT_TRANSLATE_NOOP("Actions", "Mirror top to bottom")},
    ActionText{action::kNudgeLeft, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge left")},
    ActionText{action::kNudgeRight, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge right")},
    ActionText{action::kNudgeBack, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge back")},
    ActionText{action::kNudgeFront, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge to the front")},
    ActionText{action::kNudgeUp, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge up")},
    ActionText{action::kNudgeDown, kArranging, QT_TRANSLATE_NOOP("Actions", "Nudge down")},
    ActionText{action::kNudgeLeftSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge left a little")},
    ActionText{action::kNudgeRightSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge right a little")},
    ActionText{action::kNudgeBackSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge back a little")},
    ActionText{action::kNudgeFrontSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge to the front a little")},
    ActionText{action::kNudgeUpSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge up a little")},
    ActionText{action::kNudgeDownSmall, kArranging,
               QT_TRANSLATE_NOOP("Actions", "Nudge down a little")},
    ActionText{action::kInsertBox, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a box")},
    ActionText{action::kInsertCylinder, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a cylinder")},
    ActionText{action::kInsertCone, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a cone")},
    ActionText{action::kInsertPyramid, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a pyramid")},
    ActionText{action::kInsertSphere, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a sphere")},
    ActionText{action::kInsertWedge, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a wedge")},
    ActionText{action::kInsertPrism, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a hexagonal prism")},
    ActionText{action::kInsertTetrahedron, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a tetrahedron")},
    ActionText{action::kInsertTorus, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a torus")},
    ActionText{action::kInsertTube, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a tube")},
    ActionText{action::kHoleBox, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a box as a hole")},
    ActionText{action::kHoleCylinder, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a cylinder as a hole")},
    ActionText{action::kHoleCone, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a cone as a hole")},
    ActionText{action::kHolePyramid, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a pyramid as a hole")},
    ActionText{action::kHoleSphere, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a sphere as a hole")},
    ActionText{action::kHoleWedge, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a wedge as a hole")},
    ActionText{action::kHolePrism, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a hexagonal prism as a hole")},
    ActionText{action::kHoleTetrahedron, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a tetrahedron as a hole")},
    ActionText{action::kHoleTorus, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Insert a torus as a hole")},
    ActionText{action::kInsertText, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert text")},
    ActionText{action::kTextOnFace, kSolids, QT_TRANSLATE_NOOP("Actions", "Put text on a face")},
    ActionText{action::kOutline, kSolids, QT_TRANSLATE_NOOP("Actions", "Draw an outline")},
    ActionText{action::kScrewHole, kSolids, QT_TRANSLATE_NOOP("Actions", "Make screw holes")},
    ActionText{action::kHoleTube, kSolids, QT_TRANSLATE_NOOP("Actions", "Insert a tube as a hole")},
    ActionText{action::kRepair, kSolids, QT_TRANSLATE_NOOP("Actions", "Repair")},
    ActionText{action::kRepairScripts, kSolids, QT_TRANSLATE_NOOP("Actions", "Repair scripts")},
    ActionText{action::kMerge, kSolids, QT_TRANSLATE_NOOP("Actions", "Merge")},
    ActionText{action::kJoin, kSolids, QT_TRANSLATE_NOOP("Actions", "Join touching")},
    ActionText{action::kSubtract, kSolids, QT_TRANSLATE_NOOP("Actions", "Subtract")},
    ActionText{action::kSubtractFromAll, kSolids,
               QT_TRANSLATE_NOOP("Actions", "Subtract from all other objects")},
    ActionText{action::kIntersect, kSolids, QT_TRANSLATE_NOOP("Actions", "Intersect")},
    ActionText{action::kSplit, kSolids, QT_TRANSLATE_NOOP("Actions", "Split")},
    ActionText{action::kMoveFace, kSolids, QT_TRANSLATE_NOOP("Actions", "Move a face")},
    ActionText{action::kColor, kSolids, QT_TRANSLATE_NOOP("Actions", "Color")},
    ActionText{action::kPaintBrush, kSolids, QT_TRANSLATE_NOOP("Actions", "Paint with a brush")},
    ActionText{action::kHollow, kSolids, QT_TRANSLATE_NOOP("Actions", "Hollow")},
    ActionText{action::kThicken, kSolids, QT_TRANSLATE_NOOP("Actions", "Thicken")},
    ActionText{action::kSimplify, kSolids, QT_TRANSLATE_NOOP("Actions", "Simplify")},
    ActionText{action::kSmooth, kSolids, QT_TRANSLATE_NOOP("Actions", "Smooth surface")},
    ActionText{action::kOffset, kSolids, QT_TRANSLATE_NOOP("Actions", "Grow or shrink")},
    ActionText{action::kRoundEdges, kSolids, QT_TRANSLATE_NOOP("Actions", "Round or bevel edges")},
    ActionText{action::kThread, kSolids, QT_TRANSLATE_NOOP("Actions", "Screw thread")},
    ActionText{action::kExtrudeDown, kSolids, QT_TRANSLATE_NOOP("Actions", "Extrude down")},
    ActionText{action::kCutHoles, kSolids, QT_TRANSLATE_NOOP("Actions", "Cut holes")},
};

QString Translated(const char* text) { return QCoreApplication::translate("Actions", text); }

std::optional<ActionKind> KindOf(const QString& action) {
  return mulciber::KindOf(action.toStdString());
}

const CustomInputs& Custom() { return UserSettings::Instance().settings().controls.inputs; }

const InputMap& Map() { return UserSettings::Instance().input_map(); }

bool IsChanged(std::string_view id) { return Map().InputsFor(id) != DefaultInputsFor(id); }

QVariantMap Choice(const std::string& input) {
  return {{"input", QString::fromStdString(input)}, {"text", Controls::Describe(input)}};
}

// Without held keys.
std::vector<std::string> CommonInputs() {
  std::vector<std::string> result;
  for (const char* const use : {"Click", "DoubleClick", "Drag"}) {
    for (const char* const button : {"Left", "Right", "Middle", "Back", "Forward"}) {
      result.push_back(std::string(button) + "+" + use);
    }
  }
  result.insert(result.end(), {"Wheel", "TwoFingers", "Pinch", "Ctrl", "Shift", "Alt"});
  for (char letter = 'A'; letter <= 'Z'; ++letter) {
    result.emplace_back(1, letter);
  }
  for (char digit = '0'; digit <= '9'; ++digit) {
    result.emplace_back(1, digit);
  }
  for (int i = 1; i <= 12; ++i) {
    result.push_back("F" + std::to_string(i));
  }
  result.insert(result.end(),
                {"Left",   "Right",  "Up",        "Down",   "PgUp",  "PgDown", "Home",  "End",
                 "Insert", "Delete", "Backspace", "Return", "Enter", "Escape", "Space", "+",
                 "-",      "=",      ",",         ".",      "[",     "]"});
  return result;
}

}  // namespace

QString NameOfAction(std::string_view id) {
  if (IsPluginTool(id)) {
    const auto tool = Plugins::Instance().FindTool(id);
    return tool ? QString::fromStdString(tool->tool->name)
                : ControlsModel::tr("A tool of a plugin that isn't installed");
  }
  const auto found = std::ranges::find(kTexts, id, &ActionText::id);
  return found != kTexts.end() ? Translated(found->name)
                               : QString::fromUtf8(id.data(), static_cast<qsizetype>(id.size()));
}

ControlsModel::ControlsModel(QObject* parent) : QAbstractListModel(parent), rows_(FindRows()) {
  connect(&UserSettings::Instance(), &UserSettings::inputsChanged, this, &ControlsModel::Rebuild);
  connect(&Plugins::Instance(), &Plugins::changed, this, &ControlsModel::Rebuild);
}

void ControlsModel::setSearch(const QString& search) {
  if (search != search_) {
    search_ = search;
    emit searchChanged();
    Rebuild();
  }
}

void ControlsModel::setSearchedInput(const QString& input) {
  if (input != searched_input_) {
    searched_input_ = input;
    emit searchChanged();
    Rebuild();
  }
}

bool ControlsModel::hasChanges() {
  return std::ranges::any_of(AllActions(),
                             [](const ActionInfo& action) { return IsChanged(action.id); }) ||
         std::ranges::any_of(Custom(), [](const auto& action) {
           return IsPluginTool(action.first) && IsChanged(action.first);
         });
}

int ControlsModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : count();
}

QVariant ControlsModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(index.row())];
  switch (role) {
    case kAction:
      return QString::fromStdString(row.id);
    case Qt::DisplayRole:
    case kName:
      return row.name;
    case kGroup:
      return row.group;
    case kInputs: {
      QVariantList inputs;
      for (const std::string& input : Map().InputsFor(row.id)) {
        inputs.append(Choice(input));
      }
      return inputs;
    }
    case kIsChanged:
      return IsChanged(row.id);
    default:
      return {};
  }
}

QHash<int, QByteArray> ControlsModel::roleNames() const {
  return {{kAction, "action"},
          {kName, "name"},
          {kGroup, "group"},
          {kInputs, "inputs"},
          {kIsChanged, "isChanged"}};
}

std::vector<ControlsModel::Row> ControlsModel::AllRows() {
  std::vector<Row> result;
  result.reserve(kTexts.size());
  for (const ActionText& text : kTexts) {
    result.push_back({std::string(text.id), Translated(text.name), Translated(text.group)});
  }
  for (const Plugins::FoundTool& found : Plugins::Instance().AllTools()) {
    result.push_back(
        {found.action, QString::fromStdString(found.tool->name), tr("Tools of plugins")});
  }
  return result;
}

std::vector<ControlsModel::Row> ControlsModel::FindRows() const {
  const QStringList words = search_.split(' ', Qt::SkipEmptyParts);
  const std::string input = searched_input_.toStdString();
  std::vector<Row> result;
  for (Row& row : AllRows()) {
    if (!input.empty() && Map().OwnerBeside(row.id, input) != row.id) {
      continue;
    }
    QString text = row.name + '\n' + row.group;
    if (!words.empty()) {
      for (const std::string& other : Map().InputsFor(row.id)) {
        text += '\n' + Controls::Describe(other);
      }
    }
    if (std::ranges::all_of(words, [&text](const QString& word) {
          return text.contains(word, Qt::CaseInsensitive);
        })) {
      result.push_back(std::move(row));
    }
  }
  return result;
}

void ControlsModel::Rebuild() {
  std::vector<Row> rows = FindRows();
  if (rows == rows_) {
    // The list stays where it was scrolled to.
    if (!rows_.empty()) {
      emit dataChanged(index(0), index(count() - 1));
    }
  } else {
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
    emit countChanged();
  }
  emit inputsChanged();
}

QString ControlsModel::nameOf(const QString& action) { return NameOfAction(action.toStdString()); }

QString ControlsModel::textOf(const QString& input) {
  return Controls::Describe(input.toStdString());
}

QString ControlsModel::ownerOf(const QString& input, const QString& beside) {
  const auto owner = Map().OwnerBeside(beside.toStdString(), input.toStdString());
  return owner ? QString::fromUtf8(owner->data(), static_cast<qsizetype>(owner->size()))
               : QString();
}

QString ControlsModel::problemWith(const QString& action, const QString& input) {
  const auto kind = KindOf(action);
  const std::string text = input.toStdString();
  if (!kind) {
    return {};
  }
  if (!CanStart(text, *kind)) {
    switch (*kind) {
      case ActionKind::kOnce:
        return tr("This needs a key, a click or a double click.");
      case ActionKind::kMoveView:
        return tr("This needs a drag, the wheel or two fingers.");
      case ActionKind::kZoom:
        return tr("This needs a drag, the wheel, two fingers or a pinch.");
      case ActionKind::kBox:
        return tr("This needs a drag.");
      case ActionKind::kScroll:
        return tr("This needs the wheel or two fingers.");
      case ActionKind::kPoint:
        return tr("This needs a click, since it matters where.");
      case ActionKind::kWhileHeld:
        return tr("This needs one of the keys that are held together with others.");
    }
  }
  if (const auto reason = WhyReserved(text, Controls::CurrentSystem())) {
    switch (*reason) {
      case Reserved::kBySystem:
        return tr("The system keeps this for itself.");
      case Reserved::kForMenus:
        return tr("This opens menus.");
      case Reserved::kForFocus:
        return tr("This goes from one field to the next.");
    }
  }
  return {};
}

QVariantList ControlsModel::choicesFor(const QString& action) {
  const auto kind = KindOf(action);
  QVariantList result;
  if (kind) {
    for (const std::string& input : CommonInputs()) {
      if (CanStart(input, *kind)) {
        result.append(Choice(input));
      }
    }
  }
  return result;
}

bool ControlsModel::isWhileHeld(const QString& action) {
  return KindOf(action) == ActionKind::kWhileHeld;
}

void ControlsModel::add(const QString& action, const QString& input) {
  if (KindOf(action) && problemWith(action, input).isEmpty()) {
    UserSettings::Instance().SetInputs(
        WithInput(Custom(), action.toStdString(), input.toStdString()));
  }
}

void ControlsModel::remove(const QString& action, const QString& input) {
  if (KindOf(action)) {
    UserSettings::Instance().SetInputs(
        WithoutInput(Custom(), action.toStdString(), input.toStdString()));
  }
}

QString ControlsModel::Reset(const std::vector<std::string>& actions) {
  const std::vector<std::string_view> ids(actions.begin(), actions.end());
  UserSettings::Instance().SetInputs(WithDefaults(Custom(), ids));
  QStringList kept;
  for (const std::string& action : actions) {
    for (const std::string& input : DefaultInputsFor(action)) {
      if (const auto owner = Map().OwnerBeside(action, input); owner && *owner != action) {
        kept.append(tr("%1 stays with “%2”.").arg(Controls::Describe(input), NameOfAction(*owner)));
      }
    }
  }
  return kept.join(' ');
}

QString ControlsModel::reset(const QString& action) {
  return KindOf(action) ? Reset({action.toStdString()}) : QString();
}

QString ControlsModel::resetGroup(const QString& group) {
  std::vector<std::string> actions;
  for (Row& row : AllRows()) {
    if (row.group == group) {
      actions.push_back(std::move(row.id));
    }
  }
  return Reset(actions);
}

void ControlsModel::resetAll() {
  std::vector<std::string> actions;
  for (const ActionInfo& action : AllActions()) {
    actions.emplace_back(action.id);
  }
  for (const auto& [action, inputs] : Custom()) {
    if (IsPluginTool(action)) {
      actions.push_back(action);
    }
  }
  Reset(actions);
}

QVariantList ControlsModel::presets() {
  QVariantList result;
  for (const InputPreset preset : AllInputPresets()) {
    QString name;
    QString about;
    switch (preset) {
      case InputPreset::kMulciber:
        name = tr("Mulciber");
        about = tr("The usual ones.");
        break;
      case InputPreset::k3dBuilder:
        name = tr("Like 3D Builder");
        about =
            tr("The left button turns the view, and the right one moves it. Shift with a click "
               "adds to the selection.");
        break;
      case InputPreset::kBambuStudio:
        name = tr("Like Bambu Studio");
        about =
            tr("The left button turns the view, and the right one moves it. M, R and S move, "
               "rotate and scale.");
        break;
      case InputPreset::kBlender:
        name = tr("Like Blender");
        about =
            tr("The middle button turns the view, and a drag with the left one selects. G, R "
               "and S move, rotate and scale, and the number pad has the views.");
        break;
    }
    result.append(QVariantMap{{"name", name}, {"about", about}});
  }
  return result;
}

int ControlsModel::preset() {
  const auto preset = PresetWith(Custom());
  return preset ? static_cast<int>(std::distance(AllInputPresets().begin(),
                                                 std::ranges::find(AllInputPresets(), *preset)))
                : -1;
}

void ControlsModel::usePreset(int number) {
  const auto presets = AllInputPresets();
  if (number >= 0 && static_cast<std::size_t>(number) < presets.size()) {
    UserSettings::Instance().SetInputs(InputsOf(presets[static_cast<std::size_t>(number)]));
  }
}

}  // namespace mulciber
