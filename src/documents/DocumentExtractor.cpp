#include "documents/DocumentExtractor.h"

#include "documents/ZipArchive.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <zlib.h>

namespace ic {
namespace {

QString collapse(QString text)
{
    text.replace(QRegularExpression(QStringLiteral("[\\t\\x0b\\f\\r ]+")), QStringLiteral(" "));
    text.replace(QRegularExpression(QStringLiteral("\\n{3,}")), QStringLiteral("\n\n"));
    return text.trimmed();
}

QString decodePdfString(const QByteArray &raw)
{
    QString out;
    for (int i = 0; i < raw.size(); ++i) {
        const char c = raw.at(i);
        if (c == '\\' && i + 1 < raw.size()) {
            const char n = raw.at(++i);
            if (n == 'n')
                out += QLatin1Char('\n');
            else if (n == 'r')
                out += QLatin1Char('\r');
            else if (n == 't')
                out += QLatin1Char('\t');
            else if (n >= '0' && n <= '7') {
                int value = n - '0';
                for (int k = 0; k < 2 && i + 1 < raw.size(); ++k) {
                    const char d = raw.at(i + 1);
                    if (d < '0' || d > '7')
                        break;
                    value = (value << 3) + (d - '0');
                    ++i;
                }
                out += QChar(value);
            } else {
                out += QChar(n);
            }
        } else if (c >= 32 || c == '\n') {
            out += QChar(c);
        }
    }
    return out;
}

QByteArray pdfLiteralAt(const QByteArray &data, int open, int *close)
{
    QByteArray literal;
    int depth = 1;
    int i = open + 1;
    for (; i < data.size() && depth > 0; ++i) {
        if (data.at(i) == '\\' && i + 1 < data.size()) {
            literal.append(data.at(i));
            literal.append(data.at(i + 1));
            ++i;
            continue;
        }
        if (data.at(i) == '(')
            ++depth;
        else if (data.at(i) == ')') {
            --depth;
            if (depth == 0)
                break;
        }
        literal.append(data.at(i));
    }
    if (close)
        *close = i;
    return literal;
}

bool textShowingOperator(const QByteArray &data, int index)
{
    while (index < data.size() && (data.at(index) == ' ' || data.at(index) == '\t' || data.at(index) == '\n' || data.at(index) == '\r'))
        ++index;
    if (index + 1 < data.size() && data.at(index) == 'T' && data.at(index + 1) == 'j')
        return true;
    return index < data.size() && (data.at(index) == '\'' || data.at(index) == '"');
}

QString textFromPdfContent(const QByteArray &content)
{
    QString text;
    QString arrayText;
    bool inArray = false;
    for (int i = 0; i < content.size(); ++i) {
        if (!inArray && content.at(i) == '[') {
            inArray = true;
            arrayText.clear();
            continue;
        }
        if (inArray && content.at(i) == ']') {
            inArray = false;
            int j = i + 1;
            while (j < content.size() && (content.at(j) == ' ' || content.at(j) == '\n' || content.at(j) == '\r' || content.at(j) == '\t'))
                ++j;
            if (j + 1 < content.size() && content.at(j) == 'T' && content.at(j + 1) == 'J') {
                text += arrayText;
                text += QLatin1Char('\n');
            }
            continue;
        }
        if (content.at(i) != '(')
            continue;
        int close = i;
        const QString decoded = decodePdfString(pdfLiteralAt(content, i, &close));
        i = qMax(i, close);
        if (decoded.trimmed().isEmpty())
            continue;
        if (inArray) {
            arrayText += decoded;
            arrayText += QLatin1Char(' ');
        } else if (textShowingOperator(content, i + 1)) {
            text += decoded;
            text += QLatin1Char('\n');
        }
    }
    return collapse(text);
}

QByteArray inflatePdfStream(const QByteArray &data)
{
    QByteArray out;
    out.resize(qMax(64, data.size() * 6));
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());
    if (inflateInit(&stream) != Z_OK)
        return {};
    int rc = Z_OK;
    while (rc == Z_OK) {
        if (stream.total_out >= uLong(out.size()))
            out.resize(out.size() * 2);
        stream.next_out = reinterpret_cast<Bytef *>(out.data() + stream.total_out);
        stream.avail_out = uInt(out.size() - stream.total_out);
        rc = inflate(&stream, Z_NO_FLUSH);
    }
    inflateEnd(&stream);
    if (rc != Z_STREAM_END)
        return {};
    out.resize(int(stream.total_out));
    return out;
}

ExtractionResult extractPdf(const QByteArray &bytes)
{
    ExtractionResult result;
    result.format = QStringLiteral("pdf");
    QString text;
    int streams = 0;
    int cursor = 0;
    while (cursor < bytes.size()) {
        const int start = bytes.indexOf("stream", cursor);
        if (start < 0)
            break;
        int data = start + 6;
        if (data < bytes.size() && bytes.at(data) == '\r')
            ++data;
        if (data < bytes.size() && bytes.at(data) == '\n')
            ++data;
        const int end = bytes.indexOf("endstream", data);
        if (end < 0)
            break;
        QByteArray payload = bytes.mid(data, end - data);
        if (payload.endsWith('\n'))
            payload.chop(1);
        if (payload.endsWith('\r'))
            payload.chop(1);
        const int headerStart = qMax(0, start - 400);
        const QByteArray header = bytes.mid(headerStart, start - headerStart);
        if (header.contains("/FontFile") || header.contains("/ToUnicode") || header.contains("/CIDToGIDMap")
            || header.contains("/FontDescriptor") || header.contains("/CharSet") || header.contains("/FontName")) {
            cursor = end + 9;
            continue;
        }
        const bool flate = header.contains("/FlateDecode");
        const QByteArray decoded = flate ? inflatePdfStream(payload) : payload;
        if (!decoded.isEmpty()) {
            ++streams;
            text += textFromPdfContent(decoded);
            text += QLatin1Char('\n');
        }
        cursor = end + 9;
    }
    result.text = collapse(text);
    if (result.text.isEmpty()) {
        result.limitation = QStringLiteral(
            "No extractable text was found. The PDF may be a scan or use an unsupported encoding. "
            "Paste the resume text instead of relying on an empty profile.");
        result.ok = false;
    } else {
        result.ok = true;
        if (streams == 0)
            result.limitation = QStringLiteral("PDF text extraction was partial.");
    }
    result.facts = DocumentExtractor::factsFromText(result.text);
    return result;
}

QString docxParagraphs(const QByteArray &xml)
{
    QString text;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("t"))
            text += reader.readElementText();
        else if (reader.isEndElement() && reader.name() == QLatin1String("p"))
            text += QLatin1Char('\n');
    }
    return collapse(text);
}

ExtractionResult extractDocx(const QByteArray &bytes)
{
    ExtractionResult result;
    result.format = QStringLiteral("docx");
    QString error;
    const QByteArray xml = ZipArchive::readFile(bytes, QStringLiteral("word/document.xml"), &error);
    if (xml.isEmpty()) {
        result.limitation = error.isEmpty() ? QStringLiteral("The DOCX document has no word/document.xml.") : error;
        return result;
    }
    result.text = docxParagraphs(xml);
    if (result.text.isEmpty()) {
        result.limitation = QStringLiteral("The DOCX file did not contain readable paragraph text.");
        return result;
    }
    result.ok = true;
    result.facts = DocumentExtractor::factsFromText(result.text);
    return result;
}

QString categoryForHeading(const QString &heading)
{
    const QString h = heading.toLower();
    if (h.contains(QStringLiteral("experience")) || h.contains(QStringLiteral("employment")))
        return QStringLiteral("employment");
    if (h.contains(QStringLiteral("education")))
        return QStringLiteral("education");
    if (h.contains(QStringLiteral("skill")) || h.contains(QStringLiteral("technolog")))
        return QStringLiteral("capability");
    if (h.contains(QStringLiteral("certif")))
        return QStringLiteral("certification");
    if (h.contains(QStringLiteral("project")))
        return QStringLiteral("project");
    if (h.contains(QStringLiteral("summary")) || h.contains(QStringLiteral("profile")))
        return QStringLiteral("summary");
    if (h.contains(QStringLiteral("lead")))
        return QStringLiteral("leadership");
    return QStringLiteral("other");
}

}  // namespace

bool DocumentExtractor::isResumeProse(const QString &text)
{
    const QString value = collapse(text);
    if (value.size() < 24 || value.size() > 480)
        return false;
    int letters = 0;
    int symbols = 0;
    for (const QChar c : value) {
        if (c.isLetter())
            ++letters;
        else if (!c.isDigit() && !c.isSpace() && c != QLatin1Char('.') && c != QLatin1Char(',') && c != QLatin1Char(';')
                 && c != QLatin1Char(':') && c != QLatin1Char('\'') && c != QLatin1Char('-') && c != QLatin1Char('/')
                 && c != QLatin1Char('&') && c != QLatin1Char('(') && c != QLatin1Char(')') && c != QLatin1Char('%')
                 && c != QLatin1Char('$') && c != QLatin1Char('+'))
            ++symbols;
    }
    if (letters < value.size() * 0.55 || symbols > value.size() * 0.08)
        return false;
    const QString lower = value.toLower();
    const QStringList blocked{
        QStringLiteral("wingdings"), QStringLiteral("lucida"), QStringLiteral("opentype"),
        QStringLiteral("font file"), QStringLiteral("all rights reserved"), QStringLiteral("mit license"),
        QStringLiteral("without warranty"), QStringLiteral("copyright"), QStringLiteral("glyph"),
        QStringLiteral("times new roman"), QStringLiteral("layout logic"), QStringLiteral("endstream"),
        QStringLiteral("charset"),
    };
    for (const auto &marker : blocked) {
        if (lower.contains(marker))
            return false;
    }
    return true;
}

QVector<FactRecord> DocumentExtractor::factsFromText(const QString &text)
{
    QVector<FactRecord> facts;
    if (text.trimmed().isEmpty())
        return facts;
    const QStringList lines = text.split(QLatin1Char('\n'));
    QString category = QStringLiteral("summary");
    QString buffer;
    auto flush = [&]() {
        const QString content = collapse(buffer);
        buffer.clear();
        if (!DocumentExtractor::isResumeProse(content))
            return;
        FactRecord fact;
        fact.category = category;
        fact.content = content;
        fact.sourcePassage = content.left(240);
        fact.confidence = 0.7;
        fact.verificationStatus = QStringLiteral("unconfirmed");
        facts.push_back(fact);
    };
    const QRegularExpression heading(QStringLiteral("^[A-Z][A-Za-z /&-]{2,40}$"));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) {
            flush();
            continue;
        }
        if (heading.match(line).hasMatch() && line.size() < 48 && !line.contains(QLatin1Char(','))) {
            flush();
            category = categoryForHeading(line);
            continue;
        }
        const bool bullet = line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))
                            || line.startsWith(QStringLiteral("•"));
        if (bullet) {
            flush();
            buffer = line.mid(line.startsWith(QStringLiteral("•")) ? 1 : 2).trimmed();
            flush();
            continue;
        }
        if (!buffer.isEmpty())
            buffer += QLatin1Char(' ');
        buffer += line;
    }
    flush();
    return facts;
}

ExtractionResult DocumentExtractor::extractBytes(const QString &filename, const QByteArray &bytes)
{
    const QString ext = QFileInfo(filename).suffix().toLower();
    if (ext == QStringLiteral("txt") || ext == QStringLiteral("md") || ext == QStringLiteral("markdown")) {
        ExtractionResult result;
        result.format = ext == QStringLiteral("txt") ? QStringLiteral("txt") : QStringLiteral("markdown");
        result.text = collapse(QString::fromUtf8(bytes));
        result.ok = !result.text.isEmpty();
        if (!result.ok)
            result.limitation = QStringLiteral("The text file is empty.");
        result.facts = factsFromText(result.text);
        return result;
    }
    if (ext == QStringLiteral("docx"))
        return extractDocx(bytes);
    if (ext == QStringLiteral("pdf"))
        return extractPdf(bytes);
    ExtractionResult result;
    result.limitation = QStringLiteral("Unsupported document format. Import PDF, DOCX, TXT, or Markdown.");
    return result;
}

ExtractionResult DocumentExtractor::extractFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        ExtractionResult result;
        result.limitation = QStringLiteral("Could not open the file.");
        return result;
    }
    return extractBytes(QFileInfo(path).fileName(), file.readAll());
}

}  // namespace ic
