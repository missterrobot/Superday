#pragma once

#include <QJsonArray>
#include <QString>
#include <optional>

namespace ic {

// Recompute arithmetic supplied alongside a spoken answer. Agreement does
// not certify the assumptions, financial convention, or source transcript.
struct CalculationCheck {
    int matched = 0;
    int skipped = 0;
    QString warning;

    static std::optional<double> evaluate(const QString &formula);
    static CalculationCheck inspect(const QString &answer, const QJsonArray &checks);
};

} // namespace ic
