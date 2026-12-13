#pragma once
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <utility>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

// Read only when the user explicitly opens context actions. A clipboard URI
// is not opened until a paste action is chosen.
class ClipboardSnapshot final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    struct ImageSnapshot { QImage image; quint64 generation=0; };
    static ImageSnapshot &imageSnapshot() {
        static thread_local ImageSnapshot snapshot;
        return snapshot;
    }
#ifdef Q_OS_ANDROID
    static QUrl androidImageUri() {
        const QJniObject context = QNativeInterface::QAndroidApplication::context();
        if (!context.isValid()) return {};
        const auto manager = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
            QJniObject::fromString(QStringLiteral("clipboard")).object<jstring>());
        if (!manager.isValid()) return {};
        const auto isImage = [](const QJniObject &description) {
            return description.isValid() && description.callMethod<jboolean>("hasMimeType", "(Ljava/lang/String;)Z",
                QJniObject::fromString(QStringLiteral("image/*")).object<jstring>());
        };
        // Qt 6.10 only exposes Android URLs advertised as text/uri-list.
        if (!isImage(manager.callObjectMethod("getPrimaryClipDescription", "()Landroid/content/ClipDescription;"))) return {};
        const auto clip = manager.callObjectMethod("getPrimaryClip", "()Landroid/content/ClipData;");
        if (!clip.isValid() || clip.callMethod<jint>("getItemCount", "()I") != 1 ||
            !isImage(clip.callObjectMethod("getDescription", "()Landroid/content/ClipDescription;"))) return {};
        const auto item = clip.callObjectMethod("getItemAt", "(I)Landroid/content/ClipData$Item;", jint(0));
        if (!item.isValid()) return {};
        const auto uri = item.callObjectMethod("getUri", "()Landroid/net/Uri;");
        if (!uri.isValid()) return {};
        const auto encoded = uri.callObjectMethod("toString", "()Ljava/lang/String;").toString();
        if (encoded.size() > 8192) return {};
        const QUrl url(encoded, QUrl::StrictMode);
        return url.isValid() && url.scheme() == QStringLiteral("content") &&
            !url.authority().isEmpty() ? url : QUrl{};
    }
#endif
public:
    using QObject::QObject;
    static QImage takeImage(const QString &key) {
        auto &snapshot=imageSnapshot();
        if (key.isEmpty() || key!=QString::number(snapshot.generation)) return {};
        return std::exchange(snapshot.image,{});
    }
    Q_INVOKABLE void clearImage() const { imageSnapshot().image={}; }
    Q_INVOKABLE QVariantMap read() const {
        constexpr qsizetype maxUnits = 256 * 1024;
        const auto *clipboard = QGuiApplication::clipboard();
        const auto *data = clipboard ? clipboard->mimeData() : nullptr;
        const auto urls = data && data->hasUrls() ? data->urls() : QList<QUrl>{};
        const auto text = data && data->hasText() ? data->text() : QString{};
        constexpr qsizetype maxImageBytes = 64 * 1024 * 1024;
        const auto image = data && data->hasImage() ? clipboard->image() : QImage{};
        const bool hasImage = !image.isNull() && image.sizeInBytes() <= maxImageBytes;
        auto &snapshot=imageSnapshot();
        ++snapshot.generation;
        // Context rows cross C++ and QML model boundaries. Keep pixels on
        // the GUI thread; only the token crosses those boundaries.
        snapshot.image=hasImage ? image : QImage{};
        QUrl imageUri;
#ifdef Q_OS_ANDROID
        if (!hasImage) imageUri = androidImageUri();
#endif
        return {{QStringLiteral("text"), text.size() <= maxUnits ? text : QString{}},
                {QStringLiteral("url"), urls.size() == 1 ? urls.front() : QUrl{}},
                {QStringLiteral("hasUrls"), !urls.isEmpty()},
                {QStringLiteral("hasImage"), hasImage || !imageUri.isEmpty()},
                {QStringLiteral("imageKey"), hasImage ? QString::number(snapshot.generation) : QString{}},
                {QStringLiteral("imageUri"), imageUri}};
    }
};
