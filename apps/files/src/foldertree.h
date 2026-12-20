#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <QtQmlIntegration/qqmlintegration.h>

// The folders of the Browse for Folder box (Move To Folder... and Copy To
// Folder...), as a tree flattened into a list for a ListView: each row is
// a folder with its depth, whether it's open, whether it has folders in
// it, and which of the dotted lines on its left go on down (`lines`: one
// bool a level, true where a folder further up has another after it).
// Two roots: the home folder (open) and the File System ("/"). Folders are
// read when they're opened, hidden ones left out.
class FolderTreeModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        DepthRole,
        ExpandedRole,
        HasChildrenRole,
        LastRole,
        LinesRole,
        IconKindRole,
    };
    Q_ENUM(Roles)

    explicit FolderTreeModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_nodes.size()); }

    // back to the two roots, home open
    Q_INVOKABLE void reset();
    // open the folders down to `path` (under home or /); its row, or -1
    Q_INVOKABLE int reveal(const QString &path);
    Q_INVOKABLE void expand(int row);
    Q_INVOKABLE void collapse(int row);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE int parentRow(int row) const;
    Q_INVOKABLE bool isWritable(int row) const;
    // the next row after `fromRow` whose name starts with `prefix` (any case), or -1
    Q_INVOKABLE int findNextByPrefix(const QString &prefix, int fromRow) const;
    // Make New Folder: "New Folder" (or "New Folder (2)"...) in the row's
    // folder, which opens; the new row, or -1 (errorString says why)
    Q_INVOKABLE int makeFolder(int row);
    // rename the row's folder; false (errorString says why) if it can't
    Q_INVOKABLE bool rename(int row, const QString &newName);
    Q_INVOKABLE QString errorString() const { return m_error; }

signals:
    void countChanged();

private:
    struct Node {
        QString name;
        QString path;
        int depth = 0;
        bool expanded = false;
        bool hasChildren = false;
        bool last = false;
        QString iconKind;
        QVariantList lines;
    };
    QVector<Node> childrenOf(const QString &path, int depth) const;
    int lastDescendant(int row) const; // the last row inside row's subtree
    void relink(); // `last` and `lines` after rows came or went

    QVector<Node> m_nodes;
    QString m_error;
};
