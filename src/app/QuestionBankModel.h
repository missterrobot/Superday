#pragma once

#include "persistence/Database.h"
#include <QAbstractListModel>

namespace ic {

// The list requests only titles and badges. The editor fetches one answer by ID.
class QuestionBankModel final : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { QuestionId = Qt::UserRole + 1, Title, Topic, Approved };
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void replace(const QVector<QuestionRecord> &questions);
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE QVariantMap entry(qint64 questionId) const;

private:
    void filter();
    struct Row {
        qint64 id, answerId;
        QString title, topic, spoken, detailed;
        bool approved;
        bool operator==(const Row &) const = default;
    };
    QVector<Row> rows_;
    QVector<int> matches_;
    QString query_;
};

} // namespace ic
