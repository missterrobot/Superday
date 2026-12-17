#include "example/ResourceDownloads.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>

namespace ic {

const QList<Resource> &ResourceDownloads::catalog()
{
    static const QList<Resource> items{
        {"IB_Question_Bank_Revised.json", "Investment banking", 207, 414700,
         "57033b8acafbd16c1a668a47d5554a7146f252aa819274c605c61b8d30e72808"},
        {"PE_QBank_Revised.json", "Private equity", 100, 178993,
         "3134cf915510984d1f33f561984c83f4f418a0377fd6c0ed8f7c2669de550a72"},
        {"IB_PE_New_Questions.json", "Additional IB and PE questions", 53, 131886,
         "77d39b1530b718cce0aee365944671afa7fefd1b928a64059ee629b761e01666"},
        {"Example Questions.wav", "Example recording", 0, 19642184,
         "6e7c95c8168f216d5b3aea3307f464bd5bace7fe9f7b91686fb5eb0dae21267b"},
    };
    return items;
}

const Resource *ResourceDownloads::find(const QString &file)
{
    for (const auto &item : catalog()) {
        if (item.file == file)
            return &item;
    }
    return nullptr;
}

bool Resource::matches(const QString &path) const
{
    QFile input(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return QFileInfo(path).isFile() && input.size() == bytes && input.open(QIODevice::ReadOnly)
        && hash.addData(&input) && hash.result().toHex() == sha256;
}

ResourceDownloads::ResourceDownloads(QNetworkAccessManager &network, const QString &directory)
    : network_(network), directory_(directory)
{
}

QString ResourceDownloads::path(const Resource &resource) const
{
    return QDir(directory_).filePath(resource.file);
}

bool ResourceDownloads::cached(const Resource &resource) const
{
    // QML can ask several times per update. Avoid repeatedly hashing the entire WAV.
    const QFileInfo info(path(resource));
    if (!info.isFile() || info.size() != resource.bytes)
        return false;
    const auto modified = info.lastModified();
    if (modified.isValid() && verified_.value(resource.sha256) == modified)
        return true;
    if (!resource.matches(info.filePath()))
        return false;
    verified_.insert(resource.sha256, modified);
    return true;
}

void ResourceDownloads::fetch(const Resource &resource)
{
    if (reply_)
        return;
    current_ = resource;
    if (resource.bytes <= 0 || QFileInfo(resource.file).fileName() != resource.file
        || !QDir().mkpath(directory_)) {
        finish("Could not prepare the download folder.");
        return;
    }
    output_ = std::make_unique<QSaveFile>(path(resource));
    if (!output_->open(QIODevice::WriteOnly)) {
        finish("Could not save the download. Check disk space and permissions.");
        return;
    }
    bytes_ = 0;
    hash_.reset();
    QUrl url("https://raw.githubusercontent.com/missterrobot/Superday/"
             "3bdda05175a6a7a57d0d2767bf6ca24ea1234139/downloads/");
    url.setPath(url.path() + resource.file);
    QNetworkRequest request(url);
    request.setTransferTimeout(30000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    reply_ = network_.get(request);
    reply_->setReadBufferSize(256 * 1024);
    connect(reply_, &QNetworkReply::readyRead, this, &ResourceDownloads::readData);
    connect(reply_, &QNetworkReply::finished, this, [this] {
        if (reply_->error() != QNetworkReply::NoError
            || reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            finish("Download failed. Check your connection and try again.");
            return;
        }
        if (reply_->bytesAvailable())
            readData();
        if (!reply_)
            return;
        if (bytes_ != current_.bytes || hash_.result().toHex() != current_.sha256)
            finish("Download failed verification. Please retry.");
        else if (!output_->commit())
            finish("Could not save the download. Check disk space and permissions.");
        else {
            verified_.insert(current_.sha256, QFileInfo(path(current_)).lastModified());
            finish({});
        }
    });
    emit changed();
}

void ResourceDownloads::readData()
{
    const QByteArray data = reply_->readAll();
    if (bytes_ + data.size() > current_.bytes) {
        finish("Download exceeds the expected size. Please retry.");
        return;
    }
    if (output_->write(data) != data.size()) {
        finish("Could not write the download. Check available disk space.");
        return;
    }
    hash_.addData(data);
    bytes_ += data.size();
    emit changed();
}

void ResourceDownloads::cancel()
{
    if (reply_)
        finish("Download canceled.");
}

void ResourceDownloads::finish(const QString &error)
{
    if (reply_) {
        reply_->disconnect(this);
        if (!reply_->isFinished())
            reply_->abort();
        reply_->deleteLater();
        reply_ = nullptr;
    }
    output_.reset(); // QSaveFile discards any uncommitted data.
    emit finished(current_.file, error);
    emit changed();
}

} // namespace ic
