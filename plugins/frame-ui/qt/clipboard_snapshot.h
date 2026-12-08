#pragma once
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// Explicit, read-only snapshot for context contributors. No background
// clipboard reads, file reads, or network activity in the host.
class ClipboardSnapshot final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap read() const {
        constexpr qsizetype maxUnits = 256 * 1024;
        const auto *clipboard = QGuiApplication::clipboard();
        const auto *data = clipboard ? clipboard->mimeData() : nullptr;
        if (!data) return {};
        const auto urls = data->hasUrls() ? data->urls() : QList<QUrl>{};
        const auto text = data->hasText() ? data->text() : QString{};
        return {{QStringLiteral("text"), text.size() <= maxUnits ? text : QString{}},
                {QStringLiteral("url"), urls.size() == 1 ? urls.front() : QUrl{}},
                {QStringLiteral("hasUrls"), !urls.isEmpty()}};
    }
};
