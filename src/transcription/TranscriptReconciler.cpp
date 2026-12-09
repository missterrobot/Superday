#include "transcription/TranscriptReconciler.h"

namespace ic {

void TranscriptReconciler::applyDelta(const QString &itemId, const QString &delta, const QString &source)
{
    Q_UNUSED(source);
    partials_[itemId] += delta;
    latestItem_ = itemId;
}

void TranscriptReconciler::applyCompleted(const QString &itemId, const QString &transcript, const QString &source)
{
    partials_.remove(itemId);
    for (auto &segment : committed_) {
        if (segment.itemId == itemId) {
            segment.text = transcript;
            segment.committed = true;
            segment.source = source;
            return;
        }
    }
    committed_.push_back(TranscriptSegment{itemId, transcript, true, source});
    latestItem_ = itemId;
}

QString TranscriptReconciler::interimText() const
{
    return partials_.value(latestItem_);
}

QVector<TranscriptSegment> TranscriptReconciler::committed() const
{
    return committed_;
}

void TranscriptReconciler::reset()
{
    partials_.clear();
    committed_.clear();
    latestItem_.clear();
}

}  // namespace ic
