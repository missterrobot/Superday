#include "conversation/CalculationCheck.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>
#include <limits>

namespace ic {
namespace {

constexpr double invalid = std::numeric_limits<double>::quiet_NaN();

// One initial investment and nonnegative, equally spaced annual receipts.
// A conventional series has a unique root. Reject ambiguous cash flows.
double irrPercent(const QList<double> &flows)
{
    if (flows.size() < 2 || flows.front() >= 0)
        return invalid;
    bool receipt = false;
    for (qsizetype i = 1; i < flows.size(); ++i) {
        if (flows[i] < 0)
            return invalid;
        receipt |= flows[i] > 0;
    }
    if (!receipt)
        return invalid;
    auto npv = [&](double factor) {
        double pv = 0;
        for (auto i = flows.size() - 1; i > 0; --i)
            pv = (pv + flows[i]) / factor;
        return flows.front() + pv;
    };
    double lo = 0;
    double hi = 1;
    while (hi < 1e9 && npv(hi) > 0)
        hi *= 2;
    if (npv(hi) > 0)
        return invalid;
    for (int i = 0; i < 100; ++i) {
        const double mid = (lo + hi) / 2;
        if (npv(mid) > 0)
            lo = mid;
        else
            hi = mid;
    }
    return 100 * ((lo + hi) / 2 - 1);
}

// Small bounded grammar. Never evaluate generated code or resolve variables.
class Parser {
public:
    explicit Parser(QStringView source) : input(source) {}

    std::optional<double> run()
    {
        if (input.size() > 256)
            return {};
        const auto result = sum();
        spaces();
        if (!input.isEmpty() || !std::isfinite(result))
            return {};
        return result;
    }
private:
    QStringView input;
    int depth = 0;

    void spaces()
    {
        while (!input.isEmpty() && input.front().isSpace())
            input = input.sliced(1);
    }

    bool take(QChar c)
    {
        spaces();
        if (input.isEmpty() || input.front() != c)
            return false;
        input = input.sliced(1);
        return true;
    }

    double sum()
    {
        double x = product();
        while (std::isfinite(x)) {
            if (take('+')) x += product();
            else if (take('-')) x -= product();
            else break;
        }
        return x;
    }

    double product()
    {
        double x = power();
        while (std::isfinite(x)) {
            if (take('*')) x *= power();
            else if (take('/')) {
                const auto divisor = power();
                if (!std::isfinite(divisor) || divisor == 0)
                    return invalid;
                x /= divisor;
            } else break;
        }
        return x;
    }

    double power()
    {
        if (depth >= 20)
            return invalid;
        ++depth;
        double x;
        if (take('-')) x = -power();
        else {
            x = atom();
            if (std::isfinite(x) && take('^')) {
                const auto exponent = power();
                x = std::isfinite(exponent) && !(x == 0 && exponent <= 0)
                    ? std::pow(x, exponent) : invalid;
            }
        }
        --depth;
        return x;
    }

    double atom()
    {
        if (take('(')) {
            const double x = sum();
            return take(')') ? x : invalid;
        }
        qsizetype letters = 0;
        while (letters < input.size() && input[letters].isLetter())
            ++letters;
        if (letters) {
            const auto name = input.left(letters);
            input = input.sliced(letters);
            if (!take('('))
                return invalid;
            QList<double> args;
            do {
                const double x = sum();
                if (!std::isfinite(x) || args.size() >= 60)
                    return invalid;
                args.append(x);
            } while (take(','));
            if (!take(')'))
                return invalid;
            if (name == u"irr")
                return irrPercent(args);
            // All rates are percentage points. These are deliberately
            // single-period operations, not inferred waterfall assumptions.
            if (name == u"debt" && args.size() == 3)
                return args[0] + args[1] - args[2];
            if (args.size() != 2)
                return invalid;
            const auto a = args[0], b = args[1];
            if (name == u"min") return qMin(a, b);
            if (name == u"max") return qMax(a, b);
            if (name == u"moic" && b > 0) return a / b;
            if (name == u"ev") return a * b;
            if (name == u"equity") return a - b;
            if (name == u"fee" && a >= 0 && b >= 0) return a * b / 100;
            if (name == u"carry" && b >= 0 && b <= 100) return qMax(0., a) * b / 100;
            if (name == u"change" && a > 0) return 100 * (b - a) / a;
            return invalid;
        }
        qsizetype count = 0;
        while (count < input.size() && (input[count].isDigit() || input[count] == '.'))
            ++count;
        bool ok = false;
        const auto number = input.left(count).toDouble(&ok);
        input = input.sliced(count);
        return ok && std::isfinite(number) ? number : invalid;
    }
};

} // namespace

std::optional<double> CalculationCheck::evaluate(const QString &formula)
{
    return Parser(formula).run();
}

CalculationCheck CalculationCheck::inspect(const QString &answer, const QJsonArray &checks)
{
    CalculationCheck result;
    // Match a complete number, allowing dollar signs and thousands separators.
    QString normalized = answer;
    normalized.remove(QRegularExpression(QStringLiteral(R"((?<=\d),(?=\d{3}\b))")));
    normalized.replace(QChar(0x2212), QLatin1Char('-'));
    normalized.remove(QLatin1Char('$'));
    static const QRegularExpression token(QStringLiteral(R"(-?\d+(?:\.\d+)?)"));
    for (qsizetype i = 0; i < qMin<qsizetype>(checks.size(), 8); ++i) {
        const auto obj = checks[i].toObject();
        const auto value = obj.value(QStringLiteral("value"));
        const auto calc = evaluate(obj.value(QStringLiteral("calc")).toString());
        auto matches = token.globalMatch(normalized);
        bool linked = false;
        while (value.isDouble() && calc && matches.hasNext()) {
            const auto literal = matches.next().captured();
            if (literal.toDouble() != value.toDouble())
                continue;
            linked = true;
            const auto dot = literal.indexOf('.');
            const auto decimals = dot < 0 ? 0 : literal.size() - dot - 1;
            const double tolerance = 0.5 * std::pow(10., -decimals) + 1e-9;
            if (std::abs(*calc - value.toDouble()) > tolerance) {
                result.warning = QStringLiteral("Check math: answer %1, formula gives %2")
                                     .arg(literal, QString::number(*calc, 'g', 7));
                return result;
            }
            ++result.matched;
            break;
        }
        if (!linked)
            ++result.skipped;
    }
    return result;
}

} // namespace ic
