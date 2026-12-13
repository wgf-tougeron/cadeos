#include "NumberEdit.h"

#include "Expression.h"

#include <QWheelEvent>
#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace {
NumberEdit::Lookup gLookup;
NumberEdit::Assign gAssign;
std::function<bool()> gKeepReferences;
}  // namespace

void NumberEdit::setParameters(Lookup lookup, Assign assign, std::function<bool()> keepReferences) {
    gLookup = std::move(lookup);
    gAssign = std::move(assign);
    gKeepReferences = std::move(keepReferences);
}

QString NumberEdit::referenceIn(const QString& text) {
    QString name, expression;
    if (expr::isAssignment(text, name, expression)) return name;
    return expr::isName(text.trimmed()) ? text.trimmed() : QString();
}

NumberEdit::NumberEdit(double value, QWidget* parent) : QLineEdit(parent) {
    setValue(value);
    connect(this, &QLineEdit::textChanged, this, [this] {
        showValidity();
        emit edited();
    });
    connect(this, &QLineEdit::editingFinished, this, &NumberEdit::commitParameters);
}

bool NumberEdit::read(double& value, QString* error) const {
    return evaluate(text(), value, error);
}

bool NumberEdit::evaluate(const QString& text, double& value, QString* error) {
    QString why;
    if (parse(text, value, &why)) return true;
    if (!gLookup) {
        if (error) *error = why;
        return false;
    }
    QString name, expression;
    const QString right = expr::isAssignment(text, name, expression) ? expression : text;
    QString exprError;
    if (expr::evaluate(right, gLookup, value, &exprError)) return true;
    if (error) *error = exprError;
    return false;
}

/// "h = expression": h set (made if new); then the number shown, or "h=value" (references kept). A reference
/// alone ("h", "l / 2") is shown as a number unless references are kept.
void NumberEdit::commitParameters() {
    double v = 0;
    if (parse(text(), v) || !gLookup) return;  // a plain number
    QString name, expression;
    const bool assigns = expr::isAssignment(text(), name, expression);
    if (assigns && gAssign) gAssign(name, expression);
    if (!read(v, nullptr)) return;  // (red: the reason in its tooltip)
    // Parametric: what was typed ("h = 12" shows h, "D + cos(rad(a)) / 2" stays); otherwise its value.
    const bool keep = gKeepReferences && gKeepReferences();
    QString shown = format(v);
    if (keep) shown = assigns ? name : text().trimmed();
    if (shown != text()) setText(shown);
}

bool NumberEdit::parse(const QString& text, double& value, QString* error) {
    QString t;
    for (const QChar c : text) {
        const char16_t u = c.unicode();
        if (c.isSpace() || u == 0x00A0 || u == 0x2007 || u == 0x2009 || u == 0x202F || u == 0x200B)
            continue;  // spaces, including non-breaking and thin ones
        if ((u >= 0x2010 && u <= 0x2015) || u == 0x2212 || u == 0xFE63 || u == 0xFF0D) {
            t += '-';  // hyphens, dashes, minus signs
            continue;
        }
        if (u == 0xFF0B) {
            t += '+';
            continue;
        }
        t += c;
    }
    if (t.contains('.')) t.remove(',');  // 1,234.5: thousands separators
    else if (t.count(',') == 1) t.replace(',', '.');  // 1,5: decimal comma
    if (t.isEmpty()) {
        if (error) *error = "Empty";
        return false;
    }
    const QByteArray bytes = t.toLatin1();
    if (QString::fromLatin1(bytes) != t) {
        if (error) *error = "Not a number";
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const double v = std::strtod(bytes.constData(), &end);  // "C" locale (main.cpp)
    if (end == bytes.constData() || *end != '\0' || !std::isfinite(v)) {
        if (error) *error = "Not a number";
        return false;
    }
    if (errno == ERANGE && v != 0) {
        if (error) *error = "Out of range";
        return false;
    }
    value = v;
    return true;
}

QString NumberEdit::format(double value) {
    // The fewest digits giving the value back; no exponent for ordinary
    // magnitudes ("10", not "1e+01": 'g' with 1 digit writes 10 that way).
    const double magnitude = std::abs(value);
    const bool plain = magnitude == 0 || (magnitude >= 1e-5 && magnitude < 1e15);
    QString shortest;
    for (int digits = 1; digits <= 17; ++digits) {
        const QString text = QString::number(value, 'g', digits);
        if (text.toDouble() != value) continue;
        if (shortest.isEmpty()) shortest = text;
        if (!plain || !text.contains('e')) return text;
    }
    if (plain) {  // still an exponent with 17 digits: fixed notation
        for (int decimals = 0; decimals <= 20; ++decimals) {
            const QString text = QString::number(value, 'f', decimals);
            if (text.toDouble() == value) return text;
        }
    }
    return shortest.isEmpty() ? QString::number(value, 'g', 17) : shortest;
}

double NumberEdit::value(bool* ok) const {
    double v = 0;
    const bool valid = isValid() && read(v, nullptr);
    if (ok) *ok = valid;
    return valid ? v : 0;
}

bool NumberEdit::isValid() const {
    double v = 0;
    if (!read(v, nullptr)) return false;
    return !myIntegerOnly || v == std::floor(v);
}

void NumberEdit::setValue(double value) {
    setText(format(value));
}

void NumberEdit::setPrimary(bool primary) {
    myPrimary = primary;
    showValidity();
}

void NumberEdit::setIntegerOnly(bool integer) {
    myIntegerOnly = integer;
    showValidity();
}

void NumberEdit::showValidity() {
    double v = 0;
    QString error;
    bool valid = read(v, &error);
    if (valid && myIntegerOnly && v != std::floor(v)) {
        valid = false;
        error = "Not a whole number";
    }
    setStyleSheet(!valid ? QString("background-color: #ffc0c0")
                  : myPrimary ? QString("background-color: #cfe0ff; color: black")  // a main value
                              : QString());
    setToolTip(valid ? QString() : error);
}

void NumberEdit::wheelEvent(QWheelEvent* event) {
    double v = 0;
    if (myStep == 0 || !parse(text(), v)) {
        QLineEdit::wheelEvent(event);
        return;
    }
    const int notches = event->angleDelta().y() / 120;
    if (notches == 0) return;
    const double step = myStep * ((event->modifiers() & Qt::ControlModifier) ? 10 : 1);
    double next = v + notches * step;
    if (std::abs(next) < std::abs(step) * 1e-9) next = 0;  // no -1e-17 after a few steps
    setText(QString::number(next, 'g', 15));  // 0.3, not 0.30000000000000004
    emit stepped();
    event->accept();
}
