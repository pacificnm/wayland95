#include "foldertree.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>

namespace {

bool hasSubfolders(const QString &path)
{
    QDirIterator it(path, QDir::Dirs | QDir::NoDotAndDotDot);
    return it.hasNext();
}

QString cleanDir(const QString &path)
{
    QString p = QDir::cleanPath(path);
    return p.isEmpty() ? QStringLiteral("/") : p;
}

} // namespace

FolderTreeModel::FolderTreeModel(QObject *parent)
    : QAbstractListModel(parent)
{
    reset();
}

int FolderTreeModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_nodes.size());
}

QVariant FolderTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_nodes.size())
        return {};
    const Node &n = m_nodes.at(index.row());
    switch (role) {
    case NameRole: return n.name;
    case PathRole: return n.path;
    case DepthRole: return n.depth;
    case ExpandedRole: return n.expanded;
    case HasChildrenRole: return n.hasChildren;
    case LastRole: return n.last;
    case LinesRole: return n.lines;
    case IconKindRole: return n.iconKind;
    }
    return {};
}

QHash<int, QByteArray> FolderTreeModel::roleNames() const
{
    return {
        { NameRole, "name" },
        { PathRole, "path" },
        { DepthRole, "depth" },
        { ExpandedRole, "expanded" },
        { HasChildrenRole, "hasChildren" },
        { LastRole, "last" },
        { LinesRole, "lines" },
        { IconKindRole, "iconKind" },
    };
}

QVector<FolderTreeModel::Node> FolderTreeModel::childrenOf(const QString &path, int depth) const
{
    QVector<Node> nodes;
    const QFileInfoList infos = QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : infos) {
        Node n;
        n.name = info.fileName();
        n.path = info.absoluteFilePath();
        n.depth = depth;
        n.hasChildren = hasSubfolders(n.path);
        n.iconKind = QStringLiteral("folder");
        nodes << n;
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(nodes.begin(), nodes.end(), [&](const Node &a, const Node &b) { return collator.compare(a.name, b.name) < 0; });
    return nodes;
}

void FolderTreeModel::reset()
{
    beginResetModel();
    m_nodes.clear();
    Node home;
    home.path = QDir::homePath();
    home.name = QFileInfo(home.path).fileName();
    if (home.name.isEmpty())
        home.name = home.path;
    home.iconKind = QStringLiteral("home");
    home.expanded = true;
    home.hasChildren = hasSubfolders(home.path);
    m_nodes << home;
    m_nodes << childrenOf(home.path, 1);
    if (home.path != QLatin1String("/")) {
        Node root;
        root.path = QStringLiteral("/");
        root.name = QStringLiteral("File System");
        root.iconKind = QStringLiteral("drive");
        root.hasChildren = true;
        m_nodes << root;
    }
    relink();
    endResetModel();
    emit countChanged();
}

int FolderTreeModel::reveal(const QString &requested)
{
    const QString path = cleanDir(requested);
    // the deepest root it's under: home, else "/"
    int row = -1;
    for (int i = 0; i < m_nodes.size(); ++i) {
        const Node &n = m_nodes.at(i);
        if (n.depth != 0)
            continue;
        const QString prefix = n.path.endsWith(QLatin1Char('/')) ? n.path : n.path + QLatin1Char('/');
        if (path == n.path || path.startsWith(prefix)) {
            if (row < 0 || n.path.size() > m_nodes.at(row).path.size())
                row = i;
        }
    }
    while (row >= 0) {
        if (m_nodes.at(row).path == path)
            return row;
        expand(row);
        int next = -1;
        const int end = lastDescendant(row);
        for (int i = row + 1; i <= end; ++i) {
            const Node &n = m_nodes.at(i);
            if (n.depth != m_nodes.at(row).depth + 1)
                continue;
            if (path == n.path || path.startsWith(n.path + QLatin1Char('/'))) {
                next = i;
                break;
            }
        }
        row = next;
    }
    return -1;
}

int FolderTreeModel::lastDescendant(int row) const
{
    const int depth = m_nodes.at(row).depth;
    int i = row + 1;
    while (i < m_nodes.size() && m_nodes.at(i).depth > depth)
        ++i;
    return i - 1;
}

void FolderTreeModel::expand(int row)
{
    if (row < 0 || row >= m_nodes.size() || m_nodes.at(row).expanded)
        return;
    const QVector<Node> kids = childrenOf(m_nodes.at(row).path, m_nodes.at(row).depth + 1);
    m_nodes[row].expanded = true;
    m_nodes[row].hasChildren = !kids.isEmpty();
    if (!kids.isEmpty()) {
        beginInsertRows({}, row + 1, row + int(kids.size()));
        for (int i = 0; i < kids.size(); ++i)
            m_nodes.insert(row + 1 + i, kids.at(i));
        endInsertRows();
        emit countChanged();
    }
    relink();
}

void FolderTreeModel::collapse(int row)
{
    if (row < 0 || row >= m_nodes.size() || !m_nodes.at(row).expanded)
        return;
    const int end = lastDescendant(row);
    m_nodes[row].expanded = false;
    if (end > row) {
        beginRemoveRows({}, row + 1, end);
        m_nodes.remove(row + 1, end - row);
        endRemoveRows();
        emit countChanged();
    }
    relink();
}

void FolderTreeModel::toggle(int row)
{
    if (row < 0 || row >= m_nodes.size())
        return;
    if (m_nodes.at(row).expanded)
        collapse(row);
    else
        expand(row);
}

void FolderTreeModel::relink()
{
    // last: no later sibling (going backwards, a level is "seen" until a
    // shallower row ends the family)
    QVector<bool> seen;
    for (int i = int(m_nodes.size()) - 1; i >= 0; --i) {
        const int d = m_nodes.at(i).depth;
        if (seen.size() <= d)
            seen.resize(d + 1);
        m_nodes[i].last = !seen.at(d);
        seen[d] = true;
        for (int k = d + 1; k < seen.size(); ++k)
            seen[k] = false;
    }
    // lines: at each level to the left, whether that ancestor's line goes on
    QVector<bool> lastAt;
    for (Node &n : m_nodes) {
        if (lastAt.size() <= n.depth)
            lastAt.resize(n.depth + 1);
        QVariantList lines;
        for (int c = 0; c < n.depth; ++c)
            lines << !lastAt.at(c);
        n.lines = lines;
        lastAt[n.depth] = n.last;
    }
    if (!m_nodes.isEmpty())
        emit dataChanged(index(0), index(int(m_nodes.size()) - 1));
}

QString FolderTreeModel::pathAt(int row) const
{
    return row >= 0 && row < m_nodes.size() ? m_nodes.at(row).path : QString();
}

QString FolderTreeModel::nameAt(int row) const
{
    return row >= 0 && row < m_nodes.size() ? m_nodes.at(row).name : QString();
}

int FolderTreeModel::parentRow(int row) const
{
    if (row < 0 || row >= m_nodes.size())
        return -1;
    const int depth = m_nodes.at(row).depth;
    for (int i = row - 1; i >= 0; --i)
        if (m_nodes.at(i).depth < depth)
            return i;
    return -1;
}

bool FolderTreeModel::isWritable(int row) const
{
    return row >= 0 && row < m_nodes.size() && QFileInfo(m_nodes.at(row).path).isWritable();
}

int FolderTreeModel::findNextByPrefix(const QString &prefix, int fromRow) const
{
    const int n = int(m_nodes.size());
    for (int k = 1; k <= n; ++k) {
        const int i = (fromRow + k + n) % n;
        if (m_nodes.at(i).name.startsWith(prefix, Qt::CaseInsensitive))
            return i;
    }
    return -1;
}

int FolderTreeModel::makeFolder(int row)
{
    m_error.clear();
    if (row < 0 || row >= m_nodes.size())
        return -1;
    const QString parentPath = m_nodes.at(row).path;
    QDir dir(parentPath);
    QString name = QStringLiteral("New Folder");
    for (int n = 2; dir.exists(name); ++n)
        name = QStringLiteral("New Folder (%1)").arg(n);
    if (!dir.mkdir(name)) {
        m_error = QStringLiteral("Unable to create the folder '%1' in '%2'.").arg(name, m_nodes.at(row).name);
        return -1;
    }
    // read the folder again, open, so the new one is in its place
    collapse(row);
    expand(row);
    return reveal(dir.filePath(name));
}

bool FolderTreeModel::rename(int row, const QString &requested)
{
    m_error.clear();
    if (row < 0 || row >= m_nodes.size() || m_nodes.at(row).depth == 0)
        return false;
    const QString newName = requested.trimmed();
    const Node &n = m_nodes.at(row);
    if (newName == n.name)
        return true;
    if (newName.isEmpty() || newName.contains(QLatin1Char('/')) || newName == QLatin1String(".")
        || newName == QLatin1String("..")) {
        m_error = QStringLiteral("A folder name can't be empty or contain a slash (/).");
        return false;
    }
    const QString target = QFileInfo(n.path).dir().filePath(newName);
    if (QFileInfo::exists(target)) {
        m_error = QStringLiteral("Cannot rename %1: a file or folder with the name you specified already exists.").arg(n.name);
        return false;
    }
    if (!QDir().rename(n.path, target)) {
        m_error = QStringLiteral("Cannot rename %1.").arg(n.name);
        return false;
    }
    // its folder, read again (the new name sorts into its place)
    const int parent = parentRow(row);
    collapse(parent);
    expand(parent);
    return true;
}
