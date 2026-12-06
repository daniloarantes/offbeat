#pragma once

#include "folderpicker.h"

#include <QDBusServiceWatcher>
#include <QVariantMap>

// Native directory chooser over xdg-desktop-portal (org.freedesktop.portal.FileChooser).
// Watches the portal service name so a disappearing or replaced portal cancels
// the pending dialog cleanly rather than hanging. Pattern adapted from Omacut.
class PortalFolderPicker : public FolderPicker {
    Q_OBJECT

public:
    explicit PortalFolderPicker(QObject *parent = nullptr);
    ~PortalFolderPicker() override = default;

    void pickFolder(const QString &title, const QString &currentFolder) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);
    void onPortalOwnerChanged(const QString &service, const QString &oldOwner, const QString &newOwner);

private:
    void clearPending();

    QDBusServiceWatcher m_watcher;
    QString m_pendingHandle;
};
