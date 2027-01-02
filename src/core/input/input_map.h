#ifndef MULCIBER_CORE_INPUT_INPUT_MAP_H_
#define MULCIBER_CORE_INPUT_INPUT_MAP_H_

#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

// The fixed IDs of actions. They are written to the user's profile, so they must never change.
namespace action {

inline constexpr std::string_view kNew = "file.new";
inline constexpr std::string_view kNewWindow = "file.new_window";
inline constexpr std::string_view kOpenInNewWindow = "file.open_in_new_window";
inline constexpr std::string_view kCloseWindow = "file.close_window";
inline constexpr std::string_view kOpen = "file.open";
inline constexpr std::string_view kOpenAgain = "file.open_again";
inline constexpr std::string_view kAddFiles = "file.add";
inline constexpr std::string_view kSave = "file.save";
inline constexpr std::string_view kSaveAs = "file.save_as";
inline constexpr std::string_view kExport = "file.export";
inline constexpr std::string_view kExportSelection = "file.export_selection";
inline constexpr std::string_view kOpenInSlicer = "file.open_in_slicer";
inline constexpr std::string_view kQuit = "file.quit";
inline constexpr std::string_view kUndo = "edit.undo";
inline constexpr std::string_view kRedo = "edit.redo";
inline constexpr std::string_view kSettings = "edit.settings";
inline constexpr std::string_view kCustomizeControls = "edit.controls";
inline constexpr std::string_view kPlugins = "edit.plugins";
inline constexpr std::string_view kAbout = "help.about";
inline constexpr std::string_view kCheckForUpdates = "help.check_for_updates";
inline constexpr std::string_view kShowLog = "help.show_log";

inline constexpr std::string_view kOrbit = "camera.orbit";
inline constexpr std::string_view kPan = "camera.pan";
inline constexpr std::string_view kZoom = "camera.zoom";
inline constexpr std::string_view kOrbitLeft = "camera.orbit_left";
inline constexpr std::string_view kOrbitRight = "camera.orbit_right";
inline constexpr std::string_view kOrbitUp = "camera.orbit_up";
inline constexpr std::string_view kOrbitDown = "camera.orbit_down";
inline constexpr std::string_view kPanLeft = "camera.pan_left";
inline constexpr std::string_view kPanRight = "camera.pan_right";
inline constexpr std::string_view kPanUp = "camera.pan_up";
inline constexpr std::string_view kPanDown = "camera.pan_down";
inline constexpr std::string_view kZoomIn = "camera.zoom_in";
inline constexpr std::string_view kZoomOut = "camera.zoom_out";
inline constexpr std::string_view kZoomToFit = "view.zoom_to_fit";
inline constexpr std::string_view kZoomToSelection = "view.zoom_to_selection";
inline constexpr std::string_view kFront = "view.front";
inline constexpr std::string_view kBack = "view.back";
inline constexpr std::string_view kRight = "view.right";
inline constexpr std::string_view kLeft = "view.left";
inline constexpr std::string_view kTop = "view.top";
inline constexpr std::string_view kBottom = "view.bottom";
inline constexpr std::string_view kIsometric = "view.isometric";

inline constexpr std::string_view kSwitchProjection = "view.switch_projection";
inline constexpr std::string_view kShaded = "view.shaded";
inline constexpr std::string_view kEdges = "view.edges";
inline constexpr std::string_view kWireframe = "view.wireframe";
inline constexpr std::string_view kXray = "view.xray";
inline constexpr std::string_view kSmoothShading = "view.smooth_shading";
inline constexpr std::string_view kSection = "view.section";
inline constexpr std::string_view kMeasure = "view.measure";
inline constexpr std::string_view kDimensions = "view.dimensions";
inline constexpr std::string_view kWorkPlane = "view.work_plane";
inline constexpr std::string_view kCheckFit = "view.check_fit";
inline constexpr std::string_view kBalance = "view.balance";
inline constexpr std::string_view kOverhangs = "view.overhangs";
inline constexpr std::string_view kThinWalls = "view.thin_walls";
inline constexpr std::string_view kSwitchMode = "view.switch_mode";
inline constexpr std::string_view kNextPainting = "view.next_painting";
inline constexpr std::string_view kPlaceOrigin = "view.place_origin";
inline constexpr std::string_view kGroundSettings = "view.ground_settings";
inline constexpr std::string_view kShowCube = "view.show_cube";
inline constexpr std::string_view kDarkForNow = "view.dark_for_now";
inline constexpr std::string_view kShowObjectList = "view.show_object_list";
inline constexpr std::string_view kShowToolNames = "view.show_tool_names";
inline constexpr std::string_view kShowTooltips = "view.show_tooltips";
inline constexpr std::string_view kShowFaults = "view.show_faults";

inline constexpr std::string_view kSelect = "select.click";
inline constexpr std::string_view kToggleSelected = "select.toggle";
inline constexpr std::string_view kSelectFaces = "select.faces";
inline constexpr std::string_view kSelectBox = "select.box";
inline constexpr std::string_view kSelectAll = "select.all";
inline constexpr std::string_view kInvertSelection = "select.invert";
inline constexpr std::string_view kClearSelection = "select.clear";

// Only while a mesh is edited, except the first.
inline constexpr std::string_view kEditMesh = "edit.mesh";
inline constexpr std::string_view kMeshVertices = "mesh.vertices";
inline constexpr std::string_view kMeshEdges = "mesh.edges";
inline constexpr std::string_view kMeshTriangles = "mesh.triangles";
inline constexpr std::string_view kMeshShells = "mesh.shells";
inline constexpr std::string_view kMeshBrush = "mesh.brush";
inline constexpr std::string_view kMeshBrushBigger = "mesh.brush_bigger";
inline constexpr std::string_view kMeshBrushSmaller = "mesh.brush_smaller";
// These count only while a brush is used, also the one for painting.
inline constexpr std::string_view kMeshBrushAdd = "mesh.brush_add";
inline constexpr std::string_view kMeshBrushRemove = "mesh.brush_remove";
inline constexpr std::string_view kMeshBrushSize = "mesh.brush_size";
// Draws a free line instead of a box.
inline constexpr std::string_view kMeshLasso = "mesh.lasso";
inline constexpr std::string_view kMeshSaveSelection = "mesh.save_selection";
inline constexpr std::string_view kMeshGrow = "mesh.grow";
inline constexpr std::string_view kMeshShrink = "mesh.shrink";
inline constexpr std::string_view kMeshConnected = "mesh.connected";
inline constexpr std::string_view kMeshExtract = "mesh.extract";
inline constexpr std::string_view kMeshExtrude = "mesh.extrude";
inline constexpr std::string_view kMeshLineUp = "mesh.line_up";
inline constexpr std::string_view kMeshMerge = "mesh.merge";
inline constexpr std::string_view kMeshAddFaces = "mesh.add_faces";
inline constexpr std::string_view kMeshDivide = "mesh.divide";
inline constexpr std::string_view kMeshRemesh = "mesh.remesh";
inline constexpr std::string_view kMeshSimplify = "mesh.simplify";
inline constexpr std::string_view kMeshSmooth = "mesh.smooth";
inline constexpr std::string_view kMeshNextFault = "mesh.next_fault";
inline constexpr std::string_view kMeshPreviousFault = "mesh.previous_fault";
inline constexpr std::string_view kMeshAllFaults = "mesh.all_faults";
inline constexpr std::string_view kMeshStitch = "mesh.stitch";
inline constexpr std::string_view kMeshFillHoles = "mesh.fill_holes";
inline constexpr std::string_view kMeshTurnFaces = "mesh.turn_faces";
inline constexpr std::string_view kMeshRemoveFaulty = "mesh.remove_faulty";
inline constexpr std::string_view kMeshSplitShared = "mesh.split_shared";
inline constexpr std::string_view kMeshResolve = "mesh.resolve_crossings";
inline constexpr std::string_view kMeshWrap = "mesh.wrap";
inline constexpr std::string_view kMeshThicken = "mesh.thicken";
inline constexpr std::string_view kMeshLeave = "mesh.leave";

inline constexpr std::string_view kMoveTool = "arrange.move";
inline constexpr std::string_view kRotateTool = "arrange.rotate";
inline constexpr std::string_view kScaleTool = "arrange.scale";
inline constexpr std::string_view kSettle = "arrange.settle";
inline constexpr std::string_view kAlignLeft = "arrange.align_left";
inline constexpr std::string_view kAlignMiddleX = "arrange.align_middle_x";
inline constexpr std::string_view kAlignRight = "arrange.align_right";
inline constexpr std::string_view kAlignFront = "arrange.align_front";
inline constexpr std::string_view kAlignMiddleY = "arrange.align_middle_y";
inline constexpr std::string_view kAlignBack = "arrange.align_back";
inline constexpr std::string_view kAlignBottom = "arrange.align_bottom";
inline constexpr std::string_view kAlignMiddleZ = "arrange.align_middle_z";
inline constexpr std::string_view kAlignTop = "arrange.align_top";
inline constexpr std::string_view kEqualGapsX = "arrange.equal_gaps_x";
inline constexpr std::string_view kEqualGapsY = "arrange.equal_gaps_y";
inline constexpr std::string_view kEqualGapsZ = "arrange.equal_gaps_z";
inline constexpr std::string_view kPushLeft = "arrange.push_left";
inline constexpr std::string_view kPushRight = "arrange.push_right";
inline constexpr std::string_view kPushFront = "arrange.push_front";
inline constexpr std::string_view kPushBack = "arrange.push_back";
inline constexpr std::string_view kPushDown = "arrange.push_down";
inline constexpr std::string_view kPushUp = "arrange.push_up";
inline constexpr std::string_view kMirrorX = "arrange.mirror_x";
inline constexpr std::string_view kMirrorY = "arrange.mirror_y";
inline constexpr std::string_view kMirrorZ = "arrange.mirror_z";
inline constexpr std::string_view kNudgeLeft = "arrange.nudge_left";
inline constexpr std::string_view kNudgeRight = "arrange.nudge_right";
inline constexpr std::string_view kNudgeBack = "arrange.nudge_back";
inline constexpr std::string_view kNudgeFront = "arrange.nudge_front";
inline constexpr std::string_view kNudgeUp = "arrange.nudge_up";
inline constexpr std::string_view kNudgeDown = "arrange.nudge_down";
inline constexpr std::string_view kNudgeLeftSmall = "arrange.nudge_left_small";
inline constexpr std::string_view kNudgeRightSmall = "arrange.nudge_right_small";
inline constexpr std::string_view kNudgeBackSmall = "arrange.nudge_back_small";
inline constexpr std::string_view kNudgeFrontSmall = "arrange.nudge_front_small";
inline constexpr std::string_view kNudgeUpSmall = "arrange.nudge_up_small";
inline constexpr std::string_view kNudgeDownSmall = "arrange.nudge_down_small";
inline constexpr std::string_view kLayFace = "arrange.lay_face";
inline constexpr std::string_view kPlaceAgainst = "arrange.place_against";
inline constexpr std::string_view kArrange = "arrange.on_plates";
inline constexpr std::string_view kAddPlate = "arrange.add_plate";
inline constexpr std::string_view kPlateSettings = "arrange.plate_settings";
inline constexpr std::string_view kSnapToObjects = "arrange.snap_to_objects";
inline constexpr std::string_view kSnapToGrid = "arrange.snap_to_grid";
inline constexpr std::string_view kSwitchAxes = "arrange.switch_axes";
inline constexpr std::string_view kPlacePivot = "arrange.place_pivot";
inline constexpr std::string_view kRepair = "edit.repair";
inline constexpr std::string_view kRepairScripts = "edit.repair_scripts";
inline constexpr std::string_view kMerge = "edit.merge";
inline constexpr std::string_view kJoin = "edit.join";
inline constexpr std::string_view kSubtract = "edit.subtract";
inline constexpr std::string_view kSubtractFromAll = "edit.subtract_from_all";
inline constexpr std::string_view kCutHoles = "edit.cut_holes";
inline constexpr std::string_view kIntersect = "edit.intersect";
inline constexpr std::string_view kSplit = "edit.split";
inline constexpr std::string_view kMoveFace = "edit.move_face";
inline constexpr std::string_view kColor = "edit.color";
inline constexpr std::string_view kPaintBrush = "edit.paint_brush";
inline constexpr std::string_view kHollow = "edit.hollow";
inline constexpr std::string_view kThicken = "edit.thicken";
inline constexpr std::string_view kSimplify = "edit.simplify";
inline constexpr std::string_view kSmooth = "edit.smooth";
inline constexpr std::string_view kOffset = "edit.offset";
inline constexpr std::string_view kRoundEdges = "edit.round_edges";
inline constexpr std::string_view kThread = "edit.thread";
inline constexpr std::string_view kExtrudeDown = "edit.extrude_down";
inline constexpr std::string_view kInsertBox = "insert.box";
inline constexpr std::string_view kInsertCylinder = "insert.cylinder";
inline constexpr std::string_view kInsertCone = "insert.cone";
inline constexpr std::string_view kInsertPyramid = "insert.pyramid";
inline constexpr std::string_view kInsertSphere = "insert.sphere";
inline constexpr std::string_view kInsertWedge = "insert.wedge";
inline constexpr std::string_view kInsertPrism = "insert.hexagonal_prism";
inline constexpr std::string_view kInsertTetrahedron = "insert.tetrahedron";
inline constexpr std::string_view kInsertTorus = "insert.torus";
inline constexpr std::string_view kInsertTube = "insert.tube";
inline constexpr std::string_view kHoleBox = "insert.hole_box";
inline constexpr std::string_view kHoleCylinder = "insert.hole_cylinder";
inline constexpr std::string_view kHoleCone = "insert.hole_cone";
inline constexpr std::string_view kHolePyramid = "insert.hole_pyramid";
inline constexpr std::string_view kHoleSphere = "insert.hole_sphere";
inline constexpr std::string_view kHoleWedge = "insert.hole_wedge";
inline constexpr std::string_view kHolePrism = "insert.hole_hexagonal_prism";
inline constexpr std::string_view kHoleTetrahedron = "insert.hole_tetrahedron";
inline constexpr std::string_view kHoleTorus = "insert.hole_torus";
inline constexpr std::string_view kScrewHole = "insert.screw_hole";
inline constexpr std::string_view kInsertText = "insert.text";
inline constexpr std::string_view kTextOnFace = "insert.text_on_face";
inline constexpr std::string_view kOutline = "insert.outline";
inline constexpr std::string_view kHoleTube = "insert.hole_tube";
// For as long as its keys are held.
inline constexpr std::string_view kWithoutSnapping = "arrange.without_snapping";

inline constexpr std::string_view kCut = "edit.cut";
inline constexpr std::string_view kCopy = "edit.copy";
inline constexpr std::string_view kPaste = "edit.paste";
inline constexpr std::string_view kDuplicate = "edit.duplicate";
inline constexpr std::string_view kMakeCopies = "edit.copies";
inline constexpr std::string_view kDelete = "edit.delete";
inline constexpr std::string_view kGroup = "edit.group";
inline constexpr std::string_view kUngroup = "edit.ungroup";
inline constexpr std::string_view kSeparate = "edit.separate";
inline constexpr std::string_view kRename = "edit.rename";
// In the list of objects.
inline constexpr std::string_view kMoveUp = "edit.move_up";
inline constexpr std::string_view kMoveDown = "edit.move_down";
inline constexpr std::string_view kLock = "edit.lock";
inline constexpr std::string_view kUnlockAll = "edit.unlock_all";
inline constexpr std::string_view kHide = "view.hide";
inline constexpr std::string_view kShowAll = "view.show_all";
inline constexpr std::string_view kIsolate = "view.isolate";

}  // namespace action

// How an action is used, which decides what can start it.
enum class ActionKind {
  kOnce,       // Done once: by a key, a click or a double click.
  kMoveView,   // Follows a drag, a wheel or fingers.
  kZoom,       // The same, and pinching.
  kBox,        // Only a drag.
  kScroll,     // Only a wheel or two fingers.
  kPoint,      // Needs a place in the view: a click.
  kWhileHeld,  // For as long as Ctrl, Shift or Alt is held.
};

struct ActionInfo {
  std::string_view id;
  ActionKind kind;
};

// Every action there is, those that belong together beside each other.
[[nodiscard]] std::span<const ActionInfo> AllActions();

// The tools of plugins are actions as well: they have this, the ID of the plugin, a colon and the
// ID of the tool. They happen once, and have no inputs until the user gives them some.
inline constexpr std::string_view kPluginPrefix = "plugin:";
[[nodiscard]] constexpr bool IsPluginTool(std::string_view action) {
  return action.starts_with(kPluginPrefix);
}

// What an action is started by, or nothing if it doesn't exist. Any tool of a plugin might.
[[nodiscard]] std::optional<ActionKind> KindOf(std::string_view action);

// True if its inputs count only while a mesh is edited. They have a list of their own, so an input
// can also belong to one of the other actions, which has to wait until then.
[[nodiscard]] bool IsForMesh(std::string_view action);

// The inputs that the user chose, by action. An action with an empty list has no input.
using CustomInputs = std::map<std::string, std::vector<std::string>, std::less<>>;

// Puts an input that a person wrote, such as "shift + ctrl+left+drag", in the form that InputMap
// uses. Nothing if it can't be an input. Names of keys aren't checked.
[[nodiscard]] std::optional<std::string> NormalizeInput(std::string_view text);

// True if an input, in that form, is of the right kind for an action.
[[nodiscard]] bool CanStart(std::string_view input, ActionKind kind);

enum class System { kWindows, kMacOs, kLinux };

// Why an input can't be given to any action.
enum class Reserved {
  kBySystem,  // The system would act on it first.
  kForMenus,  // It opens a menu of the window.
  kForFocus,  // It goes to the next field.
};
[[nodiscard]] std::optional<Reserved> WhyReserved(std::string_view input, System system);

// Which input starts which action. An input is text such as "Ctrl+Left", "Shift+Right+Drag",
// "Left+Click", "Left+DoubleClick", "Wheel", "Pinch" or "TwoFingers", with held keys in the order
// Ctrl, Shift, Alt. For an action that lasts while a key is held, it is only that key, such as
// "Alt".
class InputMap {
 public:
  // The defaults in docs/ui.md, except for the actions in `custom`, which have only the inputs
  // given there. If those are the default of another action in the same list, they are taken from
  // it. If two actions in `custom` have the same input, the first by ID gets it. Unknown actions
  // are ignored.
  explicit InputMap(const CustomInputs& custom = {});

  // The action for an input, or nothing.
  std::optional<std::string_view> ActionFor(std::string_view input,
                                            bool is_editing_mesh = false) const;
  // The action in the same list as `action` that has an input, which may be `action` itself.
  std::optional<std::string_view> OwnerBeside(std::string_view action,
                                              std::string_view input) const;

  // All inputs of an action. Empty if it has none, or doesn't exist.
  std::vector<std::string> InputsFor(std::string_view action) const;

  // True if every input does the same.
  friend bool operator==(const InputMap&, const InputMap&) = default;

 private:
  using Actions = std::map<std::string, std::string, std::less<>>;  // By input.

  Actions& ListOf(std::string_view action) { return IsForMesh(action) ? for_mesh_ : usual_; }
  const Actions& ListOf(std::string_view action) const {
    return IsForMesh(action) ? for_mesh_ : usual_;
  }

  Actions usual_;
  Actions for_mesh_;
};

// Changes for the user. Each returns the new inputs. Those that are the same as the defaults are
// left out, so that the profile only has what was changed.

// Gives an action one more input, and takes it from the action in the same list that has it, if
// any.
[[nodiscard]] CustomInputs WithInput(const CustomInputs& custom, std::string_view action,
                                     const std::string& input);
[[nodiscard]] CustomInputs WithoutInput(const CustomInputs& custom, std::string_view action,
                                        std::string_view input);
// Gives actions their defaults again. What the user gave to another action stays there.
[[nodiscard]] CustomInputs WithDefaults(CustomInputs custom,
                                        std::span<const std::string_view> actions);

// The default inputs of an action.
[[nodiscard]] std::vector<std::string> DefaultInputsFor(std::string_view action);

}  // namespace mulciber

#endif  // MULCIBER_CORE_INPUT_INPUT_MAP_H_
