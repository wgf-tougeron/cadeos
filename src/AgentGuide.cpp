#include "AgentGuide.h"

/// The guide for AI agents (MCP get_guide, cadeos --agent-guide).
QString agentGuideText() {
    return QString::fromUtf8(R"GUIDE(# Acting on Cadeos

From the command line (no setup): every tool below is `cadeos --call <target> <tool> '<json arguments>'`.
- target cadeos-1, cadeos-2...: a Cadeos open on this computer (cadeos --list), live: the user sees it, Ctrl+Z
  undoes it. Steps 1 and 6 below apply (begin_work, end_work).
- target a study file (x.cdos): worked on without a window (a new file: a new study), saved after each call;
  several calls at once: cadeos --batch <target> calls.json ([{"tool": "run_operation", "arguments": {...}}]),
  the first that fails stops them and the file stays unchanged. Images (get_view_image): --out view.png.
- A study file only read: cadeos --read x.cdos [--uid n] [--journal].

1. begin_work with a short message: the user sees "Agent working: <message>" and a Stop button; their
   clicks and keys wait (they can still turn the camera). Everything until end_work is ONE undo step.
2. Look first: get_selection, get_object (with sub_shapes for faces / edges), get_history, get_view_image.
3. list_operations: every operation and its tabs; list_operations with op (and primitive): the fields (shapes
   it takes) and values of that one.
4. run_operation:
   - op: the name list_operations gives ("Extrusion", "Fillet", "New primitive" with primitive "box"...)
   - tab: index or label ("Components", "Vector"...), when the operation has tabs
   - inputs: {field name: [references]}; a reference is a uid (12), a name ("Box_1"), a sub-shape
     ("Box_1:face_3", "12:face:3") or {"uid": 12, "type": "face", "index": 3}
   - values: {value name: value} (numbers, true / false for options, the text or index of a choice,
     "#rrggbb" for colors); values not given keep their default
   - name: the new object's name (optional)
   It answers with the journal entry: what was made / changed / deleted (uids), and a "warning" when the
   result was made but looks wrong (a fusion still giving several solids: tangent or touching surfaces): check
   it (get_object counts) before going on. Operations that change objects in place (Fillet, Scale, Split,
   Rotation, Gear teeth...) make a new version of the object, with a new uid ("changed" in the answer: use it
   from then on); the version before stays as a ghost (hidden, its parent). "copy": true makes a new object.
   - folder: a folder path ("dice", "parts/dice") where the new objects go (made if missing), or "#<uid>":
     the folder with that unique id (list_objects gives each folder's uid; it stays when renamed or moved)
5. delete_objects, rename_object, select (to show the user what you mean), create_folder, move_to_folder
   (folders are the tree's: list_objects shows them), set_visibility (per 3D view: list_views),
   set_selectable (active or not: an inactive object cannot be clicked), set_display (points, edges,
   faces, connections per view), set_colors (random / reset), rename_folder, delete_folders, set_camera
   (standard views, fit all or on objects: then get_view_image). All of these, showing and hiding
   included, are undone by Ctrl+Z like the operations (one step for a whole begin_work ... end_work).
6. end_work. If an action answers that the user stopped you, stop and tell them. Several agents may use the
   same Cadeos: while one works (begin_work ... end_work), the others' changes are refused until it is done
   (reading stays free).

Hints:
- Tool schemas: if a parameter the guide names seems missing, read the tool's schema again (get_study gives
  Cadeos's version; a Cadeos started again may have new tools).
- Locked objects (locked: true) are the user's protection: they cannot be changed, deleted or renamed, and
  there is no way for you to unlock them. Ask the user, or work on a copy ("copy": true where offered).
- Sketches: create_sketch (plane "XY", "XZ", "YZ", a planar face or {origin, normal, xDirection}), elements in
  the plane's coordinates [u, v]: segment {a, b}, arc {center, start, end} (counterclockwise), circle {center,
  radius}, point {at}, ellipse {center, vertex, otherRadius}, spline {points, interpolate, startTangent /
  endTangent: [du, dv] imposed at its ends (interpolated splines), e.g. to join another curve smoothly}, path
  (Bezier, as in Inkscape) {"type": "spline", "bezier": true, "points": node, handle, handle, node... (3k + 1:
  k cubic pieces), "nodes": ["corner" | "smooth" | "symmetric", one per node]};
  "auxiliary": true for construction lines. Ends at the same place are made coincident automatically (they share
  their vertex: closed contours; "autoCoincident": false to keep them apart). Constraints refer to elements by index: {"type", "first": [element, part], "second": ...},
  part = "start", "end", "center", "curve", or with an index: [element, "point", index] (a spline's point),
  [element, "handle", index] (a path's handle line, from its node to its point index: horizontal, vertical,
  parallel... like a segment) (element -1 = the plane's origin); types: coincident, horizontal,
  vertical, parallel, perpendicular, tangent, equal, distance, horizontalDistance, verticalDistance, radius,
  angle (degrees), anchor (a point fixed at "target"); dimensions take "value" (or "measure": true). Example,
  a 120 x 80 rectangle with a corner at the origin: four segments chained by coincident ends, horizontal /
  vertical, a coincident of segment 0's start with [-1, "start"], distance 120 on segment 0 (first [0, "curve"]
  alone: its length), 80 on segment 1.
  get_sketch shows a sketch (and the degrees of freedom left); edit_sketch changes it: {"dimensions": [{"index":
  9, "value": 160}]} for dimensions, or new elements / constraints. A sketch's lines are then used by run_operation (New face, Extrusion...).
- "Do as in this file": read_study_file (path) gives its objects and journal; with uid, how that object was
  made. Run the same operations here (run_operation), with this study's objects as inputs.
- To redo an object with another value: get_history gives the operations and their values; run the
  same operation with the new value on the same inputs, then delete_objects the old result if asked.
- Cylinder, cone, torus: their "Axis" (an edge) or "Axis DX / DY / DZ" values give their direction (Z by
  default). An object moved or turned keeps its parameters as made and gets a placement: get_object shows the
  placement, the placed base and the axis.
- Measures are objects too (get_measures); a measure's parents are what it measures.
- Parameters: set_parameters {"L": 4, "W": "L / 2"} fills the study's Parameters table; run_operation values may
  then be expressions ("L / 2 + 0.1"). With "parametric": true in run_operation the object keeps its operation
  (inputs and expressions): changing a parameter makes it out of date and Update all makes it again, its parametric
  children after it. Make a whole chain parametric (every step "parametric": true).
- A sub-shape name is only valid while its object is unchanged: read it again after a change.
)GUIDE");
}
