#include "tool_tips.h"

#include <QCoreApplication>
#include <QString>
#include <array>

namespace mulciber {
namespace {

struct ToolText {
  const char* id;
  const char* text;
};
constexpr std::array kTexts = {
    ToolText{"file.open", QT_TRANSLATE_NOOP("Tips", "Opens a project or a 3D model from a file.")},
    ToolText{"file.save", QT_TRANSLATE_NOOP("Tips", "Saves the document to its file.")},
    ToolText{"file.open_in_slicer",
             QT_TRANSLATE_NOOP("Tips",
                               "Opens the model in the program that prepares it for "
                               "printing. Settings, Slicer, has others.")},
    ToolText{"edit.undo", QT_TRANSLATE_NOOP("Tips", "Takes back the last change.")},
    ToolText{"edit.redo",
             QT_TRANSLATE_NOOP("Tips", "Makes the change again that was taken back last.")},
    ToolText{"insert.box", QT_TRANSLATE_NOOP("Tips", "Inserts a box.")},
    ToolText{"insert.cylinder", QT_TRANSLATE_NOOP("Tips", "Inserts a cylinder.")},
    ToolText{"insert.cone", QT_TRANSLATE_NOOP("Tips", "Inserts a cone.")},
    ToolText{"insert.pyramid", QT_TRANSLATE_NOOP("Tips", "Inserts a pyramid with four sides.")},
    ToolText{"insert.sphere", QT_TRANSLATE_NOOP("Tips", "Inserts a sphere.")},
    ToolText{"insert.wedge", QT_TRANSLATE_NOOP("Tips", "Inserts a wedge, like a ramp.")},
    ToolText{
        "insert.hexagonal_prism",
        QT_TRANSLATE_NOOP("Tips", "Inserts a prism with six sides, like a nut without its hole.")},
    ToolText{
        "insert.tetrahedron",
        QT_TRANSLATE_NOOP("Tips", "Inserts a tetrahedron, which has four triangles as sides.")},
    ToolText{"insert.torus",
             QT_TRANSLATE_NOOP("Tips", "Inserts a torus, a ring with a round profile.")},
    ToolText{"insert.tube",
             QT_TRANSLATE_NOOP("Tips", "Inserts a tube, a cylinder with a hole through it.")},
    ToolText{"file.add",
             QT_TRANSLATE_NOOP("Tips", "Adds the objects of other files to this document.")},
    ToolText{"insert.text",
             QT_TRANSLATE_NOOP("Tips", "Inserts text as an object. It can be changed later.")},
    ToolText{"insert.text_on_face",
             QT_TRANSLATE_NOOP("Tips", "Puts text on a flat face, raised or cut in.")},
    ToolText{
        "insert.outline",
        QT_TRANSLATE_NOOP("Tips",
                          "Draws lines, arcs, rectangles and circles, and raises, cuts or turns "
                          "them into a solid.")},
    ToolText{"view.work_plane",
             QT_TRANSLATE_NOOP(
                 "Tips",
                 "Chooses a face or plane that new shapes stand on and that heights are measured "
                 "from.")},
    ToolText{
        "insert.screw_hole",
        QT_TRANSLATE_NOOP("Tips", "Makes holes that fit screws, with room for the head or a nut.")},
    ToolText{"holes",
             QT_TRANSLATE_NOOP(
                 "Tips", "Adds a shape to the selected object that will be taken away from it.")},
    ToolText{"arrange.move", QT_TRANSLATE_NOOP("Tips", "Shows arrows that move the selection.")},
    ToolText{"arrange.rotate", QT_TRANSLATE_NOOP("Tips", "Shows rings that turn the selection.")},
    ToolText{"arrange.scale",
             QT_TRANSLATE_NOOP("Tips", "Shows handles that make the selection larger or smaller.")},
    ToolText{"edit.duplicate", QT_TRANSLATE_NOOP("Tips", "Makes a copy of the selection.")},
    ToolText{
        "edit.copies",
        QT_TRANSLATE_NOOP("Tips", "Makes several copies in a row, in a grid or around a center.")},
    ToolText{"mirror",
             QT_TRANSLATE_NOOP(
                 "Tips",
                 "Turns the selection into its mirror image, in the direction that you choose.")},
    ToolText{"arrange.place_against",
             QT_TRANSLATE_NOOP("Tips", "Moves an object until one of its faces lies on another.")},
    ToolText{"push",
             QT_TRANSLATE_NOOP("Tips",
                               "Moves the selection in one direction until it touches something.")},
    ToolText{"plugin_tools", QT_TRANSLATE_NOOP("Tips", "Has the tools of your plugins.")},
    ToolText{"align",
             QT_TRANSLATE_NOOP(
                 "Tips",
                 "Lines up the objects with the one that was selected first, or makes the gaps "
                 "between them equal.")},
    ToolText{
        "arrange.settle",
        QT_TRANSLATE_NOOP(
            "Tips",
            "Moves each selected object straight down or up, so that it stands on the plate.")},
    ToolText{"arrange.lay_face",
             QT_TRANSLATE_NOOP(
                 "Tips", "Turns an object so that the face that you click lies on the plate.")},
    ToolText{"arrange.on_plates",
             QT_TRANSLATE_NOOP("Tips", "Finds a place on the plates for all objects.")},
    ToolText{"edit.group",
             QT_TRANSLATE_NOOP("Tips",
                               "Makes one object of the selected ones, which stay as its parts.")},
    ToolText{"edit.ungroup",
             QT_TRANSLATE_NOOP("Tips", "Makes an object of each part of the group.")},
    ToolText{
        "arrange.snap_to_objects",
        QT_TRANSLATE_NOOP(
            "Tips", "While you move something, it stops where it lines up with other objects.")},
    ToolText{"arrange.snap_to_grid",
             QT_TRANSLATE_NOOP("Tips",
                               "While you move something, it goes from line to line of the grid.")},
    ToolText{"edit.merge", QT_TRANSLATE_NOOP("Tips", "Makes one solid of the selected objects.")},
    ToolText{"edit.subtract",
             QT_TRANSLATE_NOOP("Tips", "Cuts the object that was selected first with the others.")},
    ToolText{"edit.subtract_from_all",
             QT_TRANSLATE_NOOP(
                 "Tips", "Takes the selection away from every other object that it overlaps.")},
    ToolText{"edit.intersect",
             QT_TRANSLATE_NOOP("Tips", "Keeps only what the selected objects have in common.")},
    ToolText{"edit.join",
             QT_TRANSLATE_NOOP(
                 "Tips", "Joins objects that lie against each other. Holes that meet stay open.")},
    ToolText{"edit.split", QT_TRANSLATE_NOOP("Tips", "Cuts the selection in two along a plane.")},
    ToolText{"edit.move_face", QT_TRANSLATE_NOOP("Tips", "Pulls a flat face out or pushes it in.")},
    ToolText{"edit.round_edges",
             QT_TRANSLATE_NOOP("Tips",
                               "Rounds sharp edges or makes them flat, by an exact size. Click an "
                               "edge, or a face for all edges around it.")},
    ToolText{"edit.thread",
             QT_TRANSLATE_NOOP("Tips",
                               "Makes a screw thread. Click the wall of a round hole or pin, or a "
                               "flat face for a new one.")},
    ToolText{"edit.hollow",
             QT_TRANSLATE_NOOP(
                 "Tips", "Leaves only a wall of the selected objects, and can add drain holes.")},
    ToolText{"edit.thicken",
             QT_TRANSLATE_NOOP("Tips",
                               "Gives surfaces that aren't closed a second side, so that the "
                               "selected objects become solid.")},
    ToolText{"edit.offset",
             QT_TRANSLATE_NOOP("Tips",
                               "Moves the whole surface of the selected objects out or in by an "
                               "exact distance, so that parts fit into each other.")},
    ToolText{"edit.simplify",
             QT_TRANSLATE_NOOP("Tips", "Makes the selected objects of fewer triangles.")},
    ToolText{"edit.smooth",
             QT_TRANSLATE_NOOP("Tips", "Evens out the surface of the selected objects.")},
    ToolText{
        "edit.extrude_down",
        QT_TRANSLATE_NOOP(
            "Tips",
            "Removes what is below a height, and goes straight down from there to the plate.")},
    ToolText{"edit.paint_brush",
             QT_TRANSLATE_NOOP("Tips",
                               "Paints where you drag, with an edge that is round even on large "
                               "triangles.")},
    ToolText{"edit.color",
             QT_TRANSLATE_NOOP("Tips", "Colors objects, parts or faces that you click.")},
    ToolText{"select.faces",
             QT_TRANSLATE_NOOP("Tips", "Selects faces that you click, to color them together.")},
    ToolText{"edit.cut_holes",
             QT_TRANSLATE_NOOP("Tips", "Cuts the holes that are parts of the selected objects.")},
    ToolText{"edit.separate",
             QT_TRANSLATE_NOOP("Tips", "Makes an object of each piece that touches no other.")},
    ToolText{"edit.repair",
             QT_TRANSLATE_NOOP(
                 "Tips",
                 "Finds and mends faults, such as gaps in the surface. With nothing selected, in "
                 "all objects.")},
    ToolText{"edit.mesh",
             QT_TRANSLATE_NOOP(
                 "Tips", "Selects and changes vertices, edges, triangles and shells of one part.")},
    ToolText{"mesh.vertices", QT_TRANSLATE_NOOP("Tips", "Selects the corners of triangles.")},
    ToolText{"mesh.edges", QT_TRANSLATE_NOOP("Tips", "Selects the sides of triangles.")},
    ToolText{"mesh.triangles", QT_TRANSLATE_NOOP("Tips", "Selects triangles.")},
    ToolText{"mesh.shells", QT_TRANSLATE_NOOP("Tips", "Selects whole pieces that hang together.")},
    ToolText{"mesh.brush",
             QT_TRANSLATE_NOOP("Tips", "Selects what you sweep over with the button held.")},
    ToolText{"mesh.lasso",
             QT_TRANSLATE_NOOP(
                 "Tips", "The drag that puts a box around something draws a free line instead.")},
    ToolText{"mesh.grow", QT_TRANSLATE_NOOP("Tips", "Adds what is right beside the selection.")},
    ToolText{"mesh.shrink", QT_TRANSLATE_NOOP("Tips", "Takes the rim of the selection away.")},
    ToolText{"mesh.connected",
             QT_TRANSLATE_NOOP("Tips", "Selects everything that hangs together with it.")},
    ToolText{"mesh.extract",
             QT_TRANSLATE_NOOP(
                 "Tips", "Makes an object or a part of what is selected, in the same place.")},
    ToolText{
        "mesh.extrude",
        QT_TRANSLATE_NOOP("Tips", "Pulls what is selected out of the surface, or pushes it in.")},
    ToolText{"mesh.line_up",
             QT_TRANSLATE_NOOP("Tips", "Puts the selected vertices on a plane or a line.")},
    ToolText{"mesh.merge",
             QT_TRANSLATE_NOOP("Tips", "Makes one vertex of several, in their middle.")},
    ToolText{"mesh.add_faces",
             QT_TRANSLATE_NOOP("Tips",
                               "Closes an outline of open edges, or builds a bridge between two.")},
    ToolText{
        "mesh.divide",
        QT_TRANSLATE_NOOP("Tips", "Makes four triangles of each. The surface stays where it is.")},
    ToolText{
        "mesh.remesh",
        QT_TRANSLATE_NOOP("Tips", "Makes triangles of one size and shape. The outline stays.")},
    ToolText{"mesh.simplify",
             QT_TRANSLATE_NOOP("Tips",
                               "Makes fewer triangles of the selected ones. The outline stays.")},
    ToolText{"mesh.smooth",
             QT_TRANSLATE_NOOP("Tips", "Evens out the selected surface. The outline stays.")},
    ToolText{"mesh.wrap", QT_TRANSLATE_NOOP(
                              "Tips",
                              "Builds a new surface for what is selected, for places that can't be "
                              "repaired otherwise. With nothing selected, for the whole part.")},
    ToolText{
        "mesh.thicken",
        QT_TRANSLATE_NOOP("Tips",
                          "Gives a surface that isn't closed a second side, so that it is a solid. "
                          "For the selected shells, or the whole part.")},
    ToolText{"mesh.repair",
             QT_TRANSLATE_NOOP("Tips", "Goes through the faults of the mesh, and repairs them.")},
    ToolText{"select.invert",
             QT_TRANSLATE_NOOP("Tips", "Selects what isn't selected, and nothing else.")},
    ToolText{"edit.delete", QT_TRANSLATE_NOOP("Tips", "Deletes what is selected.")},
    ToolText{"view.zoom_to_fit", QT_TRANSLATE_NOOP("Tips", "Shows everything.")},
    ToolText{"view.zoom_to_selection",
             QT_TRANSLATE_NOOP("Tips", "Moves closer to what is selected.")},
    ToolText{"view.shaded", QT_TRANSLATE_NOOP("Tips", "Shows surfaces only.")},
    ToolText{"view.edges",
             QT_TRANSLATE_NOOP("Tips", "Shows surfaces and the edges of their triangles.")},
    ToolText{"view.wireframe", QT_TRANSLATE_NOOP("Tips", "Shows only the edges of the triangles.")},
    ToolText{"view.xray", QT_TRANSLATE_NOOP("Tips", "Shows surfaces that you can see through.")},
    ToolText{"view.smooth_shading",
             QT_TRANSLATE_NOOP("Tips",
                               "Shows bent surfaces as if they were round. Off, each triangle can "
                               "be seen, as it is printed.")},
    ToolText{"perspective",
             QT_TRANSLATE_NOOP("Tips", "What is farther away looks smaller, as for the eye.")},
    ToolText{"orthographic",
             QT_TRANSLATE_NOOP("Tips",
                               "The same length looks the same at any distance, as in a drawing.")},
    ToolText{
        "view.section",
        QT_TRANSLATE_NOOP("Tips", "Cuts the view open to look inside. The objects stay whole.")},
    ToolText{"view.measure", QT_TRANSLATE_NOOP("Tips", "Measures distances, angles and holes.")},
    ToolText{"view.dimensions",
             QT_TRANSLATE_NOOP("Tips", "Shows the measurements that you kept, or hides them.")},
    ToolText{
        "view.check_fit",
        QT_TRANSLATE_NOOP("Tips", "Marks where objects overlap, or are too close to each other.")},
    ToolText{"view.balance",
             QT_TRANSLATE_NOOP("Tips", "Shows the center of mass, and what would fall over.")},
    ToolText{"view.overhangs",
             QT_TRANSLATE_NOOP("Tips", "Marks what is too flat to be printed without supports.")},
    ToolText{"view.thin_walls",
             QT_TRANSLATE_NOOP("Tips", "Marks walls that are too thin to be printed well.")},
    ToolText{"view.isolate",
             QT_TRANSLATE_NOOP("Tips",
                               "Hides everything that isn't selected, until you click it again.")},
    ToolText{"view.show_faults",
             QT_TRANSLATE_NOOP("Tips", "Marks faults on the surface of objects.")},
    ToolText{"view.show_cube",
             QT_TRANSLATE_NOOP("Tips",
                               "Shows the cube in the corner. Click its sides to turn the view.")},
    ToolText{"view.dark_for_now",
             QT_TRANSLATE_NOOP("Tips",
                               "Switches between dark and light until Mulciber closes. What it "
                               "starts with is chosen in the settings.")},
    ToolText{"view.show_object_list", QT_TRANSLATE_NOOP("Tips", "Shows the list of objects.")},
    ToolText{"view.switch_mode.preview",
             QT_TRANSLATE_NOOP("Tips", "Shows the plates of the printer.")},
    ToolText{"view.switch_mode.design",
             QT_TRANSLATE_NOOP("Tips", "Shows an endless ground instead of the plates.")},
};

}  // namespace

QVariantMap ToolTips() {
  QVariantMap result;
  for (const ToolText& item : kTexts) {
    result.insert(QString::fromUtf8(item.id), QCoreApplication::translate("Tips", item.text));
  }
  return result;
}

}  // namespace mulciber
