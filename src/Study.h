// Study files (*.cadeos): reading and writing.
//
// A study file is a SQLite database:
//   meta        (key, value)        format, version, view (camera), application data
//   collections (id, position, name, visible)
//   objects     (id, collection_id, position, name, type, visible, color, recipe, geometry,
//                display)
//   shapes      (key, format, data) geometry as OpenCascade binary BREP
//
// - "recipe" is JSON describing how the object was made (primitive parameters,
//   source file...). The resulting geometry is stored too, so that heavy
//   operations never need to be replayed when a study is opened.
// - Saving is transactional (a crash cannot corrupt the file) and incremental:
//   a geometry already present in the file (same key) is not written again.
#pragma once

#include "Model.h"

#include <QJsonObject>
#include <QString>
#include <memory>
#include <vector>

namespace study {

constexpr int kFormatVersion = 1;
constexpr const char* kFileFilter = "Cadeos studies (*.cadeos);;All files (*)";
constexpr const char* kSuffix = "cadeos";

/// A collection to save; parts are owned by the caller.
struct CollectionToSave {
    QString name;
    bool visible = true;
    std::vector<const Part*> parts;
};

/// A collection read from a file; parts have their shape set, no presentation yet.
struct LoadedCollection {
    QString name;
    bool visible = true;
    std::vector<std::unique_ptr<Part>> parts;
};

struct Content {
    QJsonObject view;  // camera state, see Viewer::cameraState()
    QJsonObject app;   // application data (name counters, dev-mode session state...)
};

bool save(const QString& path, const std::vector<CollectionToSave>& collections,
          const Content& content, QString* error);

bool load(const QString& path, std::vector<LoadedCollection>& collections, Content& content,
          QString* error);

}  // namespace study
