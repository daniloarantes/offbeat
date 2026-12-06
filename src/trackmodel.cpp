#include "trackmodel.h"

TrackModel::TrackModel(QObject *parent) : QAbstractListModel(parent) {}

int TrackModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant TrackModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return {};

    const TrackItem &item = m_items.at(index.row());
    switch (role) {
    case NumberRole:
        return item.number;
    case TitleRole:
        return item.title;
    case ArtistRole:
        return item.artist;
    case DurationRole:
        return item.durationText;
    case SelectedRole:
        return item.selected;
    case StatusRole:
        return item.status;
    case ProgressRole:
        return item.progress;
    case ErrorRole:
        return item.error;
    case OutputFileRole:
        return item.outputFile;
    default:
        return {};
    }
}

QHash<int, QByteArray> TrackModel::roleNames() const {
    return {
        {NumberRole, "number"},
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {DurationRole, "duration"},
        {SelectedRole, "selected"},
        {StatusRole, "status"},
        {ProgressRole, "progress"},
        {ErrorRole, "error"},
        {OutputFileRole, "outputFile"},
    };
}

void TrackModel::setTracks(const QList<Spotify::TrackInfo> &tracks) {
    beginResetModel();
    m_items.clear();
    m_items.reserve(tracks.size());
    int number = 1;
    for (const Spotify::TrackInfo &info : tracks) {
        TrackItem item;
        item.number = number++;
        item.title = info.title;
        item.artist = info.artist;
        item.durationMs = info.durationMs;
        item.durationText = Spotify::formatDuration(info.durationMs);
        item.uri = info.uri;
        item.sourceUrl = info.sourceUrl;
        item.selected = true;
        item.status = QStringLiteral("idle");
        m_items.append(item);
    }
    endResetModel();
    emit countsChanged();
}

void TrackModel::clear() {
    if (m_items.isEmpty())
        return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countsChanged();
}

void TrackModel::setSelected(int row, bool selected) {
    if (row < 0 || row >= m_items.size() || m_items[row].selected == selected)
        return;
    m_items[row].selected = selected;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {SelectedRole});
    emit countsChanged();
}

void TrackModel::toggleSelected(int row) {
    if (row < 0 || row >= m_items.size())
        return;
    setSelected(row, !m_items[row].selected);
}

void TrackModel::setAllSelected(bool selected) {
    bool changed = false;
    for (TrackItem &item : m_items) {
        if (item.selected != selected) {
            item.selected = selected;
            changed = true;
        }
    }
    if (changed) {
        emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1), {SelectedRole});
        emit countsChanged();
    }
}

void TrackModel::setStatus(int row, const QString &status, double progress, const QString &error,
                           const QString &outputFile) {
    if (row < 0 || row >= m_items.size())
        return;
    TrackItem &item = m_items[row];
    item.status = status;
    item.progress = progress;
    item.error = error;
    if (!outputFile.isEmpty())
        item.outputFile = outputFile;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {StatusRole, ProgressRole, ErrorRole, OutputFileRole});
    emit countsChanged();
}

void TrackModel::setProgress(int row, double progress, const QString &status) {
    if (row < 0 || row >= m_items.size())
        return;
    TrackItem &item = m_items[row];
    item.progress = progress;
    if (!status.isEmpty())
        item.status = status;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {StatusRole, ProgressRole});
}

void TrackModel::resetQueuedToIdle() {
    bool changed = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].status == QStringLiteral("queued") || m_items[i].status == QStringLiteral("downloading")
            || m_items[i].status == QStringLiteral("converting")) {
            m_items[i].status = QStringLiteral("idle");
            m_items[i].progress = 0.0;
            changed = true;
        }
    }
    if (changed) {
        emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1), {StatusRole, ProgressRole});
        emit countsChanged();
    }
}

int TrackModel::selectedCount() const {
    int count = 0;
    for (const TrackItem &item : m_items)
        if (item.selected)
            ++count;
    return count;
}

int TrackModel::completedCount() const {
    int count = 0;
    for (const TrackItem &item : m_items)
        if (item.status == QStringLiteral("done") || item.status == QStringLiteral("skipped"))
            ++count;
    return count;
}

int TrackModel::failedCount() const {
    int count = 0;
    for (const TrackItem &item : m_items)
        if (item.status == QStringLiteral("failed"))
            ++count;
    return count;
}
