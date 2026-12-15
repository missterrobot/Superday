#include "platform/common/FilePicker.h"

#include <QDir>
#include <QGuiApplication>
#include <QWindow>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <vector>

namespace ic {

void pickLocalFiles(QObject *, const FilePickerOptions &options, FilePickerResult done)
{
    const auto patterns = options.patterns.join(QLatin1Char(';'));
    const auto filters = options.fileType + QStringLiteral(" (") + patterns + QLatin1Char(')')
        + QChar::Null + patterns + QChar::Null + QStringLiteral("All files (*)") + QChar::Null
        + QLatin1Char('*') + QChar::Null;
    const QString directory = QDir::toNativeSeparators(options.directory);
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    if (auto *window = QGuiApplication::focusWindow())
        dialog.hwndOwner = reinterpret_cast<HWND>(window->winId());
    dialog.lpstrTitle = reinterpret_cast<LPCWSTR>(options.title.utf16());
    dialog.lpstrInitialDir = reinterpret_cast<LPCWSTR>(directory.utf16());
    dialog.lpstrFilter = reinterpret_cast<LPCWSTR>(filters.utf16());
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.Flags = OFN_EXPLORER | (options.save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST) | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (options.multiple)
        dialog.Flags |= OFN_ALLOWMULTISELECT;
    if (!(options.save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) {
        const auto error = CommDlgExtendedError();
        done({}, error ? QStringLiteral("The Windows file picker failed (%1).").arg(error) : QString());
        return;
    }

    // Explorer returns either one absolute path or a directory followed by file names.
    const QString first = QString::fromWCharArray(buffer.data());
    QList<QUrl> files;
    if (options.multiple) {
        const QDir folder(first);
        auto *next = buffer.data() + first.size() + 1;
        while (*next) {
            const auto name = QString::fromWCharArray(next);
            files.append(QUrl::fromLocalFile(folder.filePath(name)));
            next += name.size() + 1;
        }
    }
    if (files.isEmpty())
        files.append(QUrl::fromLocalFile(first));
    done(files, {});
}

} // namespace ic
