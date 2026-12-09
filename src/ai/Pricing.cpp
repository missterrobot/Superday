#include "ai/Pricing.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace ic {
namespace {

QJsonObject loadTable()
{
    QFile file(QStringLiteral(":/pricing/model_pricing.json"));
    if (!file.open(QIODevice::ReadOnly))
        file.setFileName(QStringLiteral("assets/model_pricing.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

}  // namespace

ModelPrice Pricing::lookup(const QString &model)
{
    const auto table = loadTable().value(QStringLiteral("models")).toObject();
    const auto entry = table.value(model).toObject();
    ModelPrice price;
    price.inputPerMillion = entry.value(QStringLiteral("inputPerMillionUsd")).toDouble();
    price.outputPerMillion = entry.value(QStringLiteral("outputPerMillionUsd")).toDouble();
    price.source = loadTable().value(QStringLiteral("source")).toString();
    return price;
}

double Pricing::estimateUsd(const QString &model, int inputTokens, int outputTokens)
{
    const auto price = lookup(model);
    return (inputTokens * price.inputPerMillion + outputTokens * price.outputPerMillion) / 1000000.0;
}

}  // namespace ic
