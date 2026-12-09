#pragma once

#include "persistence/Database.h"

namespace ic {

struct ExampleLoad {
    bool ok = false;
    bool created = false;
    qint64 profileId = 0;
    qint64 resumeId = 0;
    qint64 jobId = 0;
    qint64 preparationId = 0;
    QString message;
};

QVector<QuestionRecord> exampleQuestions();
ExampleLoad loadExampleInterview(Database &database, const QString &storageDirectory);

}  // namespace ic
