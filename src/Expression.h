// Expressions of the parameters table and of the number fields: numbers, parameters (by name), + - * / ^,
// parentheses, functions (trigonometry in radians: deg() and rad() convert), constants pi and e.
// "h = expression" assigns a parameter (Cadeos does it; evaluate() reads only the right side).
#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace expr {

/// A parameter's value by its name; false if there is none (or it cannot be computed).
using Lookup = std::function<bool(const QString& name, double& value)>;

/// The value of an expression; false with the reason. `names`: the parameters it uses.
bool evaluate(const QString& text, const Lookup& lookup, double& value, QString* error = nullptr,
              QStringList* names = nullptr);
/// "name = expression": true, with its two sides.
bool isAssignment(const QString& text, QString& name, QString& expression);
/// A parameter's name: a letter or _, then letters, digits or _ (not a function or a constant).
bool isName(const QString& text);
/// Every parameter name an expression mentions (a reference: "h", "l/2"...).
QStringList namesIn(const QString& text);
/// The names that are known but have no value now (an empty parameter): said "empty", not "not defined".
void setEmptyNames(std::function<bool(const QString&)> isEmpty);
/// What can be written (the [?] of the Parameters panel), as HTML.
QString help();

}  // namespace expr
