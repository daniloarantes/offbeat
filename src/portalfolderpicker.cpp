#include "portalfolderpicker.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QUrl>
#include <QUuid>

namespace {

constexpr auto kPortalService = "org.freedesktop.portal.Desktop";
constexpr auto kPortalPath = "/org/freedesktop/portal/desktop";
constexpr auto kFileChooserInterface = "org.freedesktop.portal.FileChooser";
constexpr auto kRequestInterface = "org.freedesktop.portal.Request";

} // namespace

PortalFolderPicker::PortalFolderPicker(QObject *parent)
    : FolderPicker(parent),
      m_watcher(kPortalService, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this) {
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &PortalFolderPicker::onPortalOwnerChanged);
}

void PortalFolderPicker::pickFolder(const QString &title, const QString &currentFolder) {
    if (!m_pendingHandle.isEmpty())
        return;

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(QStringLiteral("portal_unavailable"));
        return;
    }

    const QString token = QStringLiteral("offbeat_") + QUuid::createUuid().toString(QUuid::Id128);
    QString sender = bus.baseService();
    sender.remove(0, 1);
    sender.replace('.', '_');
    m_pendingHandle = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    bus.connect(kPortalService, m_pendingHandle, kRequestInterface, QStringLiteral("Response"), this,
                SLOT(onPortalResponse(uint, QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("directory"), true);
    options.insert(QStringLiteral("modal"), true);
    if (!currentFolder.isEmpty() && QDir(currentFolder).exists()) {
        QByteArray folderBytes = QFile::encodeName(QDir(currentFolder).absolutePath());
        folderBytes.append('\0');
        options.insert(QStringLiteral("current_folder"), folderBytes);
    }

    QDBusMessage call =
        QDBusMessage::createMethodCall(kPortalService, kPortalPath, kFileChooserInterface, QStringLiteral("OpenFile"));
    call << QString() << title << options;

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            clearPending();
            emit failed(QStringLiteral("portal_unavailable"));
            return;
        }
        const QString returnedPath = reply.value().path();
        if (!returnedPath.isEmpty() && returnedPath != m_pendingHandle) {
            auto bus = QDBusConnection::sessionBus();
            bus.disconnect(kPortalService, m_pendingHandle, kRequestInterface, QStringLiteral("Response"), this,
                           SLOT(onPortalResponse(uint, QVariantMap)));
            m_pendingHandle = returnedPath;
            bus.connect(kPortalService, m_pendingHandle, kRequestInterface, QStringLiteral("Response"), this,
                        SLOT(onPortalResponse(uint, QVariantMap)));
        }
    });
}

void PortalFolderPicker::onPortalResponse(uint response, const QVariantMap &results) {
    clearPending();
    if (response != 0) {
        emit cancelled();
        return;
    }
    const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
    if (uris.isEmpty()) {
        emit cancelled();
        return;
    }
    const QUrl url(uris.constFirst());
    const QString local = url.isLocalFile() ? url.toLocalFile() : uris.constFirst();
    if (local.isEmpty()) {
        emit cancelled();
        return;
    }
    emit picked(local);
}

void PortalFolderPicker::onPortalOwnerChanged(const QString &, const QString &, const QString &) {
    if (!m_pendingHandle.isEmpty()) {
        clearPending();
        emit cancelled();
    }
}

void PortalFolderPicker::clearPending() {
    if (m_pendingHandle.isEmpty())
        return;
    QDBusConnection::sessionBus().disconnect(kPortalService, m_pendingHandle, kRequestInterface,
                                             QStringLiteral("Response"), this,
                                             SLOT(onPortalResponse(uint, QVariantMap)));
    m_pendingHandle.clear();
}
