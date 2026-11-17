#include "Study.h"

#include <BinTools.hxx>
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
        if (!p.sourceFile.isEmpty()) r["sourceFile"] = p.sourceFile;
        if (!p.inputs.isEmpty()) {
            r["operation"] = prim::kindId(p.kind);
            r["inputs"] = QJsonArray::fromStringList(p.inputs);
        }
    }
    return r;
}

void applyRecipe(Part& p, const QJsonObject& r) {
    const QJsonArray base = r["base"].toArray();
    const QJsonArray params = r["params"].toArray();
    for (int i = 0; i < 3; ++i) {
        if (i < base.size()) p.base[i] = base[i].toDouble();
        if (i < params.size()) p.params[i] = params[i].toDouble();
    }
    p.sourceFile = r["sourceFile"].toString();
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
    {
        QSqlQuery q(db);
        q.prepare("SELECT key FROM shapes");
        if (!exec(q, error)) return fail();
        while (q.next()) storedShapes.insert(q.value(0).toString());
    }

    // Writes one object (and its geometry if not already in the file).
    auto writeObject = [&](const Part* p, const QVariant& collId, int position) {
        if (!p->geomKey.isEmpty() && !storedShapes.contains(p->geomKey) && !p->geometry.IsNull()) {
            QSqlQuery qs(db);
            qs.prepare("INSERT INTO shapes (key, format, data) VALUES (?, ?, ?)");
            qs.addBindValue(p->geomKey);
            qs.addBindValue(kShapeFormat);
            qs.addBindValue(shapeToBytes(p->geometry));
            if (!exec(qs, error)) return false;
            storedShapes.insert(p->geomKey);
        }
        QSqlQuery qo(db);
        qo.prepare(
            "INSERT INTO objects (collection_id, position, name, type, visible, color,"
            " recipe, geometry, display, placement) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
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
        return exec(qo, error);
    };

    int position = 0;
    for (const auto& entry : entries) {
        const int entryPos = position++;
        if (entry.part) {  // object at the root
            if (!writeObject(entry.part, QVariant(QMetaType::fromType<qlonglong>()), entryPos))
                return fail();
            continue;
        }
        QSqlQuery qc(db);
        qc.prepare("INSERT INTO collections (position, name, visible) VALUES (?, ?, ?)");
        qc.addBindValue(entryPos);
        qc.addBindValue(entry.collection);
        qc.addBindValue(entry.collectionVisible ? 1 : 0);
        if (!exec(qc, error)) return fail();
        const qlonglong collId = qc.lastInsertId().toLongLong();
        int objPos = 0;
        for (const Part* p : entry.parts)
            if (!writeObject(p, collId, objPos++)) return fail();
    }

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
    const QString select =
        "SELECT o.name, o.type, o.visible, o.color, o.recipe, o.geometry, s.data, " +
        displayColumn + ", o.position, " + placementColumn +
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
        TopoDS_Shape geometry;
        if (shapeFromBytes(q.value(6).toByteArray(), geometry)) {
            part->geometry = geometry;
            part->updatePlacedShape();
        } else if (part->isParametric()) {
            part->setShape(part->buildShape());  // geometry missing: rebuild from the recipe
        }
        if (part->shape.IsNull()) return nullptr;
        return part;
    };

    // Top-level entries (collections and root objects) sorted by their shared position.
    std::vector<std::pair<int, LoadedEntry>> sorted;

    QSqlQuery qr(db);
    qr.prepare(select + "WHERE o.collection_id IS NULL");
    if (!exec(qr, error)) return false;
    while (qr.next()) {
        LoadedEntry entry;
        entry.part = readObject(qr);
        if (entry.part) sorted.emplace_back(qr.value(8).toInt(), std::move(entry));
    }

    QSqlQuery qc(db);
    qc.prepare("SELECT id, name, position, visible FROM collections");
    if (!exec(qc, error)) return false;
    while (qc.next()) {
        LoadedEntry entry;
        entry.collection = qc.value(1).toString();
        entry.collectionVisible = qc.value(3).isNull() || qc.value(3).toInt() != 0;
        QSqlQuery qo(db);
        qo.prepare(select + "WHERE o.collection_id = ? ORDER BY o.position");
        qo.addBindValue(qc.value(0));
        if (!exec(qo, error)) return false;
        while (qo.next())
            if (auto part = readObject(qo)) entry.parts.push_back(std::move(part));
        sorted.emplace_back(qc.value(2).toInt(), std::move(entry));
    }

    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    entries.clear();
    for (auto& [pos, entry] : sorted) entries.push_back(std::move(entry));
    return true;
}

}  // namespace study
