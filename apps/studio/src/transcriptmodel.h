#pragma once

#include <QAbstractListModel>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The Assistant's conversation as the pane's list shows it: one row for each
// of the engine's transcript entries ({ kind, text, ... }), the entry itself
// in the `message` role. The engines (ClaudeAgent, StudioAgent) keep their
// `transcript` list as before and hand it here each time it changes
// (`sync`): what's new is added as rows, an entry that changed (the answer
// being written, a tool's result) is changed in its own row only, so the
// list's other rows stay as they are while an answer streams in. Clear and
// restore (another chat) start the list again.
class TranscriptModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("an engine's `entries`")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { MessageRole = Qt::UserRole + 1, KindRole };

    explicit TranscriptModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_rows.size()); }
    // the rows made to match `now` with the fewest changes
    void sync(const QVariantList &now);

signals:
    void countChanged();

private:
    QVariantList m_rows;
};
