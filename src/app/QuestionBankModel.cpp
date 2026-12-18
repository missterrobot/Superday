#include "app/QuestionBankModel.h"
#include <algorithm>

namespace ic {

int QuestionBankModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(matches_.size());
}

QHash<int, QByteArray> QuestionBankModel::roleNames() const
{
    return {{QuestionId, "questionId"}, {Title, "questionText"}, {Topic, "topic"}, {Approved, "approved"}};
}

QVariant QuestionBankModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.column() || index.row() >= matches_.size())
        return {};
    const auto &row = rows_.at(matches_.at(index.row()));
    switch (role) {
    case QuestionId: return row.id;
    case Title: return row.title;
    case Topic: return row.topic;
    case Approved: return row.approved;
    default: return {};
    }
}

void QuestionBankModel::replace(const QVector<QuestionRecord> &questions)
{
    QVector<Row> rows;
    for (const auto &q : questions) {
        if (q.tier == QStringLiteral("library"))
            rows.append({q.id, q.answerId, q.canonical, q.category, q.spoken, q.detailed, q.approved});
    }
    if (rows == rows_)
        return;
    beginResetModel();
    rows_ = std::move(rows);
    filter();
    endResetModel();
}

void QuestionBankModel::search(const QString &text)
{
    const auto query = text.trimmed();
    if (query == query_)
        return;
    beginResetModel();
    query_ = query;
    filter();
    endResetModel();
}

void QuestionBankModel::filter()
{
    // Database rows are in question ID order. Preserve it within each group.
    matches_.clear();
    matches_.reserve(rows_.size());
    for (bool approved : {true, false}) {
        for (int i = 0; i < rows_.size(); ++i) {
            const auto &row = rows_.at(i);
            if (row.approved == approved && (query_.isEmpty() || row.title.contains(query_, Qt::CaseInsensitive)
                || row.topic.contains(query_, Qt::CaseInsensitive) || row.spoken.contains(query_, Qt::CaseInsensitive)))
                matches_.append(i);
        }
    }
}

QVariantMap QuestionBankModel::entry(qint64 questionId) const
{
    const auto it = std::find_if(rows_.cbegin(), rows_.cend(), [questionId](const Row &r) { return r.id == questionId; });
    if (it == rows_.cend())
        return {};
    return {{"id", it->id}, {"answerId", it->answerId}, {"canonical", it->title}, {"category", it->topic},
            {"spoken", it->spoken}, {"detailed", it->detailed}, {"approved", it->approved}};
}

} // namespace ic
