#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "fileoperation.h"

// The contents of one folder, as a flat list model for the icon and details
// views, plus everything the window does to it: navigation (with history),
// selection, sorting, clipboard, background copy/move, rename, new folder
// and the Recycle Bin (the freedesktop.org trash).
//
// Besides real directories, `path` can be one of two virtual locations:
//   "computer:"  My Computer - home folder, the computer's disks, and the
//                drives plugged in (Drives: UDisks2), opened or not
//   "trash:"     the Recycle Bin (~/.local/share/Trash/files)
//   "network:"   Network Folders: the folders on other computers that are
//                mapped (NetworkFolders), connected or not
class DirectoryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString displayPath READ displayPath NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY pathChanged)
    Q_PROPERTY(bool isComputer READ isComputer NOTIFY pathChanged)
    Q_PROPERTY(bool isTrash READ isTrash NOTIFY pathChanged)
    Q_PROPERTY(bool isNetwork READ isNetwork NOTIFY pathChanged)
    // My Computer or Network Folders: places, not files
    Q_PROPERTY(bool isPlaces READ isPlaces NOTIFY pathChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY pathChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY historyChanged)
    Q_PROPERTY(bool writable READ writable NOTIFY pathChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY selectionChanged)
    Q_PROPERTY(QString sizeStatusText READ sizeStatusText NOTIFY selectionChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(int sortColumn READ sortColumn WRITE setSortColumn NOTIFY sortChanged)
    Q_PROPERTY(bool sortAscending READ sortAscending WRITE setSortAscending NOTIFY sortChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // the copy, move or delete running (its progress box shows it)
    Q_PROPERTY(FileOperation *operation READ operation CONSTANT)
    // set false while the user is renaming, so a folder-watcher refresh
    // doesn't rebuild the delegate under the edit box
    Q_PROPERTY(bool autoRefresh READ autoRefresh WRITE setAutoRefresh NOTIFY autoRefreshChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        IsDirRole,
        SizeTextRole,
        TypeTextRole,
        ModifiedTextRole,
        IconKindRole,
        HiddenRole,
        SymlinkRole,
        SelectedRole,
    };
    Q_ENUM(Roles)

    enum SortColumn { SortName, SortSize, SortType, SortModified };
    Q_ENUM(SortColumn)

    enum SelectMode { Replace, Toggle, Extend };
    Q_ENUM(SelectMode)

    explicit DirectoryModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &path); // navigates, recording history
    QString displayPath() const;
    QString title() const;
    bool isComputer() const { return m_path == QLatin1String("computer:"); }
    bool isTrash() const { return m_path == QLatin1String("trash:"); }
    bool isNetwork() const { return m_path == QLatin1String("network:"); }
    bool isPlaces() const { return isComputer() || isNetwork(); }
    bool canGoUp() const;
    bool canGoBack() const { return !m_back.isEmpty(); }
    bool canGoForward() const { return !m_forward.isEmpty(); }
    bool writable() const;
    int count() const { return int(m_entries.size()); }
    int selectionCount() const;
    QString statusText() const;
    QString sizeStatusText() const;
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);
    int sortColumn() const { return m_sortColumn; }
    void setSortColumn(int column);
    bool sortAscending() const { return m_sortAscending; }
    void setSortAscending(bool ascending);
    bool canPaste() const { return m_canPaste; }
    bool busy() const { return m_busy; }
    FileOperation *operation() { return &m_operation; }
    bool autoRefresh() const { return m_autoRefresh; }
    void setAutoRefresh(bool on);

    // navigation
    Q_INVOKABLE void openRow(int row);
    Q_INVOKABLE void openSelected();
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void goHome();
    Q_INVOKABLE void refresh();

    // selection
    Q_INVOKABLE void select(int row, int mode);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(int row) const;
    Q_INVOKABLE int firstSelectedRow() const;
    Q_INVOKABLE int findNextByPrefix(const QString &prefix, int fromRow) const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE int rowOfName(const QString &name) const;
    Q_INVOKABLE QStringList selectedNames() const;

    // file operations (failures are reported through `error`)
    Q_INVOKABLE void copySelected();
    Q_INVOKABLE void cutSelected();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void trashSelected();
    Q_INVOKABLE void deleteSelectedPermanently();
    Q_INVOKABLE void restoreSelected(); // Recycle Bin only
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE bool renameRow(int row, const QString &newName);
    Q_INVOKABLE int newFolder(); // returns the new row, or -1
    Q_INVOKABLE void openTerminalHere();

    // drag and drop, and Move To / Copy To Folder: the selection as a
    // drag's text/uri-list ("" when it can't be dragged: My Computer,
    // Network Folders, the Recycle Bin)
    Q_INVOKABLE QString selectedUriList() const;
    // the folder a drop on `row` goes into: a folder (not one being
    // dragged) that can be written to, else ""
    Q_INVOKABLE QString dropFolderAt(int row) const;
    // the folder shown, for a drop on the empty space ("" if it can't take one)
    Q_INVOKABLE QString dropFolderHere() const;
    // whether dropping these into destDir does anything: not a folder into
    // itself or one of its own, and a move not just to where they are
    Q_INVOKABLE bool canDrop(const QList<QUrl> &urls, const QString &destDir, bool copy) const;
    // moves (or copies) them there, as a paste does (one at a time, the
    // progress box, "Copy of" names); false if nothing was started. A
    // folder into itself or one of its own is refused with an error box.
    Q_INVOKABLE bool dropUrls(const QList<QUrl> &urls, const QString &destDir, bool copy);
    // Move To Folder... / Copy To Folder...: the selection into destDir
    Q_INVOKABLE bool transferSelectedTo(const QString &destDir, bool copy);
    // Ctrl held now (a drop with Ctrl copies, as in Win95)
    Q_INVOKABLE bool controlHeld() const;

    // archives (Archive Manager, win95archive): "" if it isn't installed
    Q_INVOKABLE bool hasArchiver() const;
    // every selected item is an archive Archive Manager can open
    Q_INVOKABLE bool selectionIsArchives() const;
    // "photos" for photos.tar.gz (Extract to photos\), "" with several selected
    Q_INVOKABLE QString archiveFolderName() const;
    // what Add to ... names its zip: the item's name (several: this folder's)
    Q_INVOKABLE QString newArchiveName() const;
    Q_INVOKABLE void extractSelected(bool toSubfolders);
    Q_INVOKABLE void openSelectedInArchiver();
    // ask: the Add box (archive, format, password); else straight to newArchiveName()
    Q_INVOKABLE void addSelectedToArchive(bool ask);
    Q_INVOKABLE QString propertiesText() const;

    // Open With: the programs for a file's type (FileTypes::openWithChoices),
    // and opening it with one, made the type's default if `always`; "" or
    // what went wrong
    Q_INVOKABLE QVariantList openWithChoices(const QString &path) const;
    Q_INVOKABLE QString openWith(const QString &path, const QString &desktopId, bool always);
    Q_INVOKABLE QString typeOf(const QString &path) const;
    // the one file selected (not a folder), or ""
    Q_INVOKABLE QString selectedFilePath() const;

    // drives you plug in (My Computer): open one (it's mounted first), and
    // Eject (unmounted and powered off, then safe to pull out)
    Q_INVOKABLE void openDrive(const QString &id);
    Q_INVOKABLE bool selectedIsDrive() const;
    Q_INVOKABLE void ejectSelected();
    Q_INVOKABLE void ejectDrive(const QString &id);

    // network folders: the one selected in My Computer / Network Folders,
    // and the one the folder shown is on ("" none)
    Q_INVOKABLE QString selectedNetworkId() const;
    Q_INVOKABLE QString networkIdHere() const;

signals:
    void pathChanged();
    void historyChanged();
    void countChanged();
    void selectionChanged();
    void showHiddenChanged();
    void sortChanged();
    void canPasteChanged();
    void busyChanged();
    void autoRefreshChanged();
    // something failed; the window shows it in a message box
    void error(const QString &title, const QString &message);
    // the view should make `row` current (e.g. after New Folder / paste)
    void rowFocusRequested(int row);
    // something worked that's worth saying (a drive is safe to remove)
    void notice(const QString &title, const QString &message);
    // no program opens this file's type: the window asks with Open With
    void openWithRequested(const QString &path);
    // a network folder that isn't connected was opened: the window
    // connects it (asking about the server's key, or for a password)
    void networkFolderRequested(const QString &id);
    // asked to copy or delete while one is running (one at a time)
    void operationBusy();

private:
    struct Entry {
        QString name;
        QString path;
        bool isDir = false;
        bool hidden = false;
        bool symlink = false;
        bool selected = false;
        qint64 size = -1;
        QDateTime modified;
        QString typeText;
        QString iconKind;
        QString sizeText; // precomputed for drives (free of total)
        QString driveId;  // a plug-in drive (Drives' id)
        QString networkId; // a network folder (NetworkFolders' id)
    };

    void navigate(const QString &path, bool recordHistory);
    void reload(bool keepSelection);
    void loadComputer();
    void loadNetwork();
    void loadDirectory(const QString &dir);
    void sortEntries();
    void describe(Entry &e) const;
    QString realDir() const; // filesystem directory behind m_path, or empty
    QStringList selectedPaths() const;
    void setClipboard(bool cut);
    void updateCanPaste();
    void startTransfer(const QStringList &sources, const QString &destDir, bool move);
    // a FileOperation::Kind; false if one is running already
    bool startOperation(int kind, const QStringList &sources, const QString &destDir = QString(),
                        const QString &trashInfoDir = QString());
    void emitAllRowsChanged(int role);
public:
    static QString formatSize(qint64 bytes);
    // a file's icon ("folder", "text", ...) and Type column text
    static void describeFile(const QString &path, bool isDir, QString *iconKind, QString *typeText);
    // open a file as a double-click does (a program runs, the rest opens
    // in its type's program); "" or what went wrong. When no program opens
    // its type: `noProgramType` (if given) gets the type and "" comes back,
    // else a message says so
    static QString openFile(const QString &path, QString *noProgramType = nullptr);
    // a file Archive Manager opens (by its name)
    static bool isArchiveName(const QString &name);
private:
    static QString trashFilesDir();
    static QString trashInfoDir();

    QString m_path;
    QVector<Entry> m_entries;
    QStringList m_back;
    QStringList m_forward;
    int m_anchorRow = -1;
    bool m_showHidden = false;
    int m_sortColumn = SortName;
    bool m_sortAscending = true;
    bool m_canPaste = false;
    bool m_busy = false;
    bool m_autoRefresh = true;
    bool m_refreshPending = false;
    QString m_pendingFocusName;

    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
    FileOperation m_operation;
};
