// The MCP server's tools: what an AI agent running on this machine can ask Cadeos
// (read only for now): the study, the selection, the tree, an object's geometry and
// lineage, its history (the journal), the measures, an image of the view, the
// operations and what their panels ask.
#include "AgentServer.h"
#include "NumberEdit.h"
#include "Expression.h"
#include "Log.h"
#include "MainWindow.h"
#include "MainWindowShared.h"
#include "AgentGuide.h"
#include "OpPanel.h"
#include "Study.h"
#include "Sketch.h"
#include "Viewer.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <gp_Quaternion.hxx>
#include <V3d_TypeOfOrientation.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <QApplication>
#include <QBuffer>
#include <QEvent>
#include <QMenuBar>
#include <QMenu>
#include <QToolBar>
#include <QCursor>
#include <QClipboard>
#include <QDialog>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTimer>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QStatusBar>
#include <QTreeWidget>
#include <cmath>

/// "face", "edge"... (sub-shape names: Box_1:face_3).
const char* typeName(TopAbs_ShapeEnum type) {
    switch (type) {
        case TopAbs_COMPOUND: return "compound";
        case TopAbs_COMPSOLID: return "compsolid";
        case TopAbs_SOLID: return "solid";
        case TopAbs_SHELL: return "shell";
        case TopAbs_FACE: return "face";
        case TopAbs_WIRE: return "wire";
        case TopAbs_EDGE: return "edge";
        case TopAbs_VERTEX: return "vertex";
        default: return "shape";
    }
}

namespace {


/// A coordinate without the noise of the last digits.
double clean(double v) {
    if (std::abs(v) < 1e-12) return 0;
    const double scale = std::pow(10.0, 12 - int(std::ceil(std::log10(std::abs(v)))));
    return std::round(v * scale) / scale;
}
QJsonArray xyz(const gp_XYZ& p) {
    return QJsonArray{clean(p.X()), clean(p.Y()), clean(p.Z())};
}
QJsonArray xyz(const gp_Pnt& p) {
    return xyz(p.XYZ());
}
QJsonArray xyz(const gp_Dir& d) {
    return xyz(d.XYZ());
}

/// A face's geometry: its surface (type and parameters), area, center.
QJsonObject faceInfo(const TopoDS_Face& face) {
    QJsonObject o;
    try {
        BRepAdaptor_Surface s(face);
        const bool reversed = face.Orientation() == TopAbs_REVERSED;
        switch (s.GetType()) {
            case GeomAbs_Plane: {
                const gp_Pln p = s.Plane();
                o["surface"] = "plane";
                o["origin"] = xyz(p.Location());
                o["normal"] = xyz(reversed ? p.Axis().Direction().Reversed() : p.Axis().Direction());  // outward
                break;
            }
            case GeomAbs_Cylinder: {
                const gp_Cylinder c = s.Cylinder();
                o["surface"] = "cylinder";
                o["axisOrigin"] = xyz(c.Location());
                o["axisDirection"] = xyz(c.Axis().Direction());
                o["radius"] = clean(c.Radius());
                break;
            }
            case GeomAbs_Cone: {
                const gp_Cone c = s.Cone();
                o["surface"] = "cone";
                o["apex"] = xyz(c.Apex());
                o["axisDirection"] = xyz(c.Axis().Direction());
                o["semiAngleDeg"] = clean(c.SemiAngle() * 180 / M_PI);
                o["refRadius"] = clean(c.RefRadius());
                break;
            }
            case GeomAbs_Sphere: {
                const gp_Sphere sp = s.Sphere();
                o["surface"] = "sphere";
                o["center"] = xyz(sp.Location());
                o["radius"] = clean(sp.Radius());
                break;
            }
            case GeomAbs_Torus: {
                const gp_Torus t = s.Torus();
                o["surface"] = "torus";
                o["center"] = xyz(t.Location());
                o["axisDirection"] = xyz(t.Axis().Direction());
                o["majorRadius"] = clean(t.MajorRadius());
                o["minorRadius"] = clean(t.MinorRadius());
                break;
            }
            case GeomAbs_BSplineSurface: o["surface"] = "bspline"; break;
            case GeomAbs_BezierSurface: o["surface"] = "bezier"; break;
            case GeomAbs_SurfaceOfRevolution: o["surface"] = "revolution"; break;
            case GeomAbs_SurfaceOfExtrusion: o["surface"] = "extrusion"; break;
            case GeomAbs_OffsetSurface: o["surface"] = "offset"; break;
            default: o["surface"] = "other"; break;
        }
        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        o["area"] = clean(props.Mass());
        o["center"] = xyz(props.CentreOfMass());
    } catch (const Standard_Failure&) {
        o["surface"] = "invalid";
    }
    return o;
}

/// An edge's geometry: its curve (type and parameters), length, ends.
QJsonObject edgeInfo(const TopoDS_Edge& edge) {
    QJsonObject o;
    try {
        if (BRep_Tool::Degenerated(edge)) return QJsonObject{{"curve", "degenerated"}};
        BRepAdaptor_Curve c(edge);
        switch (c.GetType()) {
            case GeomAbs_Line: o["curve"] = "line"; break;
            case GeomAbs_Circle: {
                const gp_Circ circ = c.Circle();
                o["curve"] = "circle";
                o["center"] = xyz(circ.Location());
                o["normal"] = xyz(circ.Axis().Direction());
                o["radius"] = clean(circ.Radius());
                break;
            }
            case GeomAbs_Ellipse: {
                const gp_Elips e = c.Ellipse();
                o["curve"] = "ellipse";
                o["center"] = xyz(e.Location());
                o["normal"] = xyz(e.Axis().Direction());
                o["majorRadius"] = clean(e.MajorRadius());
                o["minorRadius"] = clean(e.MinorRadius());
                break;
            }
            case GeomAbs_BSplineCurve: o["curve"] = "bspline"; break;
            case GeomAbs_BezierCurve: o["curve"] = "bezier"; break;
            default: o["curve"] = "other"; break;
        }
        GProp_GProps props;
        BRepGProp::LinearProperties(edge, props);
        o["length"] = clean(props.Mass());
        TopoDS_Vertex v1, v2;
        TopExp::Vertices(edge, v1, v2, true);
        if (!v1.IsNull()) o["start"] = xyz(BRep_Tool::Pnt(v1));
        if (!v2.IsNull()) o["end"] = xyz(BRep_Tool::Pnt(v2));
    } catch (const Standard_Failure&) {
        o["curve"] = "invalid";
    }
    return o;
}

QByteArray png(const QImage& image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

}  // namespace

QJsonObject MainWindow::objectInfo(const Part* p, const QString& subShapes, int max) const {
    QJsonObject o{{"uid", p->uid}, {"name", p->name}, {"kind", prim::kindId(p->kind)}};
    const QColor color = QColor::fromRgbF(p->color.Red(), p->color.Green(), p->color.Blue());
    o["color"] = color.name();
    o["visible"] = p->lookIn(activeViewId()).visible;
    QJsonArray views;
    for (int v : viewIds())
        if (p->lookIn(v).visible) views.append(v);
    o["visibleIn"] = views;
    o["selectable"] = p->selectable;
    if (isLocked(p)) o["locked"] = true;  // (by the user: an agent can neither change nor unlock it)
    if (p->live) o["live"] = true;  // (made again while parts are dragged or played)
    if (p->ghost) o["ghost"] = true;  // (hidden: what other objects are made from)
    QJsonArray parents, children;
    for (qint64 uid : p->parents)
        if (const Part* q = partByUid(uid)) parents.append(journalRef(q));
    for (const auto& up : myParts)
        if (std::find(up->parents.begin(), up->parents.end(), p->uid) != up->parents.end())
            children.append(journalRef(up.get()));
    o["parents"] = parents;
    o["children"] = children;
    if (p->kind == PrimKind::PartFile) {  // a Part: its pieces and joints (mates may take them; changed in its study)
        QJsonArray pieces, joints;
        for (const Part* q : partFilePieces(p, true))
            (q->kind == PrimKind::Mate ? joints : pieces).append(QJsonObject{{"uid", q->uid}, {"name", q->name}});
        o["pieces"] = pieces;
        o["joints"] = joints;
        o["file"] = partFilePath(p);
    }
    const bool placed = p->placement.Form() != gp_Identity;
    if (placed) {  // moved / turned since it was made: its shape is its geometry so placed
        gp_Vec axis;
        double angle = 0;
        p->placement.GetRotation().GetVectorAndAngle(axis, angle);
        QJsonObject pl{{"translation", xyz(p->placement.TranslationPart())}};
        if (std::abs(angle) > 1e-12) {
            pl["rotationAxis"] = xyz(gp_Dir(axis));
            pl["rotationAngleDeg"] = clean(angle * 180 / M_PI);
        }
        o["placement"] = pl;
    }
    if (p->isParametric()) {  // a primitive: its parameters (before its placement)
        const gp_Pnt base(p->base[0], p->base[1], p->base[2]);
        QJsonObject params{{prim::baseLabel(p->kind), xyz(base)}};
        const auto defs = prim::params(p->kind);
        for (size_t i = 0; i < defs.size() && i < 3; ++i) params[defs[i].label] = p->params[i];
        if (placed) params["note"] = "before the placement; placed: see placedBase / axis";
        o["parameters"] = params;
        if (placed) o["placedBase"] = xyz(base.Transformed(p->placement));
        if (p->kind == PrimKind::Cylinder || p->kind == PrimKind::Cone || p->kind == PrimKind::Torus)
            o["axis"] = xyz(gp::DZ().Transformed(p->placement));
    }
    if (p->kind == PrimKind::Measure) {
        static const char* types[] = {"distance", "dx", "dy", "dz", "angle", "radius"};
        o["measure"] = types[int(p->measureType)];
        double value = 0;
        if (measureOf(*p, value)) o["value"] = clean(value);
    }
    const TopoDS_Shape& s = p->shape;
    if (s.IsNull()) {
        o["shapeType"] = "none";
        return o;
    }
    o["shapeType"] = typeName(s.ShapeType());
    QJsonObject counts;
    for (const auto& [t, plural] : {std::pair{TopAbs_SOLID, "solids"}, {TopAbs_SHELL, "shells"}, {TopAbs_FACE, "faces"},
                                    {TopAbs_WIRE, "wires"}, {TopAbs_EDGE, "edges"}, {TopAbs_VERTEX, "vertices"}})
        counts[plural] = subShapeMap(p, t).Extent();
    o["counts"] = counts;
    if (counts["vertices"].toInt() > 0) {
        Bnd_Box box;
        BRepBndLib::Add(s, box);
        if (!box.IsVoid()) {
            double x0, y0, z0, x1, y1, z1;
            box.Get(x0, y0, z0, x1, y1, z1);
            o["boundingBox"] = QJsonObject{{"min", xyz(gp_Pnt(x0, y0, z0))}, {"max", xyz(gp_Pnt(x1, y1, z1))}};
        }
    }
    try {
        GProp_GProps props;
        if (counts["solids"].toInt() > 0) {
            BRepGProp::VolumeProperties(s, props);
            o["volume"] = clean(props.Mass());
            o["center"] = xyz(props.CentreOfMass());
        }
        if (counts["faces"].toInt() > 0) {
            GProp_GProps surface;
            BRepGProp::SurfaceProperties(s, surface);
            o["area"] = clean(surface.Mass());
            if (!o.contains("center")) o["center"] = xyz(surface.CentreOfMass());
        } else if (counts["edges"].toInt() > 0) {
            GProp_GProps linear;
            BRepGProp::LinearProperties(s, linear);
            o["length"] = clean(linear.Mass());
            o["center"] = xyz(linear.CentreOfMass());
        }
    } catch (const Standard_Failure&) {
    }
    if (s.ShapeType() == TopAbs_VERTEX) o["point"] = xyz(BRep_Tool::Pnt(TopoDS::Vertex(s)));
    // Its sub-shapes, named like in the journal (Box_1:face_3: index from 1).
    const std::map<QString, TopAbs_ShapeEnum> kinds = {
        {"faces", TopAbs_FACE}, {"edges", TopAbs_EDGE}, {"vertices", TopAbs_VERTEX}, {"solids", TopAbs_SOLID}};
    if (const auto k = kinds.find(subShapes); k != kinds.end()) {
        const TopTools_IndexedMapOfShape& map = subShapeMap(p, k->second);
        QJsonArray list;
        const QString single = subShapes == "vertices" ? QString("vertex") : subShapes.chopped(1);  // face, edge...
        for (int i = 1; i <= map.Extent() && i <= max; ++i) {
            QJsonObject item;
            if (k->second == TopAbs_FACE) item = faceInfo(TopoDS::Face(map(i)));
            else if (k->second == TopAbs_EDGE) item = edgeInfo(TopoDS::Edge(map(i)));
            else if (k->second == TopAbs_VERTEX) item["point"] = xyz(BRep_Tool::Pnt(TopoDS::Vertex(map(i))));
            else {
                GProp_GProps props;
                BRepGProp::VolumeProperties(map(i), props);
                item["volume"] = clean(props.Mass());
                item["center"] = xyz(props.CentreOfMass());
            }
            item["name"] = QString("%1:%2_%3").arg(p->name, single).arg(i);
            item["index"] = i;
            list.append(item);
        }
        o[subShapes] = list;
        if (map.Extent() > max) o["truncated"] = QString("%1 of %2 %3").arg(max).arg(map.Extent()).arg(subShapes);
    }
    return o;
}

QJsonArray MainWindow::operationCatalog() {
    if (!myOpCatalog.isEmpty() || myPanel || mySketching) return myOpCatalog;
    DLOG_SLOW("MainWindow::operationCatalog");
    // Each operation is opened with nothing selected, described, cancelled: one event
    // loop turn, nothing drawn, no undo step; the selection comes back.
    const Channel saved = captureSelection();
    myTree->clearSelection();
    myKeptSubShapes.clear();
    myViewer->context()->ClearSelected(Standard_False);
    auto describe = [this](const QJsonObject& head) {
        if (!myOpPanel) return;
        QJsonObject d = myOpPanel->describe();
        for (auto it = head.begin(); it != head.end(); ++it) d[it.key()] = it.value();
        myOpCatalog.append(d);
        finishOperation(false);
    };
    const PrimKind kind = myPrimKind;
    const QScopedValueRollback describing(myDescribing, true);  // no preview computed, nothing drawn
    const QScopedValueRollback agent(myAgentStart, true);       // no selection taken
    for (const auto& [op, title] : opTitles()) {
        if (op == Op::Sketch || op == Op::Primitive || agentHidden(op)) continue;
        startOp(op);
        describe(QJsonObject{{"op", title}});
    }
    for (PrimKind k : primitiveKinds()) {
        if (k == PrimKind::Point) continue;  // New point
        myPrimKind = k;
        startOp(Op::Primitive);
        describe(QJsonObject{{"op", "New primitive"}, {"primitive", prim::kindId(k)}, {"title", myOpTitle}});
    }
    myPrimKind = kind;
    restoreSelection(saved);
    return myOpCatalog;
}

/// The view an agent names ("view": its number; none: the active one); null with `error` if there is none such.
Viewer* MainWindow::agentView(const QJsonObject& args, QString& error) {
    if (!args.contains("view")) return myViewer;
    for (Viewer* v : myViews)
        if (v->id() == args["view"].toInt()) return v;
    error = "No such view (list_views).";
    return nullptr;
}

namespace {
/// A tool's input schema: these properties, these required.
QJsonObject agentSchema(const QJsonObject& properties = {}, const QJsonArray& required = {}) {
    QJsonObject s{{"type", "object"}, {"properties", properties}};
    if (!required.isEmpty()) s["required"] = required;
    return s;
}
}  // namespace

void MainWindow::setupAgentServer() {
    if (myAgentServer) return;
    myAgentServer = new AgentServer(this);
    // During a call the views draw nothing, then once at its end (issue 235: an object made by an agent was drawn
    // again and again, a second each); not get_view_image (it draws the view).
    connect(myAgentServer, &AgentServer::toolFinished, this, [this] {
        myAgentActing = false;
        for (Viewer* v : myViews) v->setFrozen(false);
    });
    connect(myAgentServer, &AgentServer::toolCalled, this, [this](const QString& name) {
        myAgentActing = true;
        if (name != "get_view_image" && name != "set_camera" && name != "save_video")  // (framed / filmed as it is)
            for (Viewer* v : myViews) v->setFrozen(true);
        dlog::write("agent", "tool " + name);
        statusBar()->showMessage("Agent: " + name, 2000);
    });
    myAgentServer->setInstructions(
        "Cadeos is a B-Rep CAD application (OpenCascade) open on the user's screen. Every object has a uid "
        "(stable, never reused) and a name; its sub-shapes are named like Box_1:face_3 (index from 1 in the "
        "object's map of faces, edges, vertices or solids). Lengths are in the study's length unit (get_study), "
        "angles in degrees, Z is up. Objects know their closest existing parents; the journal records every "
        "operation with its inputs and values (get_history: how an object was built). Start with get_selection "
        "when the user speaks of what is selected; get_object gives the geometry; get_view_image shows what the "
        "user sees. To change the study: begin_work (the user then waits, with a Stop button), run_operation "
        "(list_operations tells what each one asks), delete_objects, rename_object, select, create_folder, "
        "move_to_folder, create_sketch / get_sketch / edit_sketch, set_display, set_colors, set_camera, rename_folder, delete_folders, set_visibility, set_selectable (list_views: the 3D views), import_files, then end_work: all of it is one step the user can undo (open_study: another study, not undoable). Read get_guide once before acting.");

    addAgentReadingTools();
    addAgentWorkTools();
    addAgentDisplayTools();
    addAgentSketchTools();
    addAgentFilesTools();
}

/// An agent's action refused now (another agent working, the user busy): why, in `error`.
bool MainWindow::agentRefused(QString& error) const {
    error = agentRefusal();
    return !error.isEmpty();
}

/// The agents' tools: what agents read (the study, objects, views, operations).
void MainWindow::addAgentReadingTools() {
    using Tool = AgentServer::Tool;

    myAgentServer->addTool(Tool{
        "get_study", "The study: its file, length unit, number of objects, Cadeos version.", agentSchema(),
        [this](const QJsonObject&, QString&) {
            return QJsonArray{AgentServer::json(QJsonObject{
                {"file", myStudyPath.isEmpty() ? QString("(not saved)") : QFileInfo(myStudyPath).fileName()},
                {"path", myStudyPath.isEmpty() ? QString() : QFileInfo(myStudyPath).absoluteFilePath()},
                {"lengthUnit", myUnitMeters ? "m" : "mm"},
                {"objects", int(myParts.size())},
                {"journalEntries", myJournal.size()},
                {"operationOpen", myOpPanel ? myOpTitle : QString()},
                {"version", QCoreApplication::applicationVersion()}})};
        }});

    myAgentServer->addTool(Tool{
        "get_selection",
        "What the user selected: whole objects (uid, name, kind, shape type), folders, and sub-shapes (their object's "
        "uid, name like Box_1:face_3, type, index).",
        agentSchema(), [this](const QJsonObject&, QString&) {
            QJsonArray objects, folders, subs;
            for (QTreeWidgetItem* it : myTree->selectedItems()) {
                if (const Part* p = partOf(it))
                    objects.append(QJsonObject{{"uid", p->uid},
                                               {"name", p->name},
                                               {"kind", prim::kindId(p->kind)},
                                               {"shapeType", p->shape.IsNull() ? "none" : typeName(p->shape.ShapeType())}});
                else if (isCollection(it) && !isLabel(it))
                    folders.append(it->text(kColName));
            }
            for (const SubShape& s : selectedSubShapes()) {
                if (!s.part) continue;
                QJsonObject ref = shapeRef(s.part, s.shape);
                ref["shapeType"] = typeName(s.shape.ShapeType());
                subs.append(ref);
            }
            return QJsonArray{AgentServer::json(QJsonObject{{"objects", objects}, {"folders", folders}, {"subShapes", subs}})};
        }});

    myAgentServer->addTool(Tool{
        "list_objects",
        "The scene tree: folders (with their content) and objects (uid, name, kind, shape type, visible in the active "
        "view, the views showing it, selectable (active), parent uids).",
        agentSchema(), [this](const QJsonObject&, QString&) {
            auto visibleIn = [this](const Part* p) {
                QJsonArray views;
                for (int v : viewIds())
                    if (p->lookIn(v).visible) views.append(v);
                return views;
            };
            std::function<QJsonValue(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) -> QJsonValue {
                if (const Part* p = partOf(it)) {
                    QJsonArray parents;
                    for (qint64 u : p->parents) parents.append(u);
                    return QJsonObject{{"uid", p->uid},
                                       {"name", p->name},
                                       {"kind", prim::kindId(p->kind)},
                                       {"shapeType", p->shape.IsNull() ? "none" : typeName(p->shape.ShapeType())},
                                       {"visible", p->lookIn(activeViewId()).visible},
                                       {"visibleIn", visibleIn(p)},
                                       {"selectable", p->selectable},
                                       {"locked", isLocked(p)},
                                       {"parents", parents}};
                }
                if (isLabel(it)) return QJsonValue();
                QJsonArray children;
                for (int i = 0; i < it->childCount(); ++i)
                    if (const QJsonValue v = walk(it->child(i)); !v.isNull()) children.append(v);
                return QJsonObject{{"folder", it->text(kColName)}, {"uid", itemUid(it)}, {"children", children}};
            };
            QJsonArray tree;
            for (int i = 0; i < myTree->topLevelItemCount(); ++i)
                if (const QJsonValue v = walk(myTree->topLevelItem(i)); !v.isNull()) tree.append(v);
            return QJsonArray{AgentServer::json(tree)};
        }});

    myAgentServer->addTool(Tool{
        "get_object",
        "An object by uid: kind, shape type, counts of sub-shapes, bounding box, volume / area / length, center, "
        "primitive parameters, measure value, parents and children. With sub_shapes = faces, edges, vertices or "
        "solids: each one's geometry (surface / curve type and parameters, area, length, ends...).",
        agentSchema({{"uid", QJsonObject{{"type", "integer"}}},
                {"sub_shapes", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"faces", "edges", "vertices", "solids"}}}},
                {"max", QJsonObject{{"type", "integer"}, {"description", "at most this many sub-shapes (default 200)"}}}},
               {"uid"}),
        [this](const QJsonObject& args, QString& error) {
            const Part* p = partByUid(args["uid"].toInteger());
            if (!p) {
                error = "No object with this uid.";
                return QJsonArray();
            }
            return QJsonArray{AgentServer::json(objectInfo(p, args["sub_shapes"].toString(), args["max"].toInt(200)))};
        }});

    myAgentServer->addTool(Tool{
        "get_history",
        "How an object was built: the journal entries leading to its current state, in order (each: operation, tab, "
        "inputs with uid and the name of the time, values as typed, what it made / changed / deleted). Inputs may be "
        "objects deleted since.",
        agentSchema({{"uid", QJsonObject{{"type", "integer"}}}}, {"uid"}), [this](const QJsonObject& args, QString& error) {
            const qint64 uid = args["uid"].toInteger();
            if (!partByUid(uid)) {
                error = "No object with this uid.";
                return QJsonArray();
            }
            QJsonArray entries;
            for (int i : historyOf({uid})) entries.append(myJournal[i]);
            return QJsonArray{AgentServer::json(entries)};
        }});

    myAgentServer->addTool(Tool{
        "get_measures",
        "The measure objects (distances, angles, radii the user placed): uid, name, type, value, and the objects "
        "measured (parents).",
        agentSchema(), [this](const QJsonObject&, QString&) {
            QJsonArray list;
            for (const auto& up : myParts)
                if (up->kind == PrimKind::Measure) list.append(objectInfo(up.get(), QString(), 0));
            return QJsonArray{AgentServer::json(QJsonObject{{"lengthUnit", myUnitMeters ? "m" : "mm"}, {"measures", list}})};
        }});

    myAgentServer->addTool(Tool{
        "get_view_image",
        "An image (PNG) of a 3D view (default: the active one), as the user sees it, rendered at the width asked "
        "(the view's proportions kept).",
        agentSchema({{"width", QJsonObject{{"type", "integer"}, {"description", "pixels wide, 64 to 2000 (default 1000)"}}},
                {"view", QJsonObject{{"type", "integer"}, {"description", "the view's number (list_views)"}}}}),
        [this](const QJsonObject& args, QString& error) {
            Viewer* viewer = agentView(args, error);
            if (!viewer) return QJsonArray();
            const int width = std::clamp(args["width"].toInt(1000), 64, 2000);
            QImage image = viewer->image(width);
            if (image.isNull()) {
                error = "The view could not be captured.";
                return QJsonArray();
            }
            return QJsonArray{AgentServer::image(png(image))};
        }});

    myAgentServer->addTool(Tool{
        "save_video",
        "A video of the active view while the assembly plays (its active motors): from one time to another (seconds), "
        "speed = seconds of the assembly per second of video, frames per second, width in pixels; written to path "
        "(.mp4, .webm or .gif, by ffmpeg). The parts go back where they were.",
        agentSchema({{"path", QJsonObject{{"type", "string"}}}, {"from", QJsonObject{{"type", "number"}}},
                {"to", QJsonObject{{"type", "number"}}}, {"speed", QJsonObject{{"type", "number"}}},
                {"fps", QJsonObject{{"type", "number"}}}, {"width", QJsonObject{{"type", "integer"}}}}),
        [this](const QJsonObject& args, QString& error) {
            VideoSettings v;
            v.path = args["path"].toString();
            v.from = args["from"].toDouble(0);
            v.to = args["to"].toDouble(6);
            v.speed = args["speed"].toDouble(1);
            v.fps = args["fps"].toDouble(25);
            v.width = std::clamp(args["width"].toInt(960), 64, 2000);
            if (v.path.isEmpty() || QFileInfo(v.path).isRelative()) {
                error = "path: an absolute file path (.mp4, .webm or .gif).";
                return QJsonArray();
            }
            if (!saveVideo(v, &error)) return QJsonArray();
            return QJsonArray{AgentServer::json(QJsonObject{{"saved", v.path}})};
        }});

    myAgentServer->addTool(Tool{
        "list_operations",
        "Without op: every operation Cadeos has (op, primitive id for New primitive, title, tabs). With op (and "
        "primitive): what its panel asks: tabs (the ways of defining it), input fields (name, label, single / set / "
        "list of shapes, accepted types, tab, optional) and values (name, label, number / integer / choice / option / "
        "color, tab, default). Tab -1: common to all tabs.",
        agentSchema({{"op", QJsonObject{{"type", "string"}}}, {"primitive", QJsonObject{{"type", "string"}}}}),
        [this](const QJsonObject& args, QString& error) {
            const QJsonArray catalog = operationCatalog();
            if (catalog.isEmpty()) {
                error = "Not now: an operation or a sketch is open in Cadeos.";
                return QJsonArray();
            }
            const QString op = args["op"].toString(), primitive = args["primitive"].toString();
            if (op.isEmpty()) {  // the short list
                QJsonArray list;
                for (const QJsonValue& v : catalog) {
                    const QJsonObject o = v.toObject();
                    QJsonObject item{{"op", o["op"]}};
                    if (o.contains("primitive")) item["primitive"] = o["primitive"];
                    if (o.contains("title")) item["title"] = o["title"];
                    if (o.contains("tabs")) item["tabs"] = o["tabs"];
                    list.append(item);
                }
                return QJsonArray{AgentServer::json(list)};
            }
            for (const QJsonValue& v : catalog) {
                const QJsonObject o = v.toObject();
                const bool sameOp = o["op"].toString().compare(op, Qt::CaseInsensitive) == 0 ||
                                    o["title"].toString().compare(op, Qt::CaseInsensitive) == 0;
                if (sameOp && (primitive.isEmpty() || o["primitive"].toString() == primitive)) {
                    // Its help (the panel's "?"): what it is for, per tab, and an example (run_operation steps, "$k":
                    // the k-th step's object, "$k:edge_3" one of its sub-shapes).
                    QJsonObject answer = o;
                    const QJsonObject help = operationHelp()[o["title"].toString()].toObject();
                    if (!help.isEmpty()) answer["help"] = help;
                    return QJsonArray{AgentServer::json(answer)};
                }
            }
            error = "Unknown operation " + op + " (list_operations without op gives them).";
            return QJsonArray();
        }});

    myAgentServer->addTool(Tool{
        "read_study_file",
        "Reads another Cadeos study file (*.cdos) without opening it: its objects (uid, name, kind, shape type, "
        "bounding box, parents) and its journal. With uid: that object's history in the file (how it was made, "
        "operations and values); with journal = true: the whole journal. To do the same in the open study, run the "
        "same operations (run_operation) on the matching objects here.",
        agentSchema({{"path", QJsonObject{{"type", "string"}, {"description", "the .cdos file (absolute, or ~/...)"}}},
                {"uid", QJsonObject{{"type", "integer"}}},
                {"journal", QJsonObject{{"type", "boolean"}}}},
               {"path"}),
        [](const QJsonObject& args, QString& error) {
            const QJsonObject result = readStudyFile(args, error);
            if (result.isEmpty()) return QJsonArray();
            return QJsonArray{AgentServer::json(result)};
        }});

    myAgentServer->addTool(Tool{
        "get_guide", "How to act on Cadeos (read it once before the first change).", agentSchema(),
        [](const QJsonObject&, QString&) {
            return QJsonArray{AgentServer::text(agentGuideText())};
        }});
}

/// The agents' tools: what agents change (work, operations, objects, folders, selection, undo).
void MainWindow::addAgentWorkTools() {
    using Tool = AgentServer::Tool;

    myAgentServer->addTool(Tool{
        "begin_work",
        "Starts a piece of work: the user sees your message and a Stop button, their input waits; everything until "
        "end_work is one undo step. Ends by itself after 2 minutes without a call.",
        agentSchema({{"message", QJsonObject{{"type", "string"}, {"description", "what you are doing, a few words"}}}}),
        [this](const QJsonObject& args, QString& error) {
            if (myAgentWorking && myAgentServer->currentSession() != myAgentOwner) {
                error = "Another agent is working (\"" + myAgentMessage + "\"): wait until it is done, or ask the user.";
                return QJsonArray();
            }
            if (myPanel || mySketching) {
                error = "The user is in an operation or a sketch: ask them to finish it first.";
                return QJsonArray();
            }
            myAgentOwner = myAgentServer->currentSession();
            beginAgentWork(args["message"].toString());
            return QJsonArray{AgentServer::text("Working. Call end_work when done.")};
        }});

    myAgentServer->addTool(Tool{
        "end_work", "Ends the piece of work: the user gets Cadeos back; it is one undo step for them.", agentSchema(),
        [this](const QJsonObject&, QString& error) {
            if (myAgentWorking && myAgentServer->currentSession() != myAgentOwner) {
                error = "This work is another agent's: only it can end it.";
                return QJsonArray();
            }
            const bool was = myAgentWorking;
            endAgentWork(false);
            return QJsonArray{AgentServer::text(was ? "Done: the user has Cadeos back." : "No work was going on.")};
        }});

    myAgentServer->addTool(Tool{
        "run_operation",
        "Runs an operation as if the user filled its panel and pressed OK (see get_guide). Answers with the journal "
        "entry (what was made / changed / deleted).",
        agentSchema({{"op", QJsonObject{{"type", "string"}}},
                {"primitive", QJsonObject{{"type", "string"}, {"description", "for New primitive: box, cylinder..."}}},
                {"tab", QJsonObject{{"description", "index or label"}}},
                {"inputs", QJsonObject{{"type", "object"}, {"description", "field name -> reference or list of references"}}},
                {"values", QJsonObject{{"type", "object"}, {"description", "value name -> value"}}},
                {"name", QJsonObject{{"type", "string"}}},
                {"folder", QJsonObject{{"type", "string"}, {"description", "folder path for the new objects (made if missing)"}}},
                {"edit", QJsonObject{{"description", "instead of op: an object made by an operation (uid or name, a ghost "
                                     "too), its operation opened again (Edit); the inputs given replace its fields' content"}}},
                {"contours", QJsonObject{{"type", "array"}, {"description", "Fillet (Variable radius): per contour, rows "
                                         "[position 0..1, radius]; Chamfer: per contour {distance, distance1, distance2, "
                                         "distanceA, angle, otherFace}"}}},
                {"pulls", QJsonObject{{"type", "array"}, {"description", "Deform face: per point, [along the normal, dx, dy, dz]"}}},
                {"parametric", QJsonObject{{"type", "boolean"}, {"description", "made as with the Parametric button down: "
                                           "remade by Update when its inputs or the parameters it uses change"}}}},
               {}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            if (!args.contains("op") && !args.contains("edit")) {
                error = "op (or edit) is needed.";
                return QJsonArray();
            }
            // Parametric: as if the button were down for this operation only.
            const bool wasParametric = parametricMode();
            const bool parametric = args.contains("parametric") ? args["parametric"].toBool() : wasParametric;
            if (myParametricAct) myParametricAct->setChecked(parametric);
            const QJsonObject result = runAgentOperation(args, error);
            if (myParametricAct) myParametricAct->setChecked(wasParametric);
            if (!error.isEmpty()) return QJsonArray();
            return QJsonArray{AgentServer::json(result)};
        }});

    myAgentServer->addTool(Tool{
        "set_parameters",
        "Sets the study's parameters (the Parameters table): name -> expression (a number, or arithmetic on other "
        "parameters: \"L / 2\", \"max(D, 2)\"; empty: no value), or name -> {\"expression\": ..., \"public\": false}: "
        "public (the default) or not (a public one is asked when the study is inserted in another: Insert). Values of "
        "run_operation may then be expressions (\"L / 2\"); with \"parametric\": true the objects keep them and follow "
        "the parameters on Update. Answers every parameter.",
        agentSchema({{"parameters", QJsonObject{{"type", "object"},
                                                {"description", "name -> expression or number, or {expression, public}"}}}}, {}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            const QJsonObject given = args["parameters"].toObject();
            for (auto it = given.begin(); it != given.end(); ++it) {
                if (!expr::isName(it.key())) {
                    error = "Not a parameter name: " + it.key() + ".";
                    return QJsonArray();
                }
                const QJsonValue v = it.value().isObject() ? it.value().toObject()["expression"] : it.value();
                const auto existing = std::find_if(myParameters.begin(), myParameters.end(), [&](const Parameter& p) { return p.name == it.key(); });
                if (!v.isUndefined() || existing == myParameters.end())  // ({"public": ...} alone: its expression kept)
                    setParameter(it.key(), v.isDouble() ? NumberEdit::format(v.toDouble()) : v.toString());
                if (it.value().isObject() && it.value().toObject().contains("public")) {
                    for (Parameter& p : myParameters)
                        if (p.name == it.key()) p.isPublic = it.value().toObject()["public"].toBool(true);
                    refreshParametersTable();
                    setModified(true);
                }
            }
            QJsonArray all;
            for (const Parameter& p : myParameters) {
                QJsonObject o{{"name", p.name}, {"expression", p.expression}, {"value", p.value}};
                if (!p.isPublic) o["public"] = false;
                if (p.empty) o["empty"] = true;
                if (!p.error.isEmpty()) o["error"] = p.error;
                all.append(o);
            }
            return QJsonArray{AgentServer::json(QJsonObject{{"parameters", all}})};
        }});

    myAgentServer->addTool(Tool{
        "delete_objects", "Deletes whole objects (references: uids or names).",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}}, {"objects"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            for (const QJsonValue& v : args["objects"].toArray()) {
                Part* p = agentObject(v, error);
                if (!p) return QJsonArray();
                if (isLocked(p)) {
                    error = p->name + " is locked.";
                    return QJsonArray();
                }
                if (p->ghost) {  // (deleting makes a ghost; a ghost goes by itself once nothing is made from it)
                    error = p->name + " is a ghost: ghosts are not deleted.";
                    return QJsonArray();
                }
                if (std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
            }
            QJsonArray refs;
            for (Part* p : parts) refs.append(journalRef(p));
            removeParts(parts);  // (by uid: a ghost forgotten on the way is never used again, issue 216)
            if (!refs.isEmpty()) addJournal({{"kind", "delete"}, {"title", "Delete"}, {"deleted", refs}});
            myViewer->context()->UpdateCurrentViewer();
            updateVisibility();
            refreshProperties();
            setModified(true);
            return QJsonArray{AgentServer::json(QJsonObject{{"deleted", refs}})};
        }});

    myAgentServer->addTool(Tool{
        "create_folder", "Makes a folder (in the tree), at the root or in another folder (path like \"parts/dice\").",
        agentSchema({{"name", QJsonObject{{"type", "string"}}}, {"in", QJsonObject{{"type", "string"}, {"description", "parent folder path"}}}},
               {"name"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            const QString name = args["name"].toString().trimmed();
            if (name.isEmpty() || name.contains('/')) {
                error = "A folder name, without /.";
                return QJsonArray();
            }
            const QString in = args["in"].toString().trimmed();
            const QString path = in.isEmpty() ? name : in + "/" + name;
            QTreeWidgetItem* folder = agentFolder(path, true, error);
            if (!folder) return QJsonArray();
            return QJsonArray{AgentServer::text("Folder " + path + " ready.")};
        }});

    myAgentServer->addTool(Tool{
        "move_to_folder", "Moves whole objects into a folder (path; empty: the root of the tree), at its end.",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}, {"folder", QJsonObject{{"type", "string"}}}}, {"objects", "folder"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            const QString path = args["folder"].toString().trimmed();
            QTreeWidgetItem* folder = path.isEmpty() ? nullptr : agentFolder(path, true, error);
            if (!path.isEmpty() && !folder) return QJsonArray();
            std::vector<QTreeWidgetItem*> items;
            for (const QJsonValue& v : args["objects"].toArray()) {
                Part* p = agentObject(v, error);
                if (!p) return QJsonArray();
                items.push_back(itemFor(p));
            }
            agentMoveItems(items, folder);
            return QJsonArray{AgentServer::text(QString("%1 object(s) moved to %2.").arg(items.size()).arg(path.isEmpty() ? "the root" : path))};
        }});

    myAgentServer->addTool(Tool{
        "rename_folder", "Renames a folder (its path).",
        agentSchema({{"folder", QJsonObject{{"type", "string"}}}, {"name", QJsonObject{{"type", "string"}}}}, {"folder", "name"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            QTreeWidgetItem* folder = agentFolder(args["folder"].toString(), false, error);
            const QString name = args["name"].toString().trimmed();
            if (!folder) return QJsonArray();
            if (name.isEmpty() || name.contains('/')) {
                error = "A folder name, without /.";
                return QJsonArray();
            }
            folder->setText(kColName, name);
            setModified(true);
            return QJsonArray{AgentServer::text("Renamed " + name + ".")};
        }});

    myAgentServer->addTool(Tool{
        "delete_folders", "Deletes folders with everything in them (refused if something in them is locked).",
        agentSchema({{"folders", QJsonObject{{"type", "array"}}}}, {"folders"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<QTreeWidgetItem*> folders;
            for (const QJsonValue& v : args["folders"].toArray()) {
                QTreeWidgetItem* folder = agentFolder(v.toString(), false, error);
                if (!folder) return QJsonArray();
                if (!folder->parent() && folder->text(kColName) == "Origin") {
                    error = "The Origin folder stays (ask the user).";
                    return QJsonArray();
                }
                bool locked = folder->data(kColName, kRoleCollLocked).toBool();
                std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
                    if (const Part* p = partOf(it); p && isLocked(p)) locked = true;
                    for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
                };
                walk(folder);
                if (locked) {
                    error = v.toString() + " holds locked objects (the user's protection).";
                    return QJsonArray();
                }
                folders.push_back(folder);
            }
            const QJsonArray refs = refsOf(folders);
            {
                QSignalBlocker block(myTree);
                for (QTreeWidgetItem* f : folders) removeCollectionItem(f);
            }
            myItemIndexValid = false;
            if (!refs.isEmpty()) addJournal({{"kind", "delete"}, {"title", "Delete"}, {"deleted", refs}});
            myViewer->context()->UpdateCurrentViewer();
            updateVisibility();
            refreshProperties();
            setModified(true);
            return QJsonArray{AgentServer::text(QString("%1 folder(s) and %2 object(s) deleted.").arg(folders.size()).arg(refs.size()))};
        }});

    myAgentServer->addTool(Tool{
        "rename_object", "Renames an object.",
        agentSchema({{"object", QJsonObject{{"description", "uid or name"}}}, {"name", QJsonObject{{"type", "string"}}}},
               {"object", "name"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            Part* p = agentObject(args["object"], error);
            const QString name = args["name"].toString().trimmed();
            if (!p) return QJsonArray();
            if (name.isEmpty()) {
                error = "An empty name.";
                return QJsonArray();
            }
            itemFor(p)->setText(kColName, name);  // journaled, refused if locked (onItemChanged)
            if (p->name != name) {
                error = p->name + " is locked.";
                return QJsonArray();
            }
            return QJsonArray{AgentServer::json(journalRef(p))};
        }});

    myAgentServer->addTool(Tool{
        "select", "Selects objects and sub-shapes in Cadeos (to show the user); an empty list empties the selection.",
        agentSchema({{"shapes", QJsonObject{{"type", "array"}, {"description", "references"}}}}, {"shapes"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            if (myPanel || mySketching) {
                error = "The user is in an operation or a sketch.";
                return QJsonArray();
            }
            Channel c;
            for (const QJsonValue& v : args["shapes"].toArray()) {
                std::pair<TopoDS_Shape, QString> shape;
                if (!agentRef(v, shape, error)) return QJsonArray();
                int index = 0;
                Part* owner = ownerOf(shape.first, index);
                if (!owner) continue;
                if (index == 0) c.parts.push_back(owner->id);
                else c.subShapes.push_back({owner->id, shape.first, shape.second});
            }
            restoreSelection(c);
            noteChange();
            return QJsonArray{AgentServer::text(QString("%1 selected.").arg(c.parts.size() + c.subShapes.size()))};
        }});

    myAgentServer->addTool(Tool{
        "undo", "Undoes the last step (not during a piece of work: end_work first).", agentSchema(),
        [this](const QJsonObject&, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            if (myAgentWorking) {
                error = "Not during a piece of work: end_work first (it is then one step).";
                return QJsonArray();
            }
            undo();
            return QJsonArray{AgentServer::text("Undone.")};
        }});
}

/// The agents' tools: how objects are shown (views, visibility, looks, camera).
void MainWindow::addAgentDisplayTools() {
    using Tool = AgentServer::Tool;

    myAgentServer->addTool(Tool{
        "list_views", "The 3D views: their number, title, which one is active, how many objects each shows.", agentSchema(),
        [this](const QJsonObject&, QString&) {
            QJsonArray views;
            for (size_t i = 0; i < myViews.size(); ++i) {
                const Viewer* v = myViews[i];
                int shown = 0;
                for (const auto& up : myParts) shown += up->lookIn(v->id()).visible ? 1 : 0;
                views.append(QJsonObject{{"view", v->id()},
                                         {"title", i < myViewDocks.size() ? myViewDocks[i]->windowTitle() : QString()},
                                         {"active", v == myViewer},
                                         {"objectsShown", shown}});
            }
            return QJsonArray{AgentServer::json(views)};
        }});

    myAgentServer->addTool(Tool{
        "set_visibility",
        "Shows or hides objects (and the content of folders) in a 3D view: the active one by default, a view number, "
        "or \"all\". Each view has its own visibility. Undoable like any change (Ctrl+Z; inside begin_work / end_work: "
        "part of that one step).",
        agentSchema({{"objects", QJsonObject{{"type", "array"}, {"description", "references"}}},
                {"folders", QJsonObject{{"type", "array"}, {"description", "folder paths: their content"}}},
                {"visible", QJsonObject{{"type", "boolean"}}},
                {"view", QJsonObject{{"description", "a view number or \"all\""}}}},
               {"visible"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            std::vector<int> views;
            if (!agentTargets(args, parts, error) || !agentViews(args["view"], views, error)) return QJsonArray();
            const bool visible = args["visible"].toBool();
            for (Part* p : parts)
                for (int view : views) {
                    Part::ViewLook look = p->lookIn(view);
                    if (visible && !look.visible && p->hasHiddenSubShapes())  // shown again: all its faces
                        refreshGeometry(p, [p] { p->hiddenFaces.clear(); p->hiddenSolids.clear(); });
                    look.visible = visible;
                    p->setLookIn(view, look, viewIds());
                }
            updateVisibility();
            resyncSelection();
            onTreeSelectionChanged();  // (the eyes)
            setModified(true);
            return QJsonArray{AgentServer::text(QString("%1 object(s) %2 in %3 view(s).")
                                                    .arg(parts.size()).arg(visible ? "shown" : "hidden").arg(views.size()))};
        }});

    myAgentServer->addTool(Tool{
        "set_selectable",
        "Activates or deactivates objects (and the content of folders): an inactive object is shown but cannot be "
        "clicked (the pointer column of the tree). Undoable (Ctrl+Z) like set_visibility.",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}, {"folders", QJsonObject{{"type", "array"}}},
                {"selectable", QJsonObject{{"type", "boolean"}}}},
               {"selectable"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            if (!agentTargets(args, parts, error)) return QJsonArray();
            const bool selectable = args["selectable"].toBool();
            for (Part* p : parts) p->selectable = selectable;
            updateVisibility();
            resyncSelection();
            onTreeSelectionChanged();
            setModified(true);
            return QJsonArray{AgentServer::text(QString("%1 object(s) %2.").arg(parts.size()).arg(selectable ? "activated" : "deactivated"))};
        }});

    myAgentServer->addTool(Tool{
        "set_live",
        "Live or not: a live parametric object is made again while parts are dragged or played (Drag, Play "
        "assembly), from where its sources are at each moment (a cable through points following the parts). "
        "Undoable (Ctrl+Z).",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}, {"live", QJsonObject{{"type", "boolean"}}}}, {"objects", "live"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            if (!agentTargets(args, parts, error)) return QJsonArray();
            const bool live = args["live"].toBool();
            QStringList notParametric;
            int n = 0;
            for (Part* p : parts) {
                if (!p->hasRemake() || p->ghost) {
                    notParametric << p->name;
                    continue;
                }
                p->live = live;
                ++n;
            }
            if (n) setModified(true);
            QString said = QString("%1 object(s) %2.").arg(n).arg(live ? "live" : "no longer live");
            if (!notParametric.isEmpty()) said += " Not parametric (no recipe): " + notParametric.join(", ") + ".";
            return QJsonArray{AgentServer::text(said)};
        }});

    myAgentServer->addTool(Tool{
        "set_display",
        "How objects (and the content of folders) are drawn in a 3D view (the active one, a number, or \"all\"): "
        "points, edges, faces, connections (shared edges dashed, wire junctions / free ends marked), each true or "
        "false (those not given stay). Wireframe = edges without faces; shading with edges = both. Undoable.",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}, {"folders", QJsonObject{{"type", "array"}}},
                {"points", QJsonObject{{"type", "boolean"}}}, {"edges", QJsonObject{{"type", "boolean"}}},
                {"faces", QJsonObject{{"type", "boolean"}}}, {"connections", QJsonObject{{"type", "boolean"}}},
                {"view", QJsonObject{{"description", "a view number or \"all\""}}}}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            std::vector<int> views;
            if (!agentTargets(args, parts, error) || !agentViews(args["view"], views, error)) return QJsonArray();
            const std::pair<const char*, int> flags[] = {
                {"points", kShowPoints}, {"edges", kShowEdges}, {"faces", kShowFaces}, {"connections", kShowConnections}, {"orientation", kShowOrientation}};
            for (Part* p : parts)
                for (int view : views) {
                    Part::ViewLook look = p->lookIn(view);
                    int display = look.display;
                    for (const auto& [key, flag] : flags)
                        if (args.contains(key)) display = args[key].toBool() ? display | flag : display & ~flag;
                    if (display == look.display && p->subDisplay.empty()) continue;
                    look.display = display;
                    refreshGeometry(p, [p, look, view, ids = viewIds()] {
                        p->setLookIn(view, look, ids);
                        p->subDisplay.clear();
                    }, false);
                }
            updateVisibility();
            updateDisplayActions();
            setModified(true);
            return QJsonArray{AgentServer::text(QString("%1 object(s) drawn anew in %2 view(s).").arg(parts.size()).arg(views.size()))};
        }});

    myAgentServer->addTool(Tool{
        "set_colors",
        "Colors: \"random\" (matte colors, the same for the same objects in tree order) or \"reset\" (their default "
        "color back), for objects, folders' content or sub-shapes (Box_1:face_3). One color for some shapes: "
        "run_operation \"Change color\". Undoable.",
        agentSchema({{"objects", QJsonObject{{"type", "array"}, {"description", "objects or sub-shapes"}}},
                {"folders", QJsonObject{{"type", "array"}}},
                {"mode", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"random", "reset"}}}}},
               {"mode"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            std::vector<Part*> parts;
            std::vector<SubShape> subs;
            for (const QJsonValue& v : args["objects"].toArray()) {
                std::pair<TopoDS_Shape, QString> shape;
                if (!agentRef(v, shape, error)) return QJsonArray();
                int index = 0;
                Part* owner = ownerOf(shape.first, index);
                if (!owner) continue;
                if (index == 0) parts.push_back(owner);
                else subs.push_back({owner, shape.first, shape.second});
            }
            if (args.contains("folders")) {
                QJsonObject onlyFolders{{"folders", args["folders"]}};
                std::vector<Part*> inFolders;
                if (!agentTargets(onlyFolders, inFolders, error)) return QJsonArray();
                for (Part* p : inFolders)
                    if (std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
            }
            if (parts.empty() && subs.empty()) {
                error = "No object given (objects, folders).";
                return QJsonArray();
            }
            if (args["mode"].toString() == "reset") resetColorsFor(parts, subs);
            else randomColorsFor(parts, subs);
            return QJsonArray{AgentServer::text(QString("%1 object(s), %2 sub-shape(s) colored.").arg(parts.size()).arg(subs.size()))};
        }});

    myAgentServer->addTool(Tool{
        "set_camera",
        "Points a 3D view's camera (the active one, or a view number): a standard view (front, back, left, right, top, "
        "bottom, iso, opposite iso) and / or a fit (\"all\": what is shown; or objects / sub-shapes given: framed on "
        "them). Then get_view_image shows it. (The camera is not part of undo.)",
        agentSchema({{"view", QJsonObject{{"type", "integer"}}},
                {"standard", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"front", "back", "left", "right", "top",
                                                                                 "bottom", "iso", "opposite iso"}}}},
                {"fit", QJsonObject{{"description", "\"all\", or a list of references to frame"}}}}),
        [this](const QJsonObject& args, QString& error) {
            Viewer* viewer = agentView(args, error);
            if (!viewer) return QJsonArray();
            if (args.contains("standard")) {
                static const std::map<QString, V3d_TypeOfOrientation> views = {
                    {"front", V3d_Yneg}, {"back", V3d_Ypos}, {"left", V3d_Xneg}, {"right", V3d_Xpos}, {"top", V3d_Zpos},
                    {"bottom", V3d_Zneg}, {"iso", V3d_XnegYnegZpos}, {"opposite iso", V3d_XposYposZneg}};
                const auto it = views.find(args["standard"].toString().toLower());
                if (it == views.end()) {
                    error = "standard: front, back, left, right, top, bottom, iso or opposite iso.";
                    return QJsonArray();
                }
                viewer->setStandardView(it->second);
            }
            const QJsonValue fit = args["fit"];
            if (fit.isString() && fit.toString() == "all") {
                viewer->fitAll();
            } else if (fit.isArray()) {
                Bnd_Box box;
                for (const QJsonValue& v : fit.toArray()) {
                    std::pair<TopoDS_Shape, QString> shape;
                    if (!agentRef(v, shape, error)) return QJsonArray();
                    BRepBndLib::Add(shape.first, box);
                }
                if (box.IsVoid()) {
                    error = "Nothing to frame.";
                    return QJsonArray();
                }
                viewer->fitBox(box);
            } else if (!fit.isUndefined() && !fit.isNull()) {
                error = "fit: \"all\" or a list of references.";
                return QJsonArray();
            }
            return QJsonArray{AgentServer::text(QString("View %1 set.").arg(viewer->id()))};
        }});
}

/// The agents' tools: sketches.
void MainWindow::addAgentSketchTools() {
    using Tool = AgentServer::Tool;

    myAgentServer->addTool(Tool{
        "get_sketch",
        "A sketch object's content: its plane (origin, normal, xDirection: X of the sketch; Y = normal x X), its "
        "elements (numbered from 0; coordinates in the plane) and constraints (dimensions with their value and the "
        "measured one), and the degrees of freedom left (0: fully constrained). edit_sketch takes the same format.",
        agentSchema({{"object", QJsonObject{{"description", "uid or name"}}}}, {"object"}),
        [this](const QJsonObject& args, QString& error) {
            Part* p = agentObject(args["object"], error);
            if (!p) return QJsonArray();
            sketch::Sketch s;
            if (p->kind != PrimKind::Sketch || !sketch::fromJson(p->sketch, s)) {
                error = p->name + " is not a sketch.";
                return QJsonArray();
            }
            if (p->placement.Form() != gp_Identity) s.plane.Transform(p->placement);  // moved since
            QJsonObject o = agentSketchJson(s);
            o["uid"] = p->uid;
            o["name"] = p->name;
            return QJsonArray{AgentServer::json(o)};
        }});

    myAgentServer->addTool(Tool{
        "create_sketch",
        "Makes a sketch object (see get_guide, Sketches): a plane, elements in its coordinates, constraints and "
        "dimensions; Cadeos solves them and makes its lines. An empty sketch (a plane ready for later) is allowed.",
        agentSchema({{"plane", QJsonObject{{"description", "\"XY\", \"XZ\", \"YZ\", {origin, normal, xDirection} or a planar face"}}},
                {"origin", QJsonObject{{"description", "[x, y, z] or a point (reference), projected on the plane"}}},
                {"elements", QJsonObject{{"type", "array"}}},
                {"constraints", QJsonObject{{"type", "array"}}},
                {"autoCoincident", QJsonObject{{"type", "boolean"}, {"description", "ends at the same place made coincident (default true)"}}},
                {"name", QJsonObject{{"type", "string"}}},
                {"folder", QJsonObject{{"type", "string"}}}},
               {"plane"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            if (myPanel || mySketching) {
                error = "The user is in an operation or a sketch.";
                return QJsonArray();
            }
            sketch::Sketch s;
            QJsonArray inputs;
            if (!agentPlane(args["plane"], args["origin"], s.plane, inputs, error)) return QJsonArray();
            if (!agentSketchContent(args["elements"], args["constraints"], s, error, args["autoCoincident"].toBool(true)))
                return QJsonArray();
            QString why;
            std::vector<int> auxiliary;
            TopoDS_Shape shape;
            if (s.elements.empty()) {
                TopoDS_Compound empty;
                BRep_Builder().MakeCompound(empty);
                shape = empty;
            } else {
                shape = sketch::build(s, &why, &auxiliary);
            }
            if (shape.IsNull()) {
                error = "The sketch makes no shape: " + why;
                return QJsonArray();
            }
            QTreeWidgetItem* folder = nullptr;
            if (!args["folder"].toString().isEmpty() && !(folder = agentFolder(args["folder"].toString(), true, error)))
                return QJsonArray();
            const std::set<int> before = partIds();
            Part* part = makeSketchObject(s, shape, auxiliary, args["name"].toString().trimmed());
            if (folder) agentMoveItems({itemFor(part)}, folder);
            std::vector<qint64> parents;
            for (const QJsonValue& f : inputs)
                for (const QJsonValue& v : f.toObject()["items"].toArray()) parents.push_back(v.toObject()["uid"].toInteger());
            QJsonObject entry{{"kind", "sketch"}, {"title", "New sketch"}};
            if (!inputs.isEmpty()) entry["inputs"] = inputs;
            journalAction(entry, before, parents);
            setModified(true);
            QJsonObject made{{"uid", part->uid}, {"name", part->name}, {"freedom", sketch::freedom(s)}};
            if (myAgentCoincidentsAdded > 0) made["coincidentsAdded"] = myAgentCoincidentsAdded;
            return QJsonArray{AgentServer::json(made)};
        }});

    myAgentServer->addTool(Tool{
        "edit_sketch",
        "Changes a sketch object: dimensions [{index, value}] (only these dimensions change: the simplest way), or "
        "elements (all of them, get_sketch's format) and / or constraints (all of them). Elements given without "
        "constraints: the sketch has none.",
        agentSchema({{"object", QJsonObject{{"description", "uid or name"}}},
                {"dimensions", QJsonObject{{"type", "array"}, {"description", "[{index, value}]: constraints by index"}}},
                {"elements", QJsonObject{{"type", "array"}}},
                {"constraints", QJsonObject{{"type", "array"}}},
                {"autoCoincident", QJsonObject{{"type", "boolean"}}}},
               {"object"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            if (myPanel || mySketching) {
                error = "The user is in an operation or a sketch.";
                return QJsonArray();
            }
            Part* p = agentObject(args["object"], error);
            if (!p) return QJsonArray();
            sketch::Sketch current;
            if (p->kind != PrimKind::Sketch || !sketch::fromJson(p->sketch, current)) {
                error = p->name + " is not a sketch.";
                return QJsonArray();
            }
            if (isLocked(p)) {
                error = p->name + " is locked by the user.";
                return QJsonArray();
            }
            if (p->placement.Form() != gp_Identity) current.plane.Transform(p->placement);
            QJsonObject now = sketch::toJson(current);
            // Dimensions changed by index: the rest as it is.
            if (args.contains("dimensions")) {
                QJsonArray constraints = now["constraints"].toArray();
                for (const QJsonValue& v : args["dimensions"].toArray()) {
                    const QJsonObject d = v.toObject();
                    const int index = d["index"].toInt(-1);
                    if (index < 0 || index >= int(current.constraints.size()) ||
                        !sketch::isDimension(current.constraints[index].type)) {
                        error = QString("No dimension %1 (get_sketch numbers the constraints).").arg(index);
                        return QJsonArray();
                    }
                    if (!d["value"].isDouble()) {
                        error = QString("Dimension %1: a number for its value.").arg(index);
                        return QJsonArray();
                    }
                    QJsonObject c = constraints[index].toObject();
                    c["value"] = d["value"].toDouble();
                    constraints[index] = c;
                }
                now["constraints"] = constraints;
            }
            sketch::Sketch s;
            s.plane = current.plane;
            const QJsonValue elements = args.contains("elements") ? args["elements"] : now["elements"];
            const QJsonValue constraints = args.contains("constraints") ? args["constraints"]
                                           : args.contains("elements") && !args.contains("dimensions") ? QJsonValue(QJsonArray())
                                                                                                         : now["constraints"];
            if (!agentSketchContent(elements, constraints, s, error, args["autoCoincident"].toBool(true))) return QJsonArray();
            QString why;
            std::vector<int> auxiliary;
            TopoDS_Shape shape;
            if (s.elements.empty()) {
                TopoDS_Compound empty;
                BRep_Builder().MakeCompound(empty);
                shape = empty;
            } else {
                shape = sketch::build(s, &why, &auxiliary);
            }
            if (shape.IsNull()) {
                error = "The sketch makes no shape: " + why;
                return QJsonArray();
            }
            updateSketchObject(p, s, shape, auxiliary);
            addJournal({{"kind", "sketch"}, {"title", "Edit sketch"}, {"changed", QJsonArray{journalRef(p)}}});
            setModified(true);
            QJsonObject o = agentSketchJson(s);
            o["uid"] = p->uid;
            o["name"] = p->name;
            return QJsonArray{AgentServer::json(o)};
        }});
}

/// The agents' tools: files (import, export, open, save).
void MainWindow::addAgentFilesTools() {
    using Tool = AgentServer::Tool;

    myAgentServer->addTool(Tool{
        "export_objects",
        "Writes objects (one file each, named after them) and / or folders (one file of all their content) into a "
        "folder (made if missing): format stl (default), vtk, obj, brep, step or iges; stl / vtk / obj: mesh level (default 4: "
        "deviation 10^-4 of each object's size; half levels too; given: objects meshed with other settings are meshed "
        "again with it; not given: an object's own mesh (Triangulate) is written as it is), ascii. Answers the files "
        "written and any problem (needle-like triangles among them).",
        agentSchema({{"objects", QJsonObject{{"type", "array"}}}, {"folders", QJsonObject{{"type", "array"}}},
                {"folder", QJsonObject{{"type", "string"}}}, {"format", QJsonObject{{"type", "string"}}},
                {"level", QJsonObject{{"type", "number"}}}, {"ascii", QJsonObject{{"type", "boolean"}}}},
               {"folder"}),
        [this](const QJsonObject& args, QString& error) {
            if (myPanel || mySketching) {
                error = "The user is in an operation or a sketch.";
                return QJsonArray();
            }
            const QJsonObject result = agentExport(args, error);
            if (!error.isEmpty()) return QJsonArray();
            return QJsonArray{AgentServer::json(result)};
        }});

    // Import files (issue 154): like File > Import, into the target folder.
    myAgentServer->addTool(Tool{
        "import_files",
        "Imports files (STEP, IGES, BREP; the format from the extension), like File > Import: one object per file (a "
        "STEP assembly: a folder of its parts). Answers the objects made and the files that could not be read.",
        agentSchema({{"files", QJsonObject{{"type", "array"}, {"description", "paths (~/ allowed)"}}}}, {"files"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            QStringList files;
            for (const QJsonValue& v : args["files"].toArray()) {
                QString f = v.toString().trimmed();
                if (f.startsWith("~/")) f = QDir::homePath() + f.mid(1);
                if (!f.isEmpty()) files << f;
            }
            if (files.isEmpty()) {
                error = "files: the paths of the files to import.";
                return QJsonArray();
            }
            const std::set<int> before = partIds();
            QStringList failed;
            importFiles(files, &failed);
            QJsonArray made;
            for (QTreeWidgetItem* it : partItems())
                if (const Part* p = partOf(it); p && !before.count(p->id))
                    made.append(QJsonObject{{"uid", p->uid}, {"name", p->name}});
            QJsonObject result{{"made", made}};
            if (!failed.isEmpty()) result["failed"] = QJsonArray::fromStringList(failed);
            return QJsonArray{AgentServer::json(result)};
        }});

    // Open a study (issue 155): refused while the open one has unsaved changes (the user saves or discards first).
    myAgentServer->addTool(Tool{
        "open_study",
        "Opens a .cdos study in place of the open one (refused while it has unsaved changes: ask the user to save it). "
        "Not undoable.",
        agentSchema({{"path", QJsonObject{{"type", "string"}}}}, {"path"}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            QString path = args["path"].toString().trimmed();
            if (path.startsWith("~/")) path = QDir::homePath() + path.mid(1);
            if (path.isEmpty()) {
                error = "path: the study file.";
                return QJsonArray();
            }
            if (myModified) {
                error = "The open study has unsaved changes: ask the user to save or discard them first.";
                return QJsonArray();
            }
            if (!openStudyFile(path, &error)) {
                error = "Could not open " + path + ": " + error;
                return QJsonArray();
            }
            return QJsonArray{AgentServer::text("Opened " + path + ".")};
        }});

    myAgentServer->addTool(Tool{
        "save_study",
        "Saves the study: to its own file, or to path (save as; .cdos). Only when the user asked for it (or when working "
        "on a study file from the command line: cadeos --call <file.cdos> saves by itself).",
        agentSchema({{"path", QJsonObject{{"type", "string"}, {"description", "optional: another file (save as)"}}}}),
        [this](const QJsonObject& args, QString& error) {
            if (agentRefused(error)) return QJsonArray();
            QString path = args["path"].toString().trimmed();
            if (path.startsWith("~/")) path = QDir::homePath() + path.mid(1);
            if (path.isEmpty()) path = myStudyPath;
            if (path.isEmpty()) {
                error = "The study has no file yet: give path.";
                return QJsonArray();
            }
            if (QFileInfo(path).suffix().isEmpty()) path += QString(".") + study::kSuffix;
            if (!(myPanel && myOp == Op::Triangulate)) finishOperation();
            if (!writeStudy(path, QJsonObject(), &error)) {
                error = "Could not save " + path + ": " + error;
                return QJsonArray();
            }
            myStudyPath = QFileInfo(path).absoluteFilePath();
            myModified = false;
            if (mySaveAct) mySaveAct->setEnabled(false);
            updateTitle();
            return QJsonArray{AgentServer::text("Saved " + myStudyPath + ".")};
        }});
}


bool MainWindow::startAgentServer(int port) {
    setupAgentServer();
    if (port <= 0) {
        myAgentServer->stop();
        updateAgentLabel();
        return true;
    }
    // The first free port from there: several Cadeos open at once each get their own
    // (8765, 8766, 8767...), always the same few, known to the agents once and for all.
    QString error;
    const int first = port;
    for (; port < first + 10 && port <= 65535; ++port)
        if (myAgentServer->start(quint16(port), &error)) break;
    if (!myAgentServer->running()) {
        showError(QString("Agents: no free port from %1 (%2)").arg(first).arg(error));
        updateAgentLabel();
        return false;
    }
    dlog::write("agent", QString("MCP server on 127.0.0.1:%1").arg(port));
    updateAgentLabel();
    return true;
}

QString MainWindow::agentServerName(int port) {
    return QString("cadeos-%1").arg(std::max(1, port - 8765 + 1));
}

/// Status bar, after a separator: the server's name (as /mcp shows it in Claude Code), or
/// "MCP (empty)" when agents may not connect. A click: how to connect, or the preferences.
void MainWindow::updateAgentLabel() {
    if (!myAgentLabel) {
        auto* separator = new QFrame;
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);
        statusBar()->addPermanentWidget(separator);
        myAgentLabel = new QLabel;
        myAgentLabel->setObjectName("agentPort");
        struct Click : QObject {
            MainWindow* window;
            explicit Click(MainWindow* w) : window(w) {}
            bool eventFilter(QObject*, QEvent* e) override {
                if (e->type() != QEvent::MouseButtonRelease) return false;
                if (window->myAgentServer && window->myAgentServer->running())
                    window->showAgentHelp(window->myAgentServer->port(), window);
                else
                    QTimer::singleShot(0, window, [w = window] { w->showPreferences("AI agents"); });
                return false;
            }
        };
        myAgentLabel->installEventFilter(new Click(this));
        myAgentLabel->setCursor(Qt::PointingHandCursor);
        statusBar()->addPermanentWidget(myAgentLabel);
    }
    const bool on = myAgentServer && myAgentServer->running();
    myAgentLabel->setText(on ? "MCP " + agentServerName(myAgentServer->port()) : QString("MCP (empty)"));
    // Tree items dragged out of Cadeos: "cadeos-2:Folder/Box_1" (the MCP name), "cadeos:..." without server (issue 163).
    if (auto* tree = dynamic_cast<SceneTree*>(myTree)) tree->setDragPrefix(on ? agentServerName(myAgentServer->port()) : QString("cadeos"));
    myAgentLabel->show();
}

// ---------------------------------------------------------------------------
// Acting
// ---------------------------------------------------------------------------

QString MainWindow::agentRefusal() const {
    if (myAgentWorking && myAgentServer && myAgentServer->currentSession() != myAgentOwner)
        return "Another agent is working (\"" + myAgentMessage + "\"): wait until it is done, or ask the user.";
    if (myAgentStopped) return "The user pressed Stop: stop here and tell them (begin_work starts a new piece of work).";
    if (!myAgentWorking && (myPanel || mySketching)) return "The user is in an operation or a sketch: ask them to finish it.";
    return QString();
}

void MainWindow::beginAgentWork(const QString& message) {
    myAgentStopped = false;
    if (!myAgentBanner) {
        myAgentBanner = new QWidget;
        myAgentBanner->setObjectName("agentBanner");
        myAgentBanner->setStyleSheet("QWidget#agentBanner { background: #f2c14e; border-radius: 3px; }"
                                     " QLabel { color: black; font-weight: bold; }");
        auto* h = new QHBoxLayout(myAgentBanner);
        h->setContentsMargins(8, 1, 2, 1);
        myAgentBannerText = new QLabel;
        h->addWidget(myAgentBannerText);
        auto* stop = new QPushButton("Stop");
        stop->setObjectName("agentStop");
        h->addWidget(stop);
        connect(stop, &QPushButton::clicked, this, [this] { endAgentWork(true); });
        statusBar()->insertPermanentWidget(0, myAgentBanner);
        myAgentIdle = new QTimer(this);
        myAgentIdle->setSingleShot(true);
        myAgentIdle->setInterval(120000);
        connect(myAgentIdle, &QTimer::timeout, this, [this] {
            endAgentWork(false);
            statusBar()->showMessage("The agent stopped answering: Cadeos is yours again.", 8000);
        });
    }
    myAgentMessage = message;
    const QString client = myAgentServer ? myAgentServer->clientName(myAgentOwner) : QString();
    myAgentBannerText->setText("Agent" + (client.isEmpty() ? QString() : " (" + client + ")") + " working" +
                               (message.isEmpty() ? QString() : ": " + message));
    myAgentBanner->show();
    if (!myAgentWorking) {
        // Nothing looks clickable meanwhile: the widget under the cursor left, no hover in the views.
        if (QWidget* under = QApplication::widgetAt(QCursor::pos())) {
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(under, &leave);
            under->update();
        }
        for (Viewer* v : myViews) {
            v->setHoverEnabled(false);
            v->context()->ClearDetected(Standard_True);
        }
        myAgentWorking = true;
        myMenuBar->setEnabled(false);  // grayed: nothing to choose meanwhile (keys are held too)
        finishOperation();
        beginUndoGroup();  // everything until end_work: one step
        dlog::write("agent", "work begins: " + message);
    }
    myAgentIdle->start();
    updateKeyHints();
}

void MainWindow::endAgentWork(bool stoppedByUser) {
    if (myAgentIdle) myAgentIdle->stop();
    if (myAgentBanner) myAgentBanner->hide();
    if (stoppedByUser) myAgentStopped = true;
    if (!myAgentWorking) return;
    myAgentWorking = false;
    myMenuBar->setEnabled(true);
    for (Viewer* v : myViews) v->setHoverEnabled(myHoverAct->isChecked());
    if (myPanel) finishOperation(false);
    myNextUndoLabel = "Agent";
    endUndoGroup();
    myNextUndoLabel.clear();
    dlog::write("agent", stoppedByUser ? "work stopped by the user" : "work ends");
    updateKeyHints();
}

/// While an agent works: the user's keys and clicks wait (the camera stays free: wheel,
/// middle and right buttons in the 3D views), except on the banner (Stop).
bool MainWindow::agentInputBlocked(QObject* watched, QEvent* event) const {
    auto* w = qobject_cast<QWidget*>(watched);
    if (!w || w->window() != this) return false;  // dialogs...
    // Only the banner's Stop: nothing else, the views' cameras neither (the agent's pictures stay as it set them).
    if (myAgentBanner && (w == myAgentBanner || myAgentBanner->isAncestorOf(w))) return false;
    switch (event->type()) {
        case QEvent::ShortcutOverride:
            event->accept();  // no shortcut...
            return true;
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            return true;  // ...and no key
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
            return true;
        case QEvent::ContextMenu:
        case QEvent::DragEnter:
        case QEvent::Drop:
        case QEvent::ToolTip:
        case QEvent::Enter:
        case QEvent::Leave:
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
            return true;  // nothing looks clickable meanwhile
        case QEvent::MouseMove:
            return true;
        default:
            return false;
    }
}

Part* MainWindow::agentObject(const QJsonValue& ref, QString& error) const {
    std::pair<TopoDS_Shape, QString> shape;
    if (!agentRef(ref, shape, error)) return nullptr;
    Part* p = wholePartOf(shape.first);
    if (!p) error = shape.second + " is not a whole object.";
    return p;
}

bool MainWindow::agentRef(const QJsonValue& ref, std::pair<TopoDS_Shape, QString>& out, QString& error) const {
    const Part* part = nullptr;
    QString type;
    int index = 0;
    auto byName = [&](const QString& name) -> const Part* {
        const Part* found = nullptr;
        for (const auto& up : myParts)
            if (up->name == name && !up->ghost) {  // (a ghost: an earlier version, hidden; its uid reaches it)
                if (found) {
                    error = "Several objects are named " + name + ": use the uid.";
                    return nullptr;
                }
                found = up.get();
            }
        if (!found) error = "No object named " + name + ".";
        return found;
    };
    auto object = [&](const QString& text) -> const Part* {  // a uid or a name
        bool number = false;
        const qint64 uid = text.toLongLong(&number);
        if (number) {
            const Part* p = partByUid(uid);
            if (!p) error = QString("No object with the uid %1.").arg(uid);
            return p;
        }
        return byName(text);
    };
    if (ref.isDouble()) {
        part = partByUid(ref.toInteger());
        if (!part) error = QString("No object with the uid %1.").arg(ref.toInteger());
    } else if (ref.isObject()) {
        const QJsonObject o = ref.toObject();
        part = o["uid"].isDouble() ? partByUid(o["uid"].toInteger()) : object(o["uid"].toString());
        if (!part && error.isEmpty()) error = "No such object.";
        type = o["type"].toString();
        index = o["index"].toInt();
    } else if (ref.isString()) {
        const QString text = ref.toString().trimmed();
        const QStringList parts = text.split(':');
        if (parts.size() == 3) {  // 12:face:3
            part = object(parts[0]);
            type = parts[1];
            index = parts[2].toInt();
        } else if (parts.size() == 2) {  // Box_1:face_3
            part = object(parts[0]);
            const int underscore = parts[1].lastIndexOf('_');
            type = parts[1].left(underscore);
            index = parts[1].mid(underscore + 1).toInt();
        } else {
            part = object(text);
        }
    } else {
        error = "A reference is a uid, a name, \"Box_1:face_3\" or {uid, type, index}.";
    }
    if (!part) return false;
    if (part->ghost && part->shape.IsNull()) {  // (a ghost read without its shape: made again to be used)
        QString why;
        if (!const_cast<MainWindow*>(this)->ensureShape(const_cast<Part*>(part), why)) {
            error = part->name + ": " + why;
            return false;
        }
    }
    if (type.isEmpty()) {
        out = {part->shape, part->name};
        return true;
    }
    static const std::map<QString, TopAbs_ShapeEnum> types = {
        {"vertex", TopAbs_VERTEX}, {"edge", TopAbs_EDGE}, {"wire", TopAbs_WIRE}, {"face", TopAbs_FACE},
        {"shell", TopAbs_SHELL}, {"solid", TopAbs_SOLID}};
    const auto t = types.find(type.toLower());
    if (t == types.end()) {
        error = "Unknown sub-shape type " + type + ".";
        return false;
    }
    const TopTools_IndexedMapOfShape& map = subShapeMap(part, t->second);
    if (index < 1 || index > map.Extent()) {
        error = QString("%1 has %2 %3(s): no %3 %4.").arg(part->name).arg(map.Extent()).arg(t->first).arg(index);
        return false;
    }
    out = {map(index), QString("%1:%2_%3").arg(part->name, t->first).arg(index)};
    return true;
}

QJsonObject MainWindow::runAgentOperation(const QJsonObject& args, QString& error) {
    // "edit": an object's own operation opened again (Edit), its inputs / values changed: the object changes (what is
    // made from it becomes out of date), a ghost too.
    Part* edited = nullptr;
    if (args.contains("edit")) {
        const QJsonValue e = args["edit"];
        if (e.isDouble()) edited = partByUid(e.toInteger());
        else
            for (const auto& up : myParts)
                if (up->name == e.toString() && (!edited || edited->ghost)) edited = up.get();
        if (!edited || !edited->hasRemake()) {
            error = "edit: no object made by an operation there (its uid or name).";
            return {};
        }
    }
    // The operation, by its name (or a primitive's).
    const QString name = edited ? edited->remake["op"].toString() : args["op"].toString().trimmed();
    std::optional<Op> op = opOfTitle(name);
    PrimKind prim = myPrimKind;
    if (op == Op::Primitive || !op) {
        const QString id = args["primitive"].toString();
        for (PrimKind k : primitiveKinds())
            if ((!id.isEmpty() && prim::kindId(k) == id) ||
                ("New " + prim::kindName(k)).compare(name, Qt::CaseInsensitive) == 0) {
                op = k == PrimKind::Point ? Op::Point : Op::Primitive;
                prim = k;
            }
    }
    if (!op || (*op == Op::Primitive && args["primitive"].toString().isEmpty() && !name.startsWith("New ", Qt::CaseInsensitive))) {
        error = "Unknown operation " + name + " (list_operations gives them).";
        return {};
    }
    if (*op == Op::Sketch) {
        error = "Sketches: create_sketch / edit_sketch.";
        return {};
    }
    if (agentHidden(*op) && !args["help"].toBool()) {  // (the help's examples: every operation)
        error = "Unknown operation " + name + " (list_operations gives them).";
        return {};
    }
    // The inputs first: a wrong reference changes nothing.
    std::map<QString, std::vector<std::pair<TopoDS_Shape, QString>>> inputs;
    const QJsonObject given = args["inputs"].toObject();
    for (auto it = given.begin(); it != given.end(); ++it) {
        const QJsonArray refs = it.value().isArray() ? it.value().toArray() : QJsonArray{it.value()};
        for (const QJsonValue& v : refs) {
            std::pair<TopoDS_Shape, QString> shape;
            if (!agentRef(v, shape, error)) return {};
            inputs[it.key()].push_back(shape);
        }
    }
    if (myAgentIdle && myAgentWorking) myAgentIdle->start();
    const Channel before = captureSelection();
    clearSelectionNow();  // the panel takes the agent's inputs only
    myPrimKind = prim;
    myAgentStart = true;
    if (edited) editOperation(edited);
    else startOp(*op);
    myAgentStart = false;
    OpPanel* p = myOpPanel;
    auto fail = [&](const QString& why) {
        error = why;
        if (myPanel) finishOperation(false);
        restoreSelection(before);
        return QJsonObject();
    };
    if (!p) return fail("The operation could not start (locked objects?).");
    myMouseModeDone = true;  // no mouse mode, no live point: the values are given
    myPointLive = false;
    for (Viewer* v : myViews) v->setPointProbe(false);
    if (args.contains("tab")) {
        const QJsonObject d = p->describe();
        const QJsonArray tabs = d["tabs"].toArray();
        int tab = args["tab"].isDouble() ? args["tab"].toInt() : -1;
        for (int i = 0; i < tabs.size() && tab < 0; ++i)
            if (tabs[i].toString().compare(args["tab"].toString(), Qt::CaseInsensitive) == 0) tab = i;
        if (tab < 0 || tab >= tabs.size()) return fail("No tab " + args["tab"].toVariant().toString() + ".");
        p->setCurrentTab(tab);
    }
    for (const auto& [field, shapes] : inputs) {
        const int tab = p->fieldTab(field);
        if (tab == -2) {
            QStringList names;
            for (const QJsonValue& f : p->describe()["fields"].toArray())
                names << f.toObject()["name"].toString() + " (" + f.toObject()["label"].toString() + ")";
            return fail("No field " + field + " in " + myOpTitle + "; fields: " + names.join(", ") + ".");
        }
        if (tab >= 0 && tab != p->currentTab()) return fail(QString("The field %1 is in another tab (%2).").arg(field).arg(tab));
        QString why;
        if (!p->setFieldShapes(field, shapes, &why)) return fail(why);
    }
    // Fillet (variable radius), chamfer: each contour's table (as in the journal's recipe), taken by the next compute.
    if (args.contains("contours")) myContourRestore = args["contours"].toArray();
    if (args.contains("pulls")) {  // Deform face: each point's pull [along the normal, dx, dy, dz]
        myPulls.clear();
        for (const QJsonValue& v : args["pulls"].toArray()) {
            const QJsonArray a = v.toArray();
            myPulls.push_back({a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble(), a.at(3).toDouble()});
        }
        myPullTableKey.clear();
    }
    QString why;
    if (!p->setValues(args["values"].toObject(), &why)) return fail(why);
    {  // A cylinder given only its radius: the top radius the same (else it would be a cone with the default one).
        const QJsonObject values = args["values"].toObject();
        if (values.contains("p0") && !values.contains("topRadius") && p->findChild<NumberEdit*>("topRadius") &&
            !p->setValues(QJsonObject{{"topRadius", values["p0"]}}, &why))
            return fail(why);
    }
    if (isInstantOp(*op)) myInstantValue = QStringLiteral("\x01");  // (instant: applied even if the value is the panel's)
    if (args.contains("name")) p->setResultName(args["name"].toString());
    if (!args["folder"].toString().isEmpty()) {  // the new objects go there (made if missing)
        QString why;
        QTreeWidgetItem* folder = agentFolder(args["folder"].toString(), true, why);
        if (!folder) return fail(why);
        myOpFolder = folder;
        p->setFolderName(folder->text(kColName));
    }
    myMouseModeDone = true;
    // The preview off (Duplicate, the aggregates...): the result computed now, like OK does
    // (otherwise the panel only says "Preview off", taken for something missing: issue 135).
    myComputeOnOk = p->hasOption("preview") && !p->option("preview");
    updateOp();
    myComputeOnOk = false;
    if (p->statusIsError()) return fail(p->statusText());
    // Something missing (the panel says what to click), except a result's information.
    const QString warning = myOpWarning;
    if (!p->statusText().isEmpty() && !p->statusIsResult() && warning.isEmpty())
        return fail("Missing: " + p->statusText());
    if (!(p->hasOption("copy") && p->option("copy"))) {  // what the user locked stays as it is
        const QStringList locked = lockedTouched();
        if (!locked.isEmpty())
            return fail("Locked by the user, not changed: " + locked.join(", ") +
                        " (ask the user, or use \"copy\": true where the operation offers it).");
    }
    const QString status = p->statusText();
    if (args["open"].toBool()) {  // (the help's Try it: left open, filled, for the user to see and OK)
        myAgentStart = false;
        myMouseModeDone = false;
        return QJsonObject{{"open", true}};
    }
    const int journalBefore = myJournal.size();
    finishOperation(true);
    if (myPanel) return fail("Not done: " + status);
    if (myJournal.size() == journalBefore) {
        restoreSelection(before);
        error = "Nothing was done" + (status.isEmpty() ? QString(".") : ": " + status);
        return {};
    }
    QJsonObject entry = myJournal.last().toObject();
    QJsonArray made;
    for (const QJsonValue& v : entry["made"].toArray())
        if (const Part* q = partByUid(v.toObject()["uid"].toInteger()))
            made.append(QJsonObject{{"uid", q->uid},
                                    {"name", q->name},
                                    {"kind", prim::kindId(q->kind)},
                                    {"shapeType", q->shape.IsNull() ? "none" : typeName(q->shape.ShapeType())}});
    QJsonObject result{{"journal", entry}, {"made", made}};
    if (!warning.isEmpty()) result["warning"] = warning;  // made all the same: look at it
    return result;
}

QWidget* MainWindow::agentHelpWidget(int port) {
    auto* box = new QWidget;
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    const QString line = QString("claude mcp add --scope user --transport http %1 http://127.0.0.1:%2/mcp")
                             .arg(agentServerName(port)).arg(port);
    layout->addWidget(new QLabel("With Claude Code, run this once:"));
    auto* command = new QPlainTextEdit(line);
    command->setReadOnly(true);
    command->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    command->setLineWrapMode(QPlainTextEdit::NoWrap);
    command->setFixedHeight(command->fontMetrics().lineSpacing() * 2 + 12);
    command->setMinimumWidth(command->fontMetrics().horizontalAdvance(line) + 40);
    layout->addWidget(command);
    layout->addWidget(new QLabel("then quit and resume your Claude session.\nType then /mcp to check the MCP server is active. "
                                 "Choose Reconnect if needed."));
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* copy = new QPushButton("Copy");
    connect(copy, &QPushButton::clicked, box, [line, copy] {
        QGuiApplication::clipboard()->setText(line + "\n");
        copy->setText("Copied");
    });
    buttons->addWidget(copy);
    layout->addLayout(buttons);
    return box;
}

void MainWindow::showAgentHelp(int port, QWidget* parent) {
    QDialog dialog(parent ? parent : this);
    dialog.setWindowTitle("Connecting an AI agent");
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(agentHelpWidget(port));
    auto* close = new QPushButton("Close");
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    auto* row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(close);
    layout->addLayout(row);
    dialog.exec();
}

QTreeWidgetItem* MainWindow::agentFolder(const QString& path, bool create, QString& error) {
    // "#<uid>": the folder with that unique id (list_objects gives it), wherever it is.
    if (path.startsWith('#')) {
        bool number = false;
        const qint64 uid = path.mid(1).toLongLong(&number);
        if (QTreeWidgetItem* found = number ? folderByUid(uid) : nullptr) return found;
        error = "No folder with uid " + path.mid(1) + " (list_objects gives the folders' uids).";
        return nullptr;
    }
    QTreeWidgetItem* folder = nullptr;
    for (const QString& name : path.split('/', Qt::SkipEmptyParts)) {
        QTreeWidgetItem* found = nullptr;
        const int count = folder ? folder->childCount() : myTree->topLevelItemCount();
        for (int i = 0; i < count && !found; ++i) {
            QTreeWidgetItem* it = folder ? folder->child(i) : myTree->topLevelItem(i);
            if (isCollection(it) && !isLabel(it) && it->text(kColName) == name) found = it;
        }
        if (!found) {
            if (!create) {
                error = "No folder " + path + ".";
                return nullptr;
            }
            found = addCollection(name, true, true, folder);
            found->setExpanded(true);
            myItemIndexValid = false;
            setModified(true);
        }
        folder = found;
    }
    if (!folder) error = "An empty folder path.";
    return folder;
}

bool MainWindow::agentTargets(const QJsonObject& args, std::vector<Part*>& parts, QString& error) {
    auto add = [&](Part* p) {
        if (std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
    };
    for (const QJsonValue& v : args["objects"].toArray()) {
        Part* p = agentObject(v, error);
        if (!p) return false;
        add(p);
    }
    for (const QJsonValue& v : args["folders"].toArray()) {
        QTreeWidgetItem* folder = agentFolder(v.toString(), false, error);
        if (!folder) return false;
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
            if (Part* p = partOf(it)) add(p);
            for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
        };
        walk(folder);
    }
    if (parts.empty()) error = "No object given (objects, folders).";
    return !parts.empty();
}

bool MainWindow::agentViews(const QJsonValue& view, std::vector<int>& views, QString& error) const {
    if (view.isUndefined() || view.isNull()) {
        views = {activeViewId()};
        return true;
    }
    if (view.toString() == "all") {
        views = viewIds();
        return true;
    }
    const int id = view.isDouble() ? view.toInt() : view.toString().toInt();
    const std::vector<int> ids = viewIds();
    if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
        error = "No such view (list_views).";
        return false;
    }
    views = {id};
    return true;
}

void MainWindow::agentMoveItems(const std::vector<QTreeWidgetItem*>& items, QTreeWidgetItem* folder) {
    {
        QSignalBlocker block(myTree);
        for (QTreeWidgetItem* it : items) {
            if (QTreeWidgetItem* parent = it->parent()) parent->removeChild(it);
            else myTree->takeTopLevelItem(myTree->indexOfTopLevelItem(it));
            if (folder) folder->addChild(it);
            else myTree->addTopLevelItem(it);
        }
    }
    myItemIndexValid = false;
    updateVisibility();
    setModified(true);
}

namespace {
bool vec3(const QJsonValue& v, gp_XYZ& out) {
    const QJsonArray a = v.toArray();
    if (a.size() != 3) return false;
    out.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return true;
}
}  // namespace

bool MainWindow::agentPlane(const QJsonValue& plane, const QJsonValue& origin, gp_Ax3& ax, QJsonArray& inputs,
                            QString& error) {
    gp_Pnt at(0, 0, 0);
    bool hasOrigin = false;
    if (gp_XYZ xyz; vec3(origin, xyz)) {
        at = gp_Pnt(xyz);
        hasOrigin = true;
    } else if (!origin.isUndefined() && !origin.isNull()) {  // a point
        std::pair<TopoDS_Shape, QString> point;
        if (!agentRef(origin, point, error)) return false;
        if (point.first.ShapeType() != TopAbs_VERTEX) {
            error = point.second + " is not a point.";
            return false;
        }
        at = BRep_Tool::Pnt(TopoDS::Vertex(point.first));
        hasOrigin = true;
        int index = 0;
        if (Part* owner = ownerOf(point.first, index))
            inputs.append(QJsonObject{{"label", "Origin"}, {"items", QJsonArray{shapeRef(owner, point.first)}}});
    }
    try {
        const QString name = plane.toString().toUpper();
        if (name == "XY") ax = gp_Ax3(at, gp::DZ(), gp::DX());
        else if (name == "XZ") ax = gp_Ax3(at, gp_Dir(0, -1, 0), gp::DX());  // X right, Z up
        else if (name == "YZ") ax = gp_Ax3(at, gp::DX(), gp::DY());          // Y right, Z up
        else if (plane.isObject() && plane.toObject().contains("normal")) {
            const QJsonObject o = plane.toObject();
            gp_XYZ p0(0, 0, 0), n, x;
            vec3(o["origin"], p0);
            if (!vec3(o["normal"], n) || !vec3(o["xDirection"], x)) {
                error = "A plane {origin, normal, xDirection}: three numbers each.";
                return false;
            }
            ax = gp_Ax3(hasOrigin ? at : gp_Pnt(p0), gp_Dir(n), gp_Dir(x));
        } else {  // a planar face
            std::pair<TopoDS_Shape, QString> face;
            if (!agentRef(plane, face, error)) return false;
            if (face.first.ShapeType() != TopAbs_FACE) {
                error = "The plane: \"XY\", \"XZ\", \"YZ\", {origin, normal, xDirection} or a planar face.";
                return false;
            }
            BRepAdaptor_Surface surface(TopoDS::Face(face.first));
            if (surface.GetType() != GeomAbs_Plane) {
                error = face.second + " is not planar.";
                return false;
            }
            gp_Ax3 pos = surface.Plane().Position();
            if (face.first.Orientation() == TopAbs_REVERSED) pos.ZReverse();  // its outward side
            GProp_GProps props;
            BRepGProp::SurfaceProperties(face.first, props);
            const gp_Pnt center = props.CentreOfMass();
            gp_Pnt o = hasOrigin ? at : center;
            // On the plane: the origin projected.
            const gp_Vec off(pos.Location(), o);
            o = o.Translated(-gp_Vec(pos.Direction()) * off.Dot(gp_Vec(pos.Direction())));
            ax = gp_Ax3(o, pos.Direction(), pos.XDirection());
            int index = 0;
            if (Part* owner = ownerOf(face.first, index))
                inputs.prepend(QJsonObject{{"label", "Plane"}, {"items", QJsonArray{shapeRef(owner, face.first)}}});
            return true;
        }
        if (name != "XY" && name != "XZ" && name != "YZ" && !plane.isObject()) {
            error = "The plane: \"XY\", \"XZ\", \"YZ\", {origin, normal, xDirection} or a planar face.";
            return false;
        }
    } catch (const Standard_Failure&) {
        error = "This plane is not valid (null or parallel directions).";
        return false;
    }
    return true;
}

bool MainWindow::agentSketchContent(const QJsonValue& elementsValue, const QJsonValue& constraintsValue,
                                    sketch::Sketch& s, QString& error, bool autoCoincident) {
    myAgentCoincidentsAdded = 0;
    static const QStringList types{"coincident", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal",
                                   "distance", "horizontalDistance", "verticalDistance", "radius", "angle", "anchor"};
    static const QStringList parts{"start", "end", "center", "curve", "point", "handle"};
    QJsonObject base = sketch::toJson(s);  // its plane
    base.remove("elements");
    base.remove("constraints");
    // Elements, one by one (each must be read).
    s.elements.clear();
    s.constraints.clear();
    const QJsonArray elements = elementsValue.toArray();
    for (int i = 0; i < elements.size(); ++i) {
        QJsonObject one = base;
        one["elements"] = QJsonArray{elements[i]};
        sketch::Sketch read;
        if (!sketch::fromJson(one, read) || read.elements.size() != 1) {
            error = QString("Element %1 cannot be read: segment {a, b}, arc {center, start, end} (counterclockwise), "
                            "circle {center, radius}, point {at}, ellipse {center, vertex, otherRadius}, spline "
                            "{points, interpolate}, path {\"type\": \"spline\", \"bezier\": true, points: node, handle, "
                            "handle, node... (3k + 1), nodes: \"corner\" | \"smooth\" | \"symmetric\" each}; points as "
                            "[u, v] in the plane.").arg(i);
            return false;
        }
        s.elements.push_back(read.elements.front());
    }
    // Constraints, one by one: their type, references (element, part) and whether they fit.
    const QJsonArray constraints = constraintsValue.toArray();
    for (int i = 0; i < constraints.size(); ++i) {
        QJsonObject c = constraints[i].toObject();
        const QString type = c["type"].toString();
        // A length: a distance on a segment alone = from its start to its end.
        if ((type == "distance" || type == "horizontalDistance" || type == "verticalDistance") && !c.contains("second")) {
            const QJsonArray first = c["first"].toArray();
            const int element = first.at(0).toInt(-2);
            if (element >= 0 && element < int(s.elements.size()) &&
                s.elements[element].type == sketch::Element::Type::Segment) {
                c["first"] = QJsonArray{element, "start"};
                c["second"] = QJsonArray{element, "end"};
            }
        }
        if (!types.contains(type)) {
            error = QString("Constraint %1: no type %2 (%3).").arg(i).arg(type, types.join(", "));
            return false;
        }
        for (const char* key : {"first", "second"}) {
            if (!c.contains(key)) continue;
            const QJsonArray r = c[key].toArray();
            const int element = r.at(0).toInt(-2);
            if (r.size() < 2 || element < -1 || element >= int(s.elements.size()) || !parts.contains(r.at(1).toString())) {
                error = QString("Constraint %1: %2 must be [element (-1: the origin), \"start\" | \"end\" | \"center\" | "
                                "\"curve\" | \"point\" (with its index for a spline's point) | \"handle\" (with the index of a "
                                "path's handle point: the line from its node, constrained like a segment)].").arg(i).arg(key);
                return false;
            }
        }
        QJsonObject one = base;
        one["elements"] = sketch::toJson(s)["elements"];
        one["constraints"] = QJsonArray{c};
        sketch::Sketch read;
        if (!sketch::fromJson(one, read) || read.constraints.size() != 1) {
            error = QString("Constraint %1 cannot be read.").arg(i);
            return false;
        }
        sketch::Constraint constraint = read.constraints.front();
        if (sketch::arity(constraint.type) == 2 && !c.contains("second")) {
            error = QString("Constraint %1 (%2) takes two references: first and second.").arg(i).arg(type);
            return false;
        }
        if (!sketch::fits(s, constraint)) {
            error = QString("Constraint %1 (%2) does not fit these references (their kinds).").arg(i).arg(type);
            return false;
        }
        if (sketch::isDimension(constraint.type) && !c.contains("value")) constraint.value = sketch::measured(s, constraint);
        if (constraint.type == sketch::Constraint::Type::Anchor && !c.contains("target"))
            constraint.target = sketch::pointOf(s, constraint.first);
        s.constraints.push_back(constraint);
    }
    // Ends at the same place (without a constraint saying so): made coincident, so that they
    // share their vertex (a contour is closed).
    if (autoCoincident) {
        std::vector<std::pair<sketch::Ref, gp_Pnt2d>> ends;
        using T = sketch::Element::Type;
        for (int i = 0; i < int(s.elements.size()); ++i) {
            const T type = s.elements[i].type;
            if (type == T::Segment || type == T::Arc || type == T::Spline || type == T::Curve) {
                ends.push_back({sketch::Ref{i, sketch::Ref::Part::Start}, sketch::pointOf(s, {i, sketch::Ref::Part::Start})});
                ends.push_back({sketch::Ref{i, sketch::Ref::Part::End}, sketch::pointOf(s, {i, sketch::Ref::Part::End})});
            } else if (type == T::Point) {
                ends.push_back({sketch::Ref{i, sketch::Ref::Part::Start}, sketch::pointOf(s, {i, sketch::Ref::Part::Start})});
            }
        }
        double size = 0;
        for (const auto& [r, p] : ends) size = std::max({size, std::abs(p.X()), std::abs(p.Y())});
        const double tolerance = std::max(1e-9, size * 1e-7);
        // Groups of points already coincident (union-find): one constraint more per pair of groups.
        std::vector<int> group(ends.size());
        for (size_t i = 0; i < ends.size(); ++i) group[i] = int(i);
        std::function<int(int)> root = [&](int i) { return group[i] == i ? i : group[i] = root(group[i]); };
        auto indexOf = [&](const sketch::Ref& r) {
            for (size_t i = 0; i < ends.size(); ++i)
                if (ends[i].first == r) return int(i);
            return -1;
        };
        for (const sketch::Constraint& c : s.constraints)
            if (c.type == sketch::Constraint::Type::Coincident) {
                const int a = indexOf(c.first), b = indexOf(c.second);
                if (a >= 0 && b >= 0) group[root(a)] = root(b);
            }
        for (size_t i = 0; i < ends.size(); ++i)
            for (size_t j = i + 1; j < ends.size(); ++j) {
                if (ends[i].first.element == ends[j].first.element) continue;
                if (ends[i].second.Distance(ends[j].second) > tolerance || root(int(i)) == root(int(j))) continue;
                sketch::Constraint c;
                c.type = sketch::Constraint::Type::Coincident;
                c.first = ends[i].first;
                c.second = ends[j].first;
                if (!sketch::fits(s, c)) continue;
                s.constraints.push_back(c);
                group[root(int(i))] = root(int(j));
                ++myAgentCoincidentsAdded;
            }
    }
    if (!sketch::solve(s)) {
        error = "The constraints cannot all hold together (conflicting, or a value that cannot be reached).";
        return false;
    }
    return true;
}

QJsonObject MainWindow::agentSketchJson(const sketch::Sketch& s) const {
    // Numbers without the noise of the last digits (-1e-16 for 0).
    std::function<QJsonValue(const QJsonValue&)> tidy = [&](const QJsonValue& v) -> QJsonValue {
        if (v.isDouble()) return clean(v.toDouble());
        if (v.isArray()) {
            QJsonArray a;
            for (const QJsonValue& x : v.toArray()) a.append(tidy(x));
            return a;
        }
        if (v.isObject()) {
            QJsonObject o;
            const QJsonObject in = v.toObject();
            for (auto it = in.begin(); it != in.end(); ++it) o[it.key()] = tidy(it.value());
            return o;
        }
        return v;
    };
    QJsonObject o = tidy(sketch::toJson(s)).toObject();
    QJsonArray elements = o["elements"].toArray();
    for (int i = 0; i < elements.size(); ++i) {
        QJsonObject e = elements[i].toObject();
        e["index"] = i;
        elements[i] = e;
    }
    o["elements"] = elements;
    QJsonArray constraints = o["constraints"].toArray();
    for (int i = 0; i < constraints.size() && i < int(s.constraints.size()); ++i) {
        QJsonObject c = constraints[i].toObject();
        c["index"] = i;
        // A segment's length (a distance from its start to its end): shown as it is given, the segment alone.
        const sketch::Constraint& k = s.constraints[i];
        using T = sketch::Constraint::Type;
        if ((k.type == T::Distance || k.type == T::HorizontalDistance || k.type == T::VerticalDistance) &&
            k.first.element >= 0 && k.first.element == k.second.element &&
            k.first.part == sketch::Ref::Part::Start && k.second.part == sketch::Ref::Part::End &&
            s.elements[k.first.element].type == sketch::Element::Type::Segment) {
            c["first"] = QJsonArray{k.first.element, "curve"};
            c.remove("second");
        }
        if (sketch::isDimension(s.constraints[i].type)) c["measured"] = clean(sketch::measured(s, s.constraints[i]));
        constraints[i] = c;
    }
    o["constraints"] = constraints;
    o["freedom"] = sketch::freedom(s);
    return o;
}


QJsonObject MainWindow::readStudyFile(const QJsonObject& args, QString& error) {
        QString path = args["path"].toString().trimmed();
        if (path.startsWith("~/")) path = QDir::homePath() + path.mid(1);
        if (!QFileInfo::exists(path)) {
            error = "No such file: " + path;
            return QJsonObject();
        }
        std::vector<study::LoadedEntry> entries;
        study::Content content;
        if (!study::load(path, entries, content, &error)) return QJsonObject();
        std::function<QJsonValue(const study::LoadedEntry&)> walk = [&](const study::LoadedEntry& e) -> QJsonValue {
            if (e.label) return QJsonValue();
            if (e.part) {
                const Part& p = *e.part;
                QJsonArray parents;
                for (qint64 u : p.parents) parents.append(u);
                QJsonObject o{{"uid", p.uid},
                              {"name", p.name},
                              {"kind", prim::kindId(p.kind)},
                              {"shapeType", p.shape.IsNull() ? "none" : typeName(p.shape.ShapeType())},
                              {"parents", parents}};
                if (!p.shape.IsNull()) {
                    Bnd_Box box;
                    BRepBndLib::Add(p.shape, box);
                    if (!box.IsVoid()) {
                        double x0, y0, z0, x1, y1, z1;
                        box.Get(x0, y0, z0, x1, y1, z1);
                        o["boundingBox"] = QJsonObject{{"min", xyz(gp_Pnt(x0, y0, z0))}, {"max", xyz(gp_Pnt(x1, y1, z1))}};
                    }
                }
                return o;
            }
            QJsonArray children;
            for (const auto& c : e.children)
                if (const QJsonValue v = walk(c); !v.isNull()) children.append(v);
            return QJsonObject{{"folder", e.collection}, {"children", children}};
        };
        QJsonArray tree;
        for (const auto& e : entries)
            if (const QJsonValue v = walk(e); !v.isNull()) tree.append(v);
        QJsonArray journal = content.app["journal"].toArray();
        for (int i = 0; i < journal.size(); ++i) {  // (older journals had times)
            QJsonObject e = journal[i].toObject();
            e.remove("time");
            journal[i] = e;
        }
        QJsonObject result{{"file", QFileInfo(path).fileName()},
                           {"objects", tree},
                           {"journalEntries", journal.size()}};
        if (args.contains("uid")) {
            QJsonArray history;
            for (int i : historyIn(journal, {args["uid"].toInteger()})) history.append(journal[i]);
            result["history"] = history;
        }
        if (args["journal"].toBool()) result["journal"] = journal;
        if (journal.isEmpty()) result["note"] = "This study has no journal (saved before Cadeos kept one).";
    return result;
}
