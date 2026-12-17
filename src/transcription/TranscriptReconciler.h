#pragma once

#include <QHash>
#include <QString>
#include <QVector>

namespace ic {

struct TranscriptSegment {
    QString itemId;
    QString text;
    bool committed = false;
    QString source;
};

class TranscriptReconciler {
public:
    void applyDelta(const QString &itemId, const QString &delta, const QString &source);
    void applyCompleted(const QString &itemId, const QString &transcript, const QString &source);
    QString interimText() const;
    QVector<TranscriptSegment> committed() const;
    void reset();
    static QString stitch(const QString &prior, const QString &window);
    static QString normalizeHeard(const QString &text);
    static QString trimRepeatedTail(const QString &text);
    static QString figureConflict(const QString &primary, const QString &alternate);
    static QString promptFromText(const QString &text);

private:
    QHash<QString, QString> partials_;
    QVector<TranscriptSegment> committed_;
    QString latestItem_;
};

}  // namespace ic
