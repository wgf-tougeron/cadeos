// The MCP server's tools: what an AI agent running on this machine can ask Cadeos
// (read only for now): the study, the selection, the tree, an object's geometry and
// lineage, its history (the journal), the measures, an image of the view, the
// operations and what their panels ask.
#include "AgentServer.h"
#include "Log.h"
#include "MainWindow.h"
#include "OpPanel.h"
#include "Viewer.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QStatusBar>
#include <QTreeWidget>
#include <cmath>

namespace {

constexpr int kColName = 0;  // name column of the scene tree (see MainWindow.cpp)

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
    if (p->locked) o["locked"] = true;
    QJsonArray parents, children;
    for (qint64 uid : p->parents)
        if (const Part* q = partByUid(uid)) parents.append(journalRef(q));
    for (const auto& up : myParts)
        if (std::find(up->parents.begin(), up->parents.end(), p->uid) != up->parents.end())
            children.append(journalRef(up.get()));
    o["parents"] = parents;
    o["children"] = children;
    if (p->isParametric()) {  // a primitive: its parameters
        QJsonObject params{{prim::baseLabel(p->kind), QJsonArray{p->base[0], p->base[1], p->base[2]}}};
        const auto defs = prim::params(p->kind);
        for (size_t i = 0; i < defs.size() && i < 3; ++i) params[defs[i].label] = p->params[i];
        o["parameters"] = params;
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
    for (const auto& [op, title] : opTitles()) {
        if (op == Op::Sketch || op == Op::Primitive) continue;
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

void MainWindow::setupAgentServer() {
    if (myAgentServer) return;
    myAgentServer = new AgentServer(this);
    connect(myAgentServer, &AgentServer::toolCalled, this, [this](const QString& name) {
        dlog::write("agent", "tool " + name);
        statusBar()->showMessage("Agent: " + name, 2000);
    });
    myAgentServer->setInstructions(
        "Cadeos is a B-Rep CAD application (OpenCascade) open on the user's screen. Every object has a uid "
        "(stable, never reused) and a name; its sub-shapes are named like Box_1:face_3 (index from 1 in the "
        "object's map of faces, edges, vertices or solids). Lengths are in the study's length unit (get_study), "
        "angles in degrees, Z is up. Objects know their closest existing parents (what they were made from); the "
        "journal records every operation with its inputs and values (get_history: how an object was built). "
        "Start with get_selection when the user speaks of what is selected; get_object gives the geometry; "
        "get_view_image shows what the user sees. Read only for now: no tool changes the study.");
    using Tool = AgentServer::Tool;
    auto schema = [](const QJsonObject& properties = {}, const QJsonArray& required = {}) {
        QJsonObject s{{"type", "object"}, {"properties", properties}};
        if (!required.isEmpty()) s["required"] = required;
        return s;
    };

    myAgentServer->addTool(Tool{
        "get_study", "The study: its file, length unit, number of objects, Cadeos version.", schema(),
        [this](const QJsonObject&, QString&) {
            return QJsonArray{AgentServer::json(QJsonObject{
                {"file", myStudyPath.isEmpty() ? QString("(not saved)") : QFileInfo(myStudyPath).fileName()},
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
        schema(), [this](const QJsonObject&, QString&) {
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
        "view, parent uids).",
        schema(), [this](const QJsonObject&, QString&) {
            std::function<QJsonValue(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) -> QJsonValue {
                if (const Part* p = partOf(it)) {
                    QJsonArray parents;
                    for (qint64 u : p->parents) parents.append(u);
                    return QJsonObject{{"uid", p->uid},
                                       {"name", p->name},
                                       {"kind", prim::kindId(p->kind)},
                                       {"shapeType", p->shape.IsNull() ? "none" : typeName(p->shape.ShapeType())},
                                       {"visible", p->lookIn(activeViewId()).visible},
                                       {"parents", parents}};
                }
                if (isLabel(it)) return QJsonValue();
                QJsonArray children;
                for (int i = 0; i < it->childCount(); ++i)
                    if (const QJsonValue v = walk(it->child(i)); !v.isNull()) children.append(v);
                return QJsonObject{{"folder", it->text(kColName)}, {"children", children}};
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
        schema({{"uid", QJsonObject{{"type", "integer"}}},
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
        schema({{"uid", QJsonObject{{"type", "integer"}}}}, {"uid"}), [this](const QJsonObject& args, QString& error) {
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
        schema(), [this](const QJsonObject&, QString&) {
            QJsonArray list;
            for (const auto& up : myParts)
                if (up->kind == PrimKind::Measure) list.append(objectInfo(up.get(), QString(), 0));
            return QJsonArray{AgentServer::json(QJsonObject{{"lengthUnit", myUnitMeters ? "m" : "mm"}, {"measures", list}})};
        }});

    myAgentServer->addTool(Tool{
        "get_view_image", "An image (PNG) of the active 3D view, as the user sees it.",
        schema({{"width", QJsonObject{{"type", "integer"}, {"description", "at most this many pixels wide (default 1000)"}}}}),
        [this](const QJsonObject& args, QString& error) {
            QImage image = myViewer->image();
            if (image.isNull()) {
                error = "The view could not be captured.";
                return QJsonArray();
            }
            const int width = std::max(64, args["width"].toInt(1000));
            if (image.width() > width) image = image.scaledToWidth(width, Qt::SmoothTransformation);
            return QJsonArray{AgentServer::image(png(image))};
        }});

    myAgentServer->addTool(Tool{
        "list_operations",
        "Every operation Cadeos has (op name, primitive id for New primitive) and what its panel asks: tabs (the "
        "different ways of defining it), input fields (name, label, single / set / list of shapes, accepted types, tab, "
        "optional) and values (name, label, number / integer / choice / option / color, tab, default). Tab -1: common "
        "to all tabs.",
        schema(), [this](const QJsonObject&, QString& error) {
            const QJsonArray catalog = operationCatalog();
            if (catalog.isEmpty()) {
                error = "Not now: an operation or a sketch is open in Cadeos.";
                return QJsonArray();
            }
            return QJsonArray{AgentServer::json(catalog)};
        }});
}

bool MainWindow::startAgentServer(int port) {
    setupAgentServer();
    if (port <= 0) {
        myAgentServer->stop();
        if (myAgentLabel) myAgentLabel->hide();
        return true;
    }
    QString error;
    if (!myAgentServer->start(quint16(port), &error)) {
        statusBar()->showMessage(QString("Agents: port %1 unavailable (%2)").arg(port).arg(error), 8000);
        if (myAgentLabel) myAgentLabel->hide();
        return false;
    }
    dlog::write("agent", QString("MCP server on 127.0.0.1:%1").arg(port));
    if (!myAgentLabel) {
        myAgentLabel = new QLabel;
        myAgentLabel->setObjectName("agentPort");
        statusBar()->addPermanentWidget(myAgentLabel);
    }
    myAgentLabel->setText(QString("MCP %1").arg(port));
    myAgentLabel->show();
    return true;
}
