#ifndef MULCIBER_CORE_INPUT_INPUT_MAP_H_
#define MULCIBER_CORE_INPUT_INPUT_MAP_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

// The fixed IDs of actions. They are written to the user's profile, so they must never change.
namespace action {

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

inline constexpr std::string_view kSelect = "select.click";
inline constexpr std::string_view kToggleSelected = "select.toggle";
inline constexpr std::string_view kSelectBox = "select.box";
inline constexpr std::string_view kSelectAll = "select.all";
inline constexpr std::string_view kClearSelection = "select.clear";

inline constexpr std::string_view kMoveTool = "arrange.move";
inline constexpr std::string_view kRotateTool = "arrange.rotate";
inline constexpr std::string_view kScaleTool = "arrange.scale";
inline constexpr std::string_view kSettle = "arrange.settle";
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
inline constexpr std::string_view kSwitchAxes = "arrange.switch_axes";
inline constexpr std::string_view kPlacePivot = "arrange.place_pivot";
inline constexpr std::string_view kMerge = "edit.merge";
inline constexpr std::string_view kSubtract = "edit.subtract";
inline constexpr std::string_view kIntersect = "edit.intersect";
inline constexpr std::string_view kSplit = "edit.split";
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
// For as long as its keys are held.
inline constexpr std::string_view kWithoutSnapping = "arrange.without_snapping";

inline constexpr std::string_view kCut = "edit.cut";
inline constexpr std::string_view kCopy = "edit.copy";
inline constexpr std::string_view kPaste = "edit.paste";
inline constexpr std::string_view kDuplicate = "edit.duplicate";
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

// The inputs that the user chose, by action. An action with an empty list has no input.
using CustomInputs = std::map<std::string, std::vector<std::string>, std::less<>>;

// Puts an input that a person wrote, such as "shift + ctrl+left+drag", in the form that InputMap
// uses. Nothing if it can't be an input. Names of keys aren't checked.
[[nodiscard]] std::optional<std::string> NormalizeInput(std::string_view text);

// Which input starts which action. An input is text such as "Ctrl+Left", "Shift+Right+Drag",
// "Left+Click", "Wheel", "Pinch" or "TwoFingers", with held keys in the order Ctrl, Shift, Alt. For
// an action that lasts while a key is held, it is only that key, such as "Alt".
class InputMap {
 public:
  // The defaults in docs/ui.md, except for the actions in `custom`, which have only the inputs
  // given there. If those are the default of another action, they are taken from it. If two actions
  // in `custom` have the same input, the first by ID gets it. Unknown actions are ignored.
  explicit InputMap(const CustomInputs& custom = {});

  // The action for an input, or nothing.
  std::optional<std::string_view> ActionFor(std::string_view input) const;

  // All inputs of an action. Empty if it has none, or doesn't exist.
  std::vector<std::string> InputsFor(std::string_view action) const;

 private:
  std::map<std::string, std::string, std::less<>> actions_by_input_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_INPUT_INPUT_MAP_H_
