#pragma once

#include "persistence/Database.h"

#include <QString>
#include <QVector>

namespace ic {

struct ExtractionResult {
    QString format;
    QString text;
    QString limitation;
    QVector<FactRecord> facts;
    bool ok = false;
};

class DocumentExtractor {
public:
    static ExtractionResult extractFile(const QString &path);
    static ExtractionResult extractBytes(const QString &filename, const QByteArray &bytes);
    static QVector<FactRecord> factsFromText(const QString &text);
    static bool isResumeProse(const QString &text);
};

}  // namespace ic
