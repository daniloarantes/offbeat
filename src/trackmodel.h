#pragma once

#include "spotify.h"

#include <QAbstractListModel>
#include <QList>
#include <QString>

struct TrackItem {
    int number = 0;
    QString title;
    QString artist;
    int durationMs = 0;
    QString durationText;
    QString uri;
    QString sourceUrl;
    bool selected = true;
    // "idle", "queued", "downloading", "converting", "done", "skipped", "failed"
    QString status = QStringLiteral("idle");
    double progress = 0.0;
    QString error;
    QString outputFile;
};

class TrackModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        NumberRole = Qt::UserRole + 1,
        TitleRole,
        ArtistRole,
        DurationRole,
        SelectedRole,
        StatusRole,
        ProgressRole,
        ErrorRole,
        OutputFileRole,
    };

    explicit TrackModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setTracks(const QList<Spotify::TrackInfo> &tracks);
    void clear();

    const QList<TrackItem> &items() const { return m_items; }
    const TrackItem &at(int row) const { return m_items.at(row); }

    void setSelected(int row, bool selected);
    void toggleSelected(int row);
    void setAllSelected(bool selected);

    void setStatus(int row, const QString &status, double progress = 0.0, const QString &error = {},
                   const QString &outputFile = {});
    void setProgress(int row, double progress, const QString &status);
    void resetQueuedToIdle();

    int selectedCount() const;
    int completedCount() const;
    int failedCount() const;

signals:
    void countsChanged();

private:
    QList<TrackItem> m_items;
};
