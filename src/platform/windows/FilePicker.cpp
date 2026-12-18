#include "platform/common/FilePicker.h"

#include <QDir>
#include <QGuiApplication>
#include <QScopeGuard>
#include <QWindow>

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <vector>

namespace ic {
namespace {

HRESULT pickFolder(HWND owner, const FilePickerOptions &options, QString &selection)
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr))
        return hr;
    const auto uninitialize = qScopeGuard([] { CoUninitialize(); });
    IFileOpenDialog *dialog = nullptr;
    hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr))
        return hr;
    const auto releaseDialog = qScopeGuard([dialog] { dialog->Release(); });
    FILEOPENDIALOGOPTIONS flags{};
    hr = dialog->GetOptions(&flags);
    if (FAILED(hr))
        return hr;
    hr = dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    if (FAILED(hr))
        return hr;
    dialog->SetTitle(reinterpret_cast<LPCWSTR>(options.title.utf16()));
    const auto initial = QDir::toNativeSeparators(options.directory);
    IShellItem *folder = nullptr;
    if (!initial.isEmpty() && SUCCEEDED(SHCreateItemFromParsingName(reinterpret_cast<LPCWSTR>(initial.utf16()),
                                                                     nullptr, IID_PPV_ARGS(&folder)))) {
        dialog->SetFolder(folder);
        folder->Release();
    }
    hr = dialog->Show(owner);
    if (FAILED(hr))
        return hr;
    IShellItem *item = nullptr;
    hr = dialog->GetResult(&item);
    if (FAILED(hr))
        return hr;
    PWSTR path = nullptr;
    hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
    item->Release();
    if (SUCCEEDED(hr)) {
        selection = QString::fromWCharArray(path);
        CoTaskMemFree(path);
    }
    return hr;
}
} // namespace

void pickLocalFiles(QObject *, const FilePickerOptions &options, FilePickerResult done)
{
    const auto *window = QGuiApplication::focusWindow();
    const HWND owner = window ? reinterpret_cast<HWND>(window->winId()) : nullptr;
    if (options.selectFolder) {
        QString path;
        const auto hr = pickFolder(owner, options, path);
        if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
            done({}, {});
        else if (FAILED(hr) || path.isEmpty())
            done({}, QStringLiteral("The Windows folder picker failed (%1).").arg(hr));
        else
            done({QUrl::fromLocalFile(path)}, {});
        return;
    }
    const auto patterns = options.patterns.join(QLatin1Char(';'));
    const auto filters = options.fileType + QStringLiteral(" (") + patterns + QLatin1Char(')')
        + QChar::Null + patterns + QChar::Null + QStringLiteral("All files (*)") + QChar::Null
        + QLatin1Char('*') + QChar::Null;
    const QString directory = QDir::toNativeSeparators(options.directory);
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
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
