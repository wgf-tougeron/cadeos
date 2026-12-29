#include "Expression.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace expr {

namespace {

struct Function {
    int arity;  // -1: one or more
    std::function<double(const std::vector<double>&)> f;
    const char* help;
};

const std::map<QString, Function>& functions() {
    static const std::map<QString, Function> table = {
        {"sin", {1, [](const auto& a) { return std::sin(a[0]); }, "sine (x in radians)"}},
        {"cos", {1, [](const auto& a) { return std::cos(a[0]); }, "cosine (x in radians)"}},
        {"tan", {1, [](const auto& a) { return std::tan(a[0]); }, "tangent (x in radians)"}},
        {"asin", {1, [](const auto& a) { return std::asin(a[0]); }, "arc sine (radians)"}},
        {"acos", {1, [](const auto& a) { return std::acos(a[0]); }, "arc cosine (radians)"}},
        {"atan", {1, [](const auto& a) { return std::atan(a[0]); }, "arc tangent (radians)"}},
        {"atan2", {2, [](const auto& a) { return std::atan2(a[0], a[1]); }, "angle of the point (x, y): atan2(y, x), radians"}},
        {"deg", {1, [](const auto& a) { return a[0] * 180 / M_PI; }, "radians to degrees"}},
        {"rad", {1, [](const auto& a) { return a[0] * M_PI / 180; }, "degrees to radians"}},
        {"sqrt", {1, [](const auto& a) { return std::sqrt(a[0]); }, "square root"}},
        {"cbrt", {1, [](const auto& a) { return std::cbrt(a[0]); }, "cube root"}},
        {"abs", {1, [](const auto& a) { return std::abs(a[0]); }, "absolute value"}},
        {"sign", {1, [](const auto& a) { return double((a[0] > 0) - (a[0] < 0)); }, "-1, 0 or 1"}},
        {"round", {1, [](const auto& a) { return std::round(a[0]); }, "nearest whole number"}},
        {"floor", {1, [](const auto& a) { return std::floor(a[0]); }, "whole number below"}},
        {"ceil", {1, [](const auto& a) { return std::ceil(a[0]); }, "whole number above"}},
        {"trunc", {1, [](const auto& a) { return std::trunc(a[0]); }, "whole part"}},
        {"min", {-1, [](const auto& a) { return *std::min_element(a.begin(), a.end()); }, "the smallest: min(x, y, ...)"}},
        {"max", {-1, [](const auto& a) { return *std::max_element(a.begin(), a.end()); }, "the largest: max(x, y, ...)"}},
        {"clamp", {3, [](const auto& a) { return std::clamp(a[0], std::min(a[1], a[2]), std::max(a[1], a[2])); },
                   "x kept between a and b: clamp(x, a, b)"}},
        {"mod", {2, [](const auto& a) { return std::fmod(a[0], a[1]); }, "remainder of x / y: mod(x, y)"}},
        {"pow", {2, [](const auto& a) { return std::pow(a[0], a[1]); }, "x to the power y (also x ^ y)"}},
        {"hypot", {2, [](const auto& a) { return std::hypot(a[0], a[1]); }, "sqrt(x^2 + y^2)"}},
        {"exp", {1, [](const auto& a) { return std::exp(a[0]); }, "e to the power x"}},
        {"ln", {1, [](const auto& a) { return std::log(a[0]); }, "natural logarithm"}},
        {"log10", {1, [](const auto& a) { return std::log10(a[0]); }, "logarithm base 10"}},
        {"log2", {1, [](const auto& a) { return std::log2(a[0]); }, "logarithm base 2"}},
    };
    return table;
}

const std::map<QString, double>& constants() {
    static const std::map<QString, double> table = {{"pi", M_PI}, {"e", M_E}};
    return table;
}

/// Recursive descent: expression = term (+ | - term)*; term = power (* | / power)*; power = unary (^ power)?;
/// unary = (- | +) unary | primary; primary = number | name | name ( args ) | ( expression ).
class Parser {
public:
    static inline std::function<bool(const QString&)> gIsEmpty;
    Parser(const QString& text, const Lookup& lookup, QStringList* names)
        : myText(text), myLookup(lookup), myNames(names) {}

    bool run(double& value, QString& error) {
        if (!expression(value)) {
            error = myError;
            return false;
        }
        skip();
        if (myPos < myText.size()) {
            error = QString("Unexpected \"%1\"").arg(myText.mid(myPos, 8));
            return false;
        }
        return true;
    }

private:
    void skip() {
        while (myPos < myText.size() && myText[myPos].isSpace()) ++myPos;
    }
    bool take(QChar c) {
        skip();
        if (myPos < myText.size() && myText[myPos] == c) {
            ++myPos;
            return true;
        }
        return false;
    }
    bool fail(const QString& why) {
        if (myError.isEmpty()) myError = why;
        return false;
    }
    bool expression(double& v) {
        if (!term(v)) return false;
        for (;;) {
            if (take('+')) {
                double r;
                if (!term(r)) return false;
                v += r;
            } else if (take('-')) {
                double r;
                if (!term(r)) return false;
                v -= r;
            } else {
                return true;
            }
        }
    }
    bool term(double& v) {
        if (!power(v)) return false;
        for (;;) {
            if (take('*')) {
                double r;
                if (!power(r)) return false;
                v *= r;
            } else if (take('/')) {
                double r;
                if (!power(r)) return false;
                if (r == 0) return fail("Division by zero");
                v /= r;
            } else {
                return true;
            }
        }
    }
    bool power(double& v) {
        if (!unary(v)) return false;
        if (take('^')) {
            double r;
            if (!power(r)) return false;  // right-associative
            v = std::pow(v, r);
        }
        return true;
    }
    bool unary(double& v) {
        if (take('-')) {
            if (!unary(v)) return false;
            v = -v;
            return true;
        }
        if (take('+')) return unary(v);
        return primary(v);
    }
    bool primary(double& v) {
        skip();
        if (take('(')) {
            if (!expression(v)) return false;
            return take(')') ? true : fail("Missing \")\"");
        }
        if (myPos >= myText.size()) return fail("Something is missing at the end");
        const QChar c = myText[myPos];
        if (c.isDigit() || c == '.') {
            int end = myPos;
            while (end < myText.size() && (myText[end].isDigit() || myText[end] == '.')) ++end;
            if (end < myText.size() && (myText[end] == 'e' || myText[end] == 'E')) {  // an exponent
                int e = end + 1;
                if (e < myText.size() && (myText[e] == '+' || myText[e] == '-')) ++e;
                if (e < myText.size() && myText[e].isDigit()) {
                    end = e;
                    while (end < myText.size() && myText[end].isDigit()) ++end;
                }
            }
            bool ok = false;
            v = myText.mid(myPos, end - myPos).toDouble(&ok);
            if (!ok) return fail(QString("\"%1\" is not a number").arg(myText.mid(myPos, end - myPos)));
            myPos = end;
            return true;
        }
        if (c.isLetter() || c == '_') {
            int end = myPos;
            while (end < myText.size() && (myText[end].isLetterOrNumber() || myText[end] == '_')) ++end;
            const QString name = myText.mid(myPos, end - myPos);
            myPos = end;
            if (take('(')) {  // a function
                const auto f = functions().find(name);
                if (f == functions().end()) return fail(QString("No function %1()").arg(name));
                std::vector<double> args;
                if (!take(')')) {
                    for (;;) {
                        double a;
                        if (!expression(a)) return false;
                        args.push_back(a);
                        if (take(')')) break;
                        if (!take(',')) return fail("Missing \",\" or \")\"");
                    }
                }
                const int n = f->second.arity;
                if ((n >= 0 && int(args.size()) != n) || (n < 0 && args.empty()))
                    return fail(QString("%1() takes %2").arg(name, n < 0 ? QString("one value or more")
                                                                          : QString("%1 value%2").arg(n).arg(n > 1 ? "s" : "")));
                v = f->second.f(args);
                return true;
            }
            if (const auto k = constants().find(name); k != constants().end()) {
                v = k->second;
                return true;
            }
            if (myNames && !myNames->contains(name)) myNames->append(name);
            if (!myLookup || !myLookup(name, v))
                return fail(QString(gIsEmpty && gIsEmpty(name) ? "%1 is empty" : "%1 is not defined").arg(name));
            return true;
        }
        return fail(QString("Unexpected \"%1\"").arg(c));
    }

    const QString& myText;
    const Lookup& myLookup;
    QStringList* myNames;
    int myPos = 0;
    QString myError;
};

}  // namespace

void setEmptyNames(std::function<bool(const QString&)> isEmpty) { Parser::gIsEmpty = std::move(isEmpty); }

bool evaluate(const QString& text, const Lookup& lookup, double& value, QString* error, QStringList* names) {
    QString why;
    if (text.trimmed().isEmpty()) {
        if (error) *error = "Empty";
        return false;
    }
    Parser parser(text, lookup, names);
    if (!parser.run(value, why)) {
        if (error) *error = why;
        return false;
    }
    if (!std::isfinite(value)) {
        if (error) *error = "Not a finite number";
        return false;
    }
    return true;
}

bool isName(const QString& text) {
    static const QRegularExpression pattern("^[A-Za-z_][A-Za-z0-9_]*$");
    return pattern.match(text).hasMatch() && !functions().count(text) && !constants().count(text);
}

bool isAssignment(const QString& text, QString& name, QString& expression) {
    const int eq = text.indexOf('=');
    if (eq < 0) return false;
    name = text.left(eq).trimmed();
    expression = text.mid(eq + 1).trimmed();
    return isName(name);
}

QStringList namesIn(const QString& text) {
    QStringList names;
    double ignored = 0;
    evaluate(text, [](const QString&, double& v) { v = 1; return true; }, ignored, nullptr, &names);
    return names;
}

QString help() {
    QString rows;
    for (const auto& [name, f] : functions())
        rows += QString("<tr><td><b>%1</b>(%2)</td><td>%3</td></tr>")
                    .arg(name, f.arity == 2 ? "x, y" : f.arity == 3 ? "x, a, b" : f.arity < 0 ? "x, y, ..." : "x", f.help);
    return "<p><b>In a parameter or a number field</b>: numbers, parameters by name, + - * / ^ (power), ( ), "
           "pi, e and these functions (angles in radians: rad(30) = 30 degrees, deg(x) gives degrees).</p>"
           "<p>In a field: <b>h = 10</b> sets the parameter h (made if new); <b>h</b> or <b>l / 2</b> uses them. "
           "A parametric object keeps the reference: changing h in this table makes it out of date (Update).</p>"
           "<table cellspacing=6>" + rows + "</table>";
}

}  // namespace expr
