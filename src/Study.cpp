#include "Study.h"
#include <QJsonObject>

#include <BRep_Builder.hxx>
#include <BinTools.hxx>
#include <TopoDS_Compound.hxx>
#include <Standard_Failure.hxx>
#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>
#include <QVariant>
#include <algorithm>
#include <functional>
#include <map>
#include <sstream>

namespace {

const char* kSchema[] = {
    "CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT)",
    "CREATE TABLE IF NOT EXISTS collections ("
    "  id INTEGER PRIMARY KEY, position INTEGER, name TEXT, visible INTEGER)",
    "CREATE TABLE IF NOT EXISTS objects ("
    "  id INTEGER PRIMARY KEY, collection_id INTEGER, position INTEGER, name TEXT,"
    "  type TEXT, visible INTEGER, color TEXT, recipe TEXT, geometry TEXT, display TEXT,"
    "  placement TEXT)",
    "CREATE TABLE IF NOT EXISTS shapes (key TEXT PRIMARY KEY, format TEXT, data BLOB)",
};
constexpr const char* kShapeFormat = "occt-bin";  // OpenCascade binary BREP (BinTools)

/// Opens a SQLite connection for the lifetime of the object.
class Connection {
public:
    explicit Connection(const QString& path)
        : myName("cadeos-" + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", myName);
        db.setDatabaseName(path);
        myOk = db.open();
        if (!myOk) myError = db.lastError().text();
    }
    ~Connection() {
        {
            QSqlDatabase db = QSqlDatabase::database(myName, false);
            if (db.isOpen()) db.close();
        }
        QSqlDatabase::removeDatabase(myName);
    }
    bool ok() const { return myOk; }
    QString error() const { return myError; }
    QSqlDatabase db() const { return QSqlDatabase::database(myName, false); }

private:
    QString myName;
    bool myOk = false;
    QString myError;
};

/// Runs a statement; on failure stores the error and returns false.
bool exec(QSqlQuery& q, QString* error) {
    if (q.exec()) return true;
    if (error) *error = q.lastError().text();
    return false;
}

bool exec(const QSqlDatabase& db, const QString& sql, QString* error) {
    QSqlQuery q(db);
    q.prepare(sql);
    return exec(q, error);
}

QString readMeta(const QSqlDatabase& db, const QString& key) {
    QSqlQuery q(db);
    q.prepare("SELECT value FROM meta WHERE key = ?");
    q.addBindValue(key);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

bool hasTable(const QSqlDatabase& db, const QString& table) {
    return db.tables().contains(table);
}

bool hasColumn(const QSqlDatabase& db, const QString& table, const QString& column) {
    return db.record(table).contains(column);
}

/// True if the file at path exists and is not a Cadeos study (it will be replaced).
bool isForeignFile(const QString& path) {
    if (!QFile::exists(path)) return false;
    Connection c(path);
    if (!c.ok() || !hasTable(c.db(), "meta")) return true;
    return readMeta(c.db(), "format") != "cadeos";
}

QJsonObject recipeOf(const Part& p) {
    QJsonObject r;
    if (p.isParametric()) {
        r["base"] = QJsonArray{p.base[0], p.base[1], p.base[2]};
        r["params"] = QJsonArray{p.params[0], p.params[1], p.params[2]};
    } else {
        if (p.kind == PrimKind::Measure) {
            r["measureType"] = int(p.measureType);
            if (p.hasTextPosition)
                r["textPosition"] = QJsonArray{p.textPosition.X(), p.textPosition.Y(), p.textPosition.Z()};
        }
        if (!p.sourceFile.isEmpty()) r["sourceFile"] = p.sourceFile;
        if (!p.inputs.isEmpty()) {
            r["operation"] = prim::kindId(p.kind);
            r["inputs"] = QJsonArray::fromStringList(p.inputs);
        }
    }
    if (p.uid != 0) r["uid"] = p.uid;
    if (!p.parents.empty()) {
        QJsonArray parents;
        for (qint64 u : p.parents) parents.append(u);
        r["parents"] = parents;
    }
    if (p.hasRemake()) r["remake"] = p.remake;  // parametric
    if (p.stale) r["stale"] = true;
    if (p.live) r["live"] = true;
    if (p.material[0] >= 0 || p.material[1] >= 0 || p.material[2] >= 0)
        r["material"] = QJsonArray{p.material[0], p.material[1], p.material[2]};
    if (!p.remakeError.isEmpty()) r["remakeError"] = p.remakeError;
    if (p.transparency != 0) r["transparency"] = p.transparency;
    if (p.front) r["front"] = true;
    if (p.locked) r["locked"] = true;
    if (!p.highlight.isEmpty()) r["highlight"] = p.highlight;
    if (p.ghost) r["ghost"] = true;
    if (p.infinitePlane) r["infinitePlane"] = true;
    if (!p.image.isEmpty()) r["image"] = QString::fromLatin1(p.image.toBase64());
    if (!p.deadMesh.isEmpty()) r["deadMesh"] = QString::fromLatin1(p.deadMesh.toBase64());
    if (!p.mate.isEmpty()) r["mate"] = p.mate;
    if (!p.analysis.isEmpty()) r["analysis"] = p.analysis;
    if (!p.link.isEmpty()) r["link"] = p.link;
    if (p.deflection != 0) r["deflection"] = p.deflection;
    if (p.meshDeflection != 0) r["meshDeflection"] = p.meshDeflection;  // its saved mesh
    if (!p.sketch.isEmpty()) r["sketch"] = p.sketch;  // a sketch's plane and elements
    if (!p.meshSettings.isEmpty()) r["mesh"] = p.meshSettings;  // what it is meshed with (not the mesh)
    if (!p.meshLocal.isEmpty()) r["meshLocal"] = p.meshLocal;  // its sub-shapes meshed on their own
    if (!p.dashedEdges.empty()) {
        QJsonArray dashed;
        for (int e : p.dashedEdges) dashed.append(e);
        r["dashedEdges"] = dashed;
    }
    // Appearance of sub-shapes: [type, index, "#rrggbb"] and [type, index, display id].
    if (!p.subColors.empty()) {
        QJsonArray colors;
        for (const auto& [key, rgb] : p.subColors)
            colors.append(QJsonArray{key.first, key.second, QColor(QRgb(rgb)).name()});
        r["subColors"] = colors;
    }
    if (!p.subDisplay.empty()) {
        QJsonArray modes;
        for (const auto& [key, mode] : p.subDisplay)
            modes.append(QJsonArray{key.first, key.second, display::id(mode)});
        r["subDisplay"] = modes;
    }
    // Looks in the other 3D views: {"2": {"visible": ..., "display": ..., "transparency": ...}}.
    if (!p.viewLooks.empty()) {
        QJsonObject views;
        for (const auto& [view, look] : p.viewLooks)
            views[QString::number(view)] = QJsonObject{{"visible", look.visible},
                                                       {"display", display::id(look.display)},
                                                       {"transparency", look.transparency},
                                                       {"front", look.front}};
        r["views"] = views;
    }
    // [type, index, value]
    for (const auto& [field, values] : {std::make_pair("subTransparency", &p.subTransparency),
                                        std::make_pair("subDeflection", &p.subDeflection)}) {
        if (values->empty()) continue;
        QJsonArray list;
        for (const auto& [key, value] : *values) list.append(QJsonArray{key.first, key.second, value});
        r[field] = list;
    }
    return r;
}

/// After the geometry (setShape clears them).
void applySubAppearance(Part& p, const QJsonObject& r) {
    for (const QJsonValue& v : r["subColors"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) p.subColors[{a[0].toInt(), a[1].toInt()}] = QColor(a[2].toString()).rgb() & 0xFFFFFF;
    }
    for (const QJsonValue& v : r["subDisplay"].toArray()) {
        const QJsonArray a = v.toArray();
        int mode = 0;
        if (a.size() == 3 && display::fromId(a[2].toString(), mode)) p.subDisplay[{a[0].toInt(), a[1].toInt()}] = mode;
    }
    for (const QJsonValue& v : r["subTransparency"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) p.subTransparency[{a[0].toInt(), a[1].toInt()}] = a[2].toDouble();
    }
    for (const QJsonValue& v : r["subDeflection"].toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3) p.subDeflection[{a[0].toInt(), a[1].toInt()}] = a[2].toDouble();
    }
}

void applyRecipe(Part& p, const QJsonObject& r) {
    const QJsonArray base = r["base"].toArray();
    const QJsonArray params = r["params"].toArray();
    for (int i = 0; i < 3; ++i) {
        if (i < base.size()) p.base[i] = base[i].toDouble();
        if (i < params.size()) p.params[i] = params[i].toDouble();
    }
    p.sourceFile = r["sourceFile"].toString();
    p.uid = r["uid"].toInteger(0);
    p.parents.clear();
    for (const QJsonValue& v : r["parents"].toArray()) p.parents.push_back(v.toInteger());
    p.remake = r["remake"].toObject();
    p.stale = r["stale"].toBool(false);
    {
        const QJsonArray m = r["material"].toArray();
        for (int i = 0; i < 3; ++i) p.material[i] = i < m.size() ? m[i].toDouble(-1) : -1;
    }
    p.remakeError = r["remakeError"].toString();
    p.transparency = r["transparency"].toDouble(0);
    p.front = r["front"].toBool(false);
    p.locked = r["locked"].toBool(false);
    p.live = r["live"].toBool(false);
    p.highlight = r["highlight"].toString(r["highlighted"].toBool(false) ? "#ff8c00" : "");  // (older: orange)
    p.ghost = r["ghost"].toBool(false);
    p.infinitePlane = r["infinitePlane"].toBool(false);
    p.image = QByteArray::fromBase64(r["image"].toString().toLatin1());
    p.deadMesh = QByteArray::fromBase64(r["deadMesh"].toString().toLatin1());
    p.mate = r["mate"].toObject();
    p.analysis = r["analysis"].toObject();
    p.link = r["link"].toObject();
    p.deflection = r["deflection"].toDouble(0);
    p.meshDeflection = r["meshDeflection"].toDouble(0);
    p.sketch = r["sketch"].toObject();
    p.meshSettings = r["mesh"].toObject();
    p.meshLocal = r["meshLocal"].toArray();
    p.dashedEdges.clear();
    for (const QJsonValue& v : r["dashedEdges"].toArray()) p.dashedEdges.push_back(v.toInt());
    const QJsonObject views = r["views"].toObject();
    for (auto it = views.begin(); it != views.end(); ++it) {
        const QJsonObject v = it.value().toObject();
        Part::ViewLook look;
        look.visible = v["visible"].toBool(true);
        int flags = kDefaultDisplay;
        if (display::fromId(v["display"].toString(), flags)) look.display = flags;
        look.transparency = v["transparency"].toDouble(0);
        look.front = v["front"].toBool(false);
        p.viewLooks[it.key().toInt()] = look;
    }
    if (r.contains("measureType")) p.measureType = Part::MeasureType(r["measureType"].toInt());
    const QJsonArray text = r["textPosition"].toArray();
    if (text.size() == 3) {
        p.hasTextPosition = true;
        p.textPosition.SetCoord(text[0].toDouble(), text[1].toDouble(), text[2].toDouble());
    }
    for (const QJsonValue& v : r["inputs"].toArray()) p.inputs << v.toString();
}

QString colorToString(const Quantity_Color& c) {
    Standard_Real r, g, b;
    c.Values(r, g, b, Quantity_TOC_sRGB);
    return QColor::fromRgbF(float(r), float(g), float(b)).name();
}

Quantity_Color colorFromString(const QString& s) {
    const QColor c(s);
    return Quantity_Color(c.redF(), c.greenF(), c.blueF(), Quantity_TOC_sRGB);
}

QByteArray shapeToBytes(const TopoDS_Shape& shape) {
    std::ostringstream out(std::ios::binary);
    BinTools::Write(shape, out);
    const std::string s = out.str();
    return QByteArray(s.data(), qsizetype(s.size()));
}

bool shapeFromBytes(const QByteArray& bytes, TopoDS_Shape& shape) {
    try {
        std::istringstream in(std::string(bytes.constData(), size_t(bytes.size())), std::ios::binary);
        BinTools::Read(shape, in);
        return !shape.IsNull();
    } catch (const Standard_Failure&) {
        return false;
    }
}

/// 3x4 matrix of a transformation, row by row; empty for the identity.
QString placementToJson(const gp_Trsf& t) {
    if (t.Form() == gp_Identity) return QString();
    QJsonArray values;
    for (int row = 1; row <= 3; ++row)
        for (int col = 1; col <= 4; ++col) values.append(t.Value(row, col));
    return QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact));
}

gp_Trsf placementFromJson(const QString& s) {
    gp_Trsf t;
    const QJsonArray v = QJsonDocument::fromJson(s.toUtf8()).array();
    if (v.size() != 12) return t;
    try {
        t.SetValues(v[0].toDouble(), v[1].toDouble(), v[2].toDouble(), v[3].toDouble(),
                    v[4].toDouble(), v[5].toDouble(), v[6].toDouble(), v[7].toDouble(),
                    v[8].toDouble(), v[9].toDouble(), v[10].toDouble(), v[11].toDouble());
    } catch (const Standard_Failure&) {
        return gp_Trsf();  // not a valid rigid transformation
    }
    return t;
}

QString toJson(const QJsonObject& o) {
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QJsonObject fromJson(const QString& s) {
    return QJsonDocument::fromJson(s.toUtf8()).object();
}

}  // namespace

namespace study {

bool save(const QString& path, const std::vector<EntryToSave>& entries, const Content& content,
          QString* error) {
    if (isForeignFile(path) && !QFile::remove(path)) {
        if (error) *error = "Cannot replace the existing file.";
        return false;
    }

    Connection c(path);
    if (!c.ok()) {
        if (error) *error = c.error();
        return false;
    }
    QSqlDatabase db = c.db();

    // Must be set before the tables are created: lets the file shrink when
    // geometry is removed.
    if (!hasTable(db, "meta")) exec(db, "PRAGMA auto_vacuum = INCREMENTAL", nullptr);
    for (const char* sql : kSchema)
        if (!exec(db, sql, error)) return false;
    // Columns added after format version 1 was introduced (files stay readable).
    for (const char* column : {"display", "placement"})
        if (!hasColumn(db, "objects", column) &&
            !exec(db, QString("ALTER TABLE objects ADD COLUMN %1 TEXT").arg(column), error))
            return false;
    for (const char* table : {"objects", "collections"})
        if (!hasColumn(db, table, "selectable") &&
            !exec(db, QString("ALTER TABLE %1 ADD COLUMN selectable INTEGER").arg(table), error))
            return false;
    if (!hasColumn(db, "objects", "parent_object_id") &&  // groups, under their object
        !exec(db, "ALTER TABLE objects ADD COLUMN parent_object_id INTEGER", error))
        return false;
    if (!hasColumn(db, "objects", "hidden_faces") &&
        !exec(db, "ALTER TABLE objects ADD COLUMN hidden_faces TEXT", error))
        return false;
    if (!hasColumn(db, "collections", "parent_id") &&  // nested collections
        !exec(db, "ALTER TABLE collections ADD COLUMN parent_id INTEGER", error))
        return false;
    if (!hasColumn(db, "collections", "views") &&  // visibility per 3D view
        !exec(db, "ALTER TABLE collections ADD COLUMN views TEXT", error))
        return false;
    if (!hasColumn(db, "collections", "locked") &&  // a folder locks its content
        !exec(db, "ALTER TABLE collections ADD COLUMN locked INTEGER", error))
        return false;
    if (!hasColumn(db, "collections", "expanded") &&  // unfolded in the tree
        !exec(db, "ALTER TABLE collections ADD COLUMN expanded INTEGER", error))
        return false;
    if (!hasColumn(db, "collections", "highlighted") &&  // its name framed in the tree
        !exec(db, "ALTER TABLE collections ADD COLUMN highlighted TEXT", error))
        return false;
    if (!hasColumn(db, "collections", "label") &&  // not NULL: a text label (its style), not a folder
        !exec(db, "ALTER TABLE collections ADD COLUMN label TEXT", error))
        return false;
    if (!hasColumn(db, "collections", "uid") &&  // its unique id (the objects' counter)
        !exec(db, "ALTER TABLE collections ADD COLUMN uid INTEGER", error))
        return false;

    if (!db.transaction()) {
        if (error) *error = db.lastError().text();
        return false;
    }
    auto fail = [&]() {
        db.rollback();
        return false;
    };

    // The tree is small: rewritten entirely. Geometry is written incrementally.
    for (const char* table : {"meta", "objects", "collections"})
        if (!exec(db, QString("DELETE FROM %1").arg(table), error)) return fail();

    const std::pair<QString, QString> meta[] = {
        {"format", "cadeos"},
        {"version", QString::number(kFormatVersion)},
        {"saved_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {"view", toJson(content.view)},
        {"app", toJson(content.app)},
    };
    for (const auto& [key, value] : meta) {
        QSqlQuery q(db);
        q.prepare("INSERT INTO meta (key, value) VALUES (?, ?)");
        q.addBindValue(key);
        q.addBindValue(value);
        if (!exec(q, error)) return fail();
    }

    QSet<QString> storedShapes;
    QSet<QString> rewritten;  // geometries written again (mesh changed) in this save
    {
        QSqlQuery q(db);
        q.prepare("SELECT key FROM shapes");
        if (!exec(q, error)) return fail();
        while (q.next()) storedShapes.insert(q.value(0).toString());
    }

    // Writes one object (and its geometry if not already in the file).
    // Returns the object's row id (-1 on failure).
    auto writeObject = [&](const Part* p, const QVariant& collId, int position,
                           const QVariant& parentObject) -> qlonglong {
        // Written again when its mesh changed (the triangulation is saved with it).
        const bool remesh = p->meshChanged && !rewritten.contains(p->geomKey);
        // A ghost with a recipe: its shape is not saved (made again when needed).
        // A Part: its shape is its pieces' (made again from them when read).
        const bool recipeOnly = (p->ghost && !p->remake.isEmpty()) || p->kind == PrimKind::PartFile;
        if (!recipeOnly && !p->geomKey.isEmpty() && (!storedShapes.contains(p->geomKey) || remesh) && !p->geometry.IsNull()) {
            if (remesh) rewritten.insert(p->geomKey);
            QSqlQuery qs(db);
            qs.prepare("INSERT OR REPLACE INTO shapes (key, format, data) VALUES (?, ?, ?)");
            qs.addBindValue(p->geomKey);
            qs.addBindValue(kShapeFormat);
            qs.addBindValue(shapeToBytes(p->geometry));
            if (!exec(qs, error)) return -1;
            storedShapes.insert(p->geomKey);
        }
        QSqlQuery qo(db);
        qo.prepare(
            "INSERT INTO objects (collection_id, position, name, type, visible, color,"
            " recipe, geometry, display, placement, selectable, hidden_faces, parent_object_id)"
            " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        qo.addBindValue(collId);
        qo.addBindValue(position);
        qo.addBindValue(p->name);
        qo.addBindValue(prim::kindId(p->kind));
        qo.addBindValue(p->visible ? 1 : 0);
        qo.addBindValue(colorToString(p->color));
        qo.addBindValue(toJson(recipeOf(*p)));
        qo.addBindValue(p->geomKey);
        qo.addBindValue(display::id(p->display));
        qo.addBindValue(placementToJson(p->placement));
        qo.addBindValue(p->selectable ? 1 : 0);
        QStringList hidden;
        for (int i : p->hiddenFaces) hidden << QString::number(i);
        for (int i : p->hiddenSolids) hidden << "s" + QString::number(i);
        qo.addBindValue(hidden.join(","));
        qo.addBindValue(parentObject);
        if (!exec(qo, error)) return -1;
        return qo.lastInsertId().toLongLong();
    };

    // Objects and collections share one position numbering per level; the
    // root level has no parent (NULL).
    std::function<bool(const EntryToSave&, const QVariant&, int)> writeEntry =
        [&](const EntryToSave& entry, const QVariant& parentId, int entryPos) {
            if (entry.part) {
                // An object and what is under it (a Part's pieces and joints), each under its object.
                std::function<bool(const EntryToSave&, const QVariant&, int)> object =
                    [&](const EntryToSave& e, const QVariant& under, int pos) {
                        const qlonglong row = writeObject(e.part, parentId, pos, under);
                        if (row < 0) return false;
                        int k = 0;
                        for (const EntryToSave& child : e.children)
                            if (child.part && !object(child, QVariant(row), k++)) return false;
                        return true;
                    };
                return object(entry, QVariant(QMetaType::fromType<qlonglong>()), entryPos);
            }
            QSqlQuery qc(db);
            qc.prepare("INSERT INTO collections (parent_id, position, name, visible, selectable, views, locked, label,"
                       " expanded, highlighted, uid) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
            qc.addBindValue(parentId);
            qc.addBindValue(entryPos);
            qc.addBindValue(entry.collection);
            qc.addBindValue(entry.collectionVisible ? 1 : 0);
            qc.addBindValue(entry.collectionSelectable ? 1 : 0);
            QJsonObject views;
            for (const auto& [view, visible] : entry.collectionViews) views[QString::number(view)] = visible;
            qc.addBindValue(QString::fromUtf8(QJsonDocument(views).toJson(QJsonDocument::Compact)));
            qc.addBindValue(entry.collectionLocked ? 1 : 0);
            qc.addBindValue(entry.label ? QVariant(entry.labelStyle.isEmpty() ? QString("{}") : entry.labelStyle)
                                        : QVariant(QMetaType::fromType<QString>()));
            qc.addBindValue(entry.collectionExpanded ? 1 : 0);
            qc.addBindValue(entry.collectionHighlight.isEmpty() ? QVariant(QMetaType::fromType<QString>()) : QVariant(entry.collectionHighlight));
            qc.addBindValue(entry.uid ? QVariant(qlonglong(entry.uid)) : QVariant(QMetaType::fromType<qlonglong>()));
            if (!exec(qc, error)) return false;
            const qlonglong collId = qc.lastInsertId().toLongLong();
            int position = 0;
            for (const EntryToSave& child : entry.children)
                if (!writeEntry(child, collId, position++)) return false;
            return true;
        };
    int position = 0;
    for (const auto& entry : entries)
        if (!writeEntry(entry, QVariant(QMetaType::fromType<qlonglong>()), position++)) return fail();

    // Geometry no longer used by any object.
    if (!exec(db, "DELETE FROM shapes WHERE key NOT IN (SELECT geometry FROM objects)", error))
        return fail();

    if (!db.commit()) {
        if (error) *error = db.lastError().text();
        return fail();
    }
    exec(db, "PRAGMA incremental_vacuum", nullptr);
    return true;
}

bool load(const QString& path, std::vector<LoadedEntry>& entries, Content& content,
          QString* error) {
    if (!QFile::exists(path)) {
        if (error) *error = "File not found.";
        return false;
    }
    Connection c(path);
    if (!c.ok()) {
        if (error) *error = c.error();
        return false;
    }
    QSqlDatabase db = c.db();
    if (!hasTable(db, "meta") || readMeta(db, "format") != "cadeos") {
        if (error) *error = "Not a Cadeos study.";
        return false;
    }
    const int version = readMeta(db, "version").toInt();
    if (version > kFormatVersion) {
        if (error)
            *error = QString("This study was saved by a newer version of Cadeos (format %1).")
                         .arg(version);
        return false;
    }
    content.view = fromJson(readMeta(db, "view"));
    content.app = fromJson(readMeta(db, "app"));

    const QString displayColumn = hasColumn(db, "objects", "display") ? "o.display" : "NULL";
    const QString placementColumn =
        hasColumn(db, "objects", "placement") ? "o.placement" : "NULL";
    const QString selectableColumn =
        hasColumn(db, "objects", "selectable") ? "o.selectable" : "NULL";
    const QString select =
        "SELECT o.name, o.type, o.visible, o.color, o.recipe, o.geometry, s.data, " +
        displayColumn + ", o.position, " + placementColumn + ", " + selectableColumn +
        ", o.collection_id, " +
        (hasColumn(db, "objects", "hidden_faces") ? QString("o.hidden_faces") : QString("NULL")) +
        ", o.id, " +
        (hasColumn(db, "objects", "parent_object_id") ? QString("o.parent_object_id") : QString("NULL")) +
        " FROM objects o LEFT JOIN shapes s ON s.key = o.geometry ";

    // Reads the current row of an object query; null if the object is unusable.
    auto readObject = [](const QSqlQuery& q) -> std::unique_ptr<Part> {
        auto part = std::make_unique<Part>();
        part->name = q.value(0).toString();
        if (!prim::kindFromId(q.value(1).toString(), part->kind)) return nullptr;  // unknown type
        part->visible = q.value(2).toInt() != 0;
        part->color = colorFromString(q.value(3).toString());
        applyRecipe(*part, fromJson(q.value(4).toString()));
        part->geomKey = q.value(5).toString();
        display::fromId(q.value(7).toString(), part->display);  // keeps default if unknown
        part->placement = placementFromJson(q.value(9).toString());
        part->selectable = q.value(10).isNull() || q.value(10).toInt() != 0;
        TopoDS_Shape geometry;
        if (!q.value(6).toByteArray().isEmpty() && shapeFromBytes(q.value(6).toByteArray(), geometry)) {
            part->geometry = geometry;
            part->updatePlacedShape();
        } else if (part->isParametric()) {
            part->setShape(part->buildShape());  // geometry missing: rebuild from the recipe
        } else if (part->kind == PrimKind::PartFile) {  // (its pieces' shape: made again from them)
            TopoDS_Compound none;
            BRep_Builder().MakeCompound(none);
            part->geometry = none;
            part->updatePlacedShape();
        }
        if (part->shape.IsNull() && !(part->ghost && !part->remake.isEmpty())) return nullptr;  // (a ghost: made again)
        for (const QString& i : q.value(12).toString().split(',', Qt::SkipEmptyParts)) {
            // after the geometry (setShape clears them); "s3": solid 3
            if (i.startsWith('s')) part->hiddenSolids.insert(i.mid(1).toInt());
            else part->hiddenFaces.insert(i.toInt());
        }
        applySubAppearance(*part, fromJson(q.value(4).toString()));
        return part;
    };

    // Entries per parent collection (-1: the root), with their position.
    std::map<qlonglong, std::vector<std::pair<int, LoadedEntry>>> byParent;
    std::map<qlonglong, std::pair<qlonglong, std::pair<int, LoadedEntry>>> collections;  // id -> parent

    QSqlQuery qr(db);
    qr.prepare(select);
    if (!exec(qr, error)) return false;
    std::map<qlonglong, std::vector<std::pair<int, LoadedEntry>>> groupsOf;  // object id -> groups
    std::map<const Part*, qlonglong> objectIds;
    while (qr.next()) {
        LoadedEntry entry;
        entry.part = readObject(qr);
        if (!entry.part) continue;
        objectIds[entry.part.get()] = qr.value(13).toLongLong();
        if (!qr.value(14).isNull()) {  // an old group, under its object (or group)
            groupsOf[qr.value(14).toLongLong()].emplace_back(qr.value(8).toInt(), std::move(entry));
            continue;
        }
        const qlonglong parent = qr.value(11).isNull() ? -1 : qr.value(11).toLongLong();
        byParent[parent].emplace_back(qr.value(8).toInt(), std::move(entry));
    }
    for (auto& [object, groups] : groupsOf)
        std::stable_sort(groups.begin(), groups.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });

    const bool nested = hasColumn(db, "collections", "parent_id");
    QSqlQuery qc(db);
    qc.prepare(QString("SELECT id, name, position, visible, %1, %2, %3, %4, %5, %6, %7, %8 FROM collections")
                   .arg(hasColumn(db, "collections", "selectable") ? "selectable" : "NULL")
                   .arg(nested ? "parent_id" : "NULL")
                   .arg(hasColumn(db, "collections", "views") ? "views" : "NULL")
                   .arg(hasColumn(db, "collections", "locked") ? "locked" : "NULL")
                   .arg(hasColumn(db, "collections", "label") ? "label" : "NULL")
                   .arg(hasColumn(db, "collections", "expanded") ? "expanded" : "NULL")
                   .arg(hasColumn(db, "collections", "highlighted") ? "highlighted" : "NULL")
                   .arg(hasColumn(db, "collections", "uid") ? "uid" : "NULL"));
    if (!exec(qc, error)) return false;
    std::vector<std::pair<qlonglong, qlonglong>> collIds;  // id, parent
    while (qc.next()) {
        LoadedEntry entry;
        entry.collection = qc.value(1).toString();
        entry.collectionVisible = qc.value(3).isNull() || qc.value(3).toInt() != 0;
        entry.collectionSelectable = qc.value(4).isNull() || qc.value(4).toInt() != 0;
        entry.collectionLocked = !qc.value(7).isNull() && qc.value(7).toInt() != 0;
        entry.collectionExpanded = !qc.value(9).isNull() && qc.value(9).toInt() != 0;  // older studies: folded
        // Its frame's color (an older "1" or "0": orange or none).
        const QString lit = qc.value(10).isNull() ? QString() : qc.value(10).toString();
        entry.collectionHighlight = lit == "1" ? QString("#ff8c00") : lit == "0" ? QString() : lit;
        entry.uid = qc.value(11).isNull() ? 0 : qc.value(11).toLongLong();
        entry.label = !qc.value(8).isNull();
        if (entry.label) entry.labelStyle = qc.value(8).toString() == "{}" ? QString() : qc.value(8).toString();
        const QJsonObject views = QJsonDocument::fromJson(qc.value(6).toString().toUtf8()).object();
        for (auto it = views.begin(); it != views.end(); ++it) entry.collectionViews[it.key().toInt()] = it.value().toBool();
        const qlonglong id = qc.value(0).toLongLong();
        const qlonglong parent = qc.value(5).isNull() ? -1 : qc.value(5).toLongLong();
        auto& slot = collections[id];
        slot.first = parent;
        slot.second.first = qc.value(2).toInt();
        slot.second.second = std::move(entry);
        collIds.emplace_back(id, parent);
    }
    // Builds the content of a level, sorted by position (recursively).
    std::function<std::vector<LoadedEntry>(qlonglong)> level = [&](qlonglong parent) {
        std::vector<std::pair<int, LoadedEntry>> sorted = std::move(byParent[parent]);
        for (const auto& [id, p] : collIds) {
            if (p != parent) continue;
            auto& [position, entry] = collections[id].second;
            entry.children = level(id);
            sorted.emplace_back(position, std::move(entry));
        }
        std::stable_sort(sorted.begin(), sorted.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<LoadedEntry> result;
        // Older studies: the groups of an object (and theirs) come right after
        // it, as plain objects.
        // A Part: its pieces and joints under it.
        std::function<void(LoadedEntry&)> nest = [&](LoadedEntry& e) {
            const auto id = objectIds.find(e.part.get());
            if (id == objectIds.end()) return;
            for (auto& [gpos, g] : groupsOf[id->second]) {
                nest(g);
                e.children.push_back(std::move(g));
            }
        };
        std::function<void(LoadedEntry&)> addWithGroups = [&](LoadedEntry& entry) {
            if (entry.part && entry.part->kind == PrimKind::PartFile) {
                nest(entry);
                result.push_back(std::move(entry));
                return;
            }
            const auto id = entry.part ? objectIds.find(entry.part.get()) : objectIds.end();
            result.push_back(std::move(entry));
            if (id == objectIds.end()) return;
            for (auto& [gpos, group] : groupsOf[id->second]) addWithGroups(group);
        };
        for (auto& [pos, entry] : sorted) addWithGroups(entry);
        return result;
    };
    entries = level(-1);
    return true;
}

}  // namespace study
