#include "transcriptmodel.h"

TranscriptModel::TranscriptModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TranscriptModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant TranscriptModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    switch (role) {
    case MessageRole:
        return m_rows.at(index.row());
    case KindRole:
        return m_rows.at(index.row()).toMap().value(QStringLiteral("kind"));
    default:
        return {};
    }
}

QHash<int, QByteArray> TranscriptModel::roleNames() const
{
    return { { MessageRole, "message" }, { KindRole, "kind" } };
}

void TranscriptModel::sync(const QVariantList &now)
{
    const int old = int(m_rows.size());
    const int n = int(now.size());
    const int was = old;

    // another conversation (cleared, or a kept one opened): from the start
    if (old == 0 || n == 0 || m_rows.at(0) != now.at(0)) {
        if (old == 0 && n == 0)
            return;
        beginResetModel();
        m_rows = now;
        endResetModel();
        if (int(m_rows.size()) != was)
            emit countChanged();
        return;
    }

    // one entry taken out (an answer that came to nothing)
    if (n == old - 1) {
        int k = 0;
        while (k < n && m_rows.at(k) == now.at(k))
            ++k;
        bool rest = true;
        for (int i = k; i < n && rest; ++i)
            rest = m_rows.at(i + 1) == now.at(i);
        if (rest) {
            beginRemoveRows({}, k, k);
            m_rows.removeAt(k);
            endRemoveRows();
            emit countChanged();
            return;
        }
    }

    // entries changed in place: only their rows
    const int common = qMin(old, n);
    for (int i = 0; i < common; ++i) {
        if (m_rows.at(i) != now.at(i)) {
            m_rows[i] = now.at(i);
            const QModelIndex at = index(i);
            emit dataChanged(at, at, { MessageRole, KindRole });
        }
    }
    // and new ones on the end (or fewer)
    if (n > old) {
        beginInsertRows({}, old, n - 1);
        for (int i = old; i < n; ++i)
            m_rows.append(now.at(i));
        endInsertRows();
    } else if (n < old) {
        beginRemoveRows({}, n, old - 1);
        m_rows.resize(n);
        endRemoveRows();
    }
    if (n != was)
        emit countChanged();
}
