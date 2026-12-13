// A number field that never limits what is typed or pasted: any text is
// accepted, and only read when the value is needed. Text that is not a number
// turns the field red (with the reason in its tooltip).
//
// Reading is lenient, for values copied from elsewhere: spaces (also
// non-breaking and thin ones) are ignored, typographic dashes and minus signs
// are minus signs, a lone comma is the decimal point (with a dot present,
// commas are thousands separators), "e" / "E" give an exponent.
#pragma once

#include <QLineEdit>

#include <functional>

class NumberEdit : public QLineEdit {
    Q_OBJECT
public:
    explicit NumberEdit(double value = 0, QWidget* parent = nullptr);

    /// The value; ok = false (and 0 returned) when the text is not a number.
    double value(bool* ok = nullptr) const;
    bool isValid() const;
    /// Shows the value with as many digits as needed to give it back exactly.
    void setValue(double value);
    /// Mouse wheel: +/- step (x10 with Ctrl). 0: no wheel.
    void setStep(double step) { myStep = step; }
    /// Whole numbers only (the field is red otherwise).
    void setIntegerOnly(bool integer);
    bool integerOnly() const { return myIntegerOnly; }
    /// A main value of its panel: a blue background (red still wins when not a number).
    void setPrimary(bool primary);
    bool isPrimary() const { return myPrimary; }
    /// Red with the reason if the text is not a number; otherwise its usual look.
    void showValidity();

    /// Lenient reading of a number (see above); false if the text is not one.
    static bool parse(const QString& text, double& value, QString* error = nullptr);
    /// Shortest text giving back exactly this value.
    static QString format(double value);

    // Parameters (the study's, Cadeos gives them): a field may hold an expression ("l / 2", "h") or set a
    // parameter ("h = 10"); on Return / leaving the field the parameter is set, and the field shows the
    // number, or keeps the reference ("h=10") when `keepReferences` says so (parametric).
    using Lookup = std::function<bool(const QString& name, double& value)>;
    using Assign = std::function<void(const QString& name, const QString& expression)>;
    static void setParameters(Lookup lookup, Assign assign, std::function<bool()> keepReferences);
    /// A number, or an expression of the parameters (tables: fillet radii...); false with the reason.
    static bool evaluate(const QString& text, double& value, QString* error = nullptr);
    /// The parameter a text refers to ("h" or "h = ...": h); empty otherwise.
    static QString referenceIn(const QString& text);

signals:
    /// The text changed (typed, pasted, wheel); the value may be invalid.
    void edited();
    /// The value changed by the wheel.
    void stepped();

protected:
    void wheelEvent(QWheelEvent* event) override;

private:
    bool read(double& value, QString* error) const;  // a number, else an expression of the parameters
    void commitParameters();

    double myStep = 1.0;
    bool myIntegerOnly = false;
    bool myPrimary = false;
};
