#pragma once

#include <QString>

namespace ic {

struct ModelPrice {
    double inputPerMillion = 0;
    double outputPerMillion = 0;
    QString source;
};

class Pricing {
public:
    static ModelPrice lookup(const QString &model);
    static double estimateUsd(const QString &model, int inputTokens, int outputTokens);
};

}  // namespace ic
