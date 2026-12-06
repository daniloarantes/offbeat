#pragma once

#include <QObject>
#include <QString>

// Abstract folder picker so Backend uses the desktop portal in production and
// tests can inject a fake without touching D-Bus.
class FolderPicker : public QObject {
    Q_OBJECT

public:
    explicit FolderPicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FolderPicker() override = default;

    virtual void pickFolder(const QString &title, const QString &currentFolder) = 0;

signals:
    void picked(const QString &path);
    void cancelled();
    void failed(const QString &reason);
};
