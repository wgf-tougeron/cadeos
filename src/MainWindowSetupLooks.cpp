// MainWindow: the panels of the looks operations (startOp: their tabs, fields, options).
#include "MainWindowIncludes.h"
#include "MainWindowSetup.h"

using namespace setup;

void MainWindow::setupOpTransparency(OpSetup& os) {  // Transparency, Deflection
    [[maybe_unused]] OpPanel* const p = os.p;
    [[maybe_unused]] const Op op = os.op;
    do {  // (break: set up)
        F shapes{"shapes", "Shapes", "click objects", K::Set, {}, TopAbs_SHAPE, true};
        shapes.explode = false;
        p->addField(-1, shapes);
        const bool any = !lookTargets().empty();
        if (op == Op::Transparency) {  // from 0 (opaque) to 1 (issue 179)
            p->addNumber(-1, "value", "Transparency", any ? selectedLook(false) : 0.5, 0, 1, 2, 0.1);
        } else {  // precision level n = deviation coefficient 10^-n, by half levels
            const double coef = selectedLook(true);
            const double level = -std::log10(coef > 0 ? coef : gDefaultDeflection);
            p->addStepped(-1, "value", "Precision level", std::round(level * 2) / 2, 0.5);
            p->addNote(-1, "coefficient");
        }
        myLookOriginals.clear();
        myLookView = activeViewId();
        break;
    } while (false);
}

void MainWindow::setupOpTriangulate(OpSetup& os) {  // Triangulate
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        F shapes = shapesField("click objects or sub-shapes");
        shapes.explode = false;  // a sub-shape is meshed as itself
        p->addField(-1, shapes);
        myTriangulateShown.Nullify();
        myMeshedUnhighlighted = false;
        // Starts from the settings of the first selected object meshed before.
        meshview::Settings start;
        for (Part* q : lookTargets())
            if (!q->meshSettings.isEmpty()) {
                start = meshview::Settings::fromJson(q->meshSettings);
                break;
            }
        // One tab per mesher, its options (the same as the export options); a field is named
        // "mesher/option" (an option of every mesher is in each tab).
        const QJsonObject values = start.toJson();
        for (const QString& mesher : meshview::meshers()) {
            const int tab = p->addTab(mesher);
            for (const meshview::Option& o : meshview::options()) {
                if (!o.forMesher(mesher)) continue;
                const QString name = mesher + "/" + o.name;
                using K = meshview::Option::Kind;
                if (o.kind == K::Choice) p->addChoice(tab, name, o.label, o.items);
                else if (o.kind == K::Check) p->addOption(tab, name, o.label, values[o.name].toBool());
                else if (o.kind == K::Number) p->addNumber(tab, name, o.label, values[o.name].toDouble(), 0, 1e12, 6, 0);
                else p->addStepped(tab, name, o.label, values[o.name].toDouble(), o.step);
            }
        }
        p->setCurrentTab(std::max(0, int(meshview::meshers().indexOf(start.mesher))));
        break;
    } while (false);
}

void MainWindow::setupOpChangeColor(OpSetup& os) {  // ChangeColor
    [[maybe_unused]] OpPanel* const p = os.p;
    do {  // (break: set up)
        F shapes = shapesField("click objects or sub-shapes");
        shapes.explode = false;  // an object is colored as a whole
        p->addField(-1, shapes);
        // Starts from the color of what is selected.
        QColor start = toQColor(defaultColor(PrimKind::Solid));
        const auto subs = selectedSubShapes();
        if (!subs.empty() && subs.front().part) {
            int index = 0;
            Part* owner = subShapeOwner(subs.front().shape, index);
            const Part::SubKey key{subs.front().shape.ShapeType(), index};
            start = owner && owner->subColors.count(key)
                        ? toQColor(fromRgb(owner->subColors.at(key)))
                        : toQColor(subs.front().part->color);
        } else if (const auto parts = selectedObjects(); !parts.empty()) {
            start = toQColor(parts.front()->color);
        }
        p->addColor(-1, "color", "Color", start);
        // The material (of the objects: their sub-shapes' objects), the first one's shown.
        const auto targets = lookTargets();
        const Part* first = targets.empty() ? nullptr : targets.front();
        auto initial = [first](int i) { return first ? materialValue(*first, i) : gDefaultMaterial[i]; };
        p->addNumber(-1, "reflection", "Reflection (0 matte, 1 mirror)", initial(0), 0, 1, 2, 0.05);
        p->addNumber(-1, "ambient", "Ambient (faces away from the light)", initial(1), 0, 1, 2, 0.05);
        p->addNumber(-1, "diffuse", "Diffuse (added facing the light)", initial(2), 0, 1, 2, 0.05);
        myColorOriginals.clear();
        break;
    } while (false);
}
