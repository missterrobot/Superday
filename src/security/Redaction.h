#pragma once

#include <QString>

namespace ic {

class Redaction {
public:
    static QString scrub(const QString &text);
    static QString promptCorpus(const QString &text);
};

}  // namespace ic
