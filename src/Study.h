// Study files (*.cdos): reading and writing.
//
// A study file is a SQLite database:
//   meta        (key, value)        format, version, view (camera), application data
//   collections (id, parent_id, position, name, visible, selectable)
//   objects     (id, collection_id, position, name, type, visible, color, recipe, geometry,
//                display, placement) — collection_id is NULL for objects at the root
//                of the tree; placement is the 3x4 matrix of the object's translation /
//                rotation (JSON array, row by row), the stored geometry being unplaced
//   shapes      (key, format, data) geometry as OpenCascade binary BREP
//
// - "recipe" is JSON describing how the object was made (primitive parameters,
//   source file...). The resulting geometry is stored too, so that heavy
//   operations never need to be replayed when a study is opened.
// - Saving is transactional (a crash cannot corrupt the file) and incremental:
//   a geometry already present in the file (same key) is not written again.
#pragma once

#include <map>

#include "Model.h"

#include <QJsonObject>
#include <QString>
#include <memory>
#include <vector>

namespace study {

constexpr int kFormatVersion = 1;
constexpr const char* kFileFilter = "Cadeos studies (*.cdos *.cadeos);;All files (*)";
constexpr const char* kSuffix = "cdos";

/// An entry of the scene tree to save: an object (part set), or a collection
/// with its content (objects and collections, any depth). Parts are owned by
/// the caller.
struct EntryToSave {
    const Part* part = nullptr;
    QString collection;
    bool collectionVisible = true;  // in view 1
    std::map<int, bool> collectionViews;  // other views with their own visibility
    bool collectionSelectable = true;
    bool collectionLocked = false;
    bool collectionExpanded = true;  // unfolded in the tree
    QString collectionHighlight;  // its name framed in this color (issues 194, 218)
    bool label = false;      // a text label (collection = its text)
    QString labelStyle;
    qint64 uid = 0;          // a folder's or a label's unique id (the objects' counter)
    std::vector<EntryToSave> children;
};

/// An entry read from a file (same tree); parts have their shape set, no
/// presentation yet.
struct LoadedEntry {
    std::unique_ptr<Part> part;  // an object, or null for a collection
    QString collection;
    bool collectionVisible = true;  // in view 1
    std::map<int, bool> collectionViews;  // other views with their own visibility
    bool collectionSelectable = true;
    bool collectionLocked = false;
    bool collectionExpanded = true;  // unfolded in the tree
    QString collectionHighlight;  // its name framed in this color (issues 194, 218)
    bool label = false;      // a text label (collection = its text)
    QString labelStyle;
    qint64 uid = 0;          // a folder's or a label's unique id (0: an older study, one given on loading)
    std::vector<LoadedEntry> children;
};

struct Content {
    QJsonObject view;  // camera state, see Viewer::cameraState()
    QJsonObject app;   // application data (name counters, dev-mode session state...)
};

/// Entries are saved in order; collections and root objects share the same
/// position numbering (objects of a collection have their own).
bool save(const QString& path, const std::vector<EntryToSave>& entries, const Content& content,
          QString* error);

bool load(const QString& path, std::vector<LoadedEntry>& entries, Content& content,
          QString* error);

}  // namespace study
