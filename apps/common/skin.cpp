#include "skin.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QQuickItem>
#include <QQuickWindow>
#include <fontconfig/fontconfig.h>
#include <functional>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#ifndef WAYLAND95_SKINS_DIR
#define WAYLAND95_SKINS_DIR "/usr/share/wayland95/skins"
#endif

const QString Skin::DefaultId = QStringLiteral("windows95");

namespace {

// the color scheme's colors (Wayland95Settings::colorKeys()): a skin with
// colors of its own has all of them
const char *const kSchemeKeys[] = {
    "face", "window", "windowText", "menu", "menuText", "selection", "selectionText",
    "activeTitle", "activeTitle2", "activeTitleText", "inactiveTitle", "inactiveTitle2", "inactiveTitleText",
};

// Windows 95's own metrics
const QHash<QString, int> &defaultMetrics()
{
    static const QHash<QString, int> m = {
        {QStringLiteral("buttonRadius"), 0},  {QStringLiteral("fieldRadius"), 0},
        {QStringLiteral("wellRadius"), 0},    {QStringLiteral("menuRadius"), 0},
        {QStringLiteral("panelRadius"), 0},   {QStringLiteral("selectionRadius"), 0},
        {QStringLiteral("frameRadius"), 0},   {QStringLiteral("frameTitle"), 22},
        {QStringLiteral("taskbarHeight"), 34}, {QStringLiteral("taskbarMargin"), 0},
        {QStringLiteral("taskbarRadius"), 0},
    };
    return m;
}

// #rrggbb or #aarrggbb, nothing else (no color names: the compositor
// doesn't know them)
bool parseColor(const QString &text, QColor *color)
{
    static const QRegularExpression re(QStringLiteral("^#([0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"));
    if (!re.match(text).hasMatch())
        return false;
    *color = QColor(text);
    return color->isValid();
}

// a file the skin names: inside its own folder
QString asset(const QString &folder, const QString &name)
{
    if (name.isEmpty() || name.startsWith(QLatin1Char('/')) || name.contains(QLatin1String("..")))
        return {};
    const QString path = folder + QLatin1Char('/') + name;
    return QFileInfo(path).isFile() ? path : QString();
}

} // namespace

QStringList Skin::folders()
{
    // (the tests' own)
    const QString test = qEnvironmentVariable("WAYLAND95_SKINS_DIR");
    if (!test.isEmpty())
        return {test};
    // next to the programs in a build tree, else where they're installed
    const QString here = QCoreApplication::applicationDirPath();
    return {here + QStringLiteral("/skins"), here + QStringLiteral("/../share/wayland95/skins"),
            QStringLiteral(WAYLAND95_SKINS_DIR)};
}

bool Skin::load(const QString &id, Skin *skin, QString *error)
{
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (id == DefaultId) {
        *skin = Skin();
        return true;
    }
    static const QRegularExpression names(QStringLiteral("^[a-z0-9][a-z0-9-]{0,62}$"));
    if (!names.match(id).hasMatch())
        return fail(QStringLiteral("not a skin's name"));
    QString folder;
    for (const QString &dir : folders())
        if (QFileInfo(dir + QLatin1Char('/') + id + QStringLiteral("/skin.ini")).isFile()) {
            folder = QDir(dir + QLatin1Char('/') + id).canonicalPath();
            break;
        }
    if (folder.isEmpty())
        return fail(QStringLiteral("there's no such skin"));
    QFile file(folder + QStringLiteral("/skin.ini"));
    if (!file.open(QIODevice::ReadOnly))
        return fail(file.errorString());

    // group/key -> value; lines that start with ; are comments
    QHash<QString, QString> values;
    QString group;
    const QStringList lines = QString::fromUtf8(file.read(256 * 1024)).split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char(';')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            group = line.mid(1, line.indexOf(QLatin1Char(']')) - 1);
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (eq > 0)
            values.insert(group + QLatin1Char('/') + line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }

    Skin s;
    s.id = id;
    s.folder = folder;
    if (values.value(QStringLiteral("Skin/Format")) != QLatin1String("1"))
        return fail(QStringLiteral("its Format isn't 1"));
    s.name = values.value(QStringLiteral("Skin/Name"));
    if (s.name.isEmpty())
        return fail(QStringLiteral("it has no Name"));
    const QString style = values.value(QStringLiteral("Skin/Style"));
    if (style != QLatin1String("flat") && style != QLatin1String("bevel") && style != QLatin1String("square"))
        return fail(QStringLiteral("its Style isn't flat, bevel or square"));
    s.flat = style == QLatin1String("flat");
    s.square = style == QLatin1String("square");

    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (it.key().startsWith(QLatin1String("Colors/"))) {
            QColor c;
            if (!parseColor(it.value(), &c))
                return fail(it.key() + QStringLiteral(" isn't a color: ") + it.value());
            s.colors.insert(it.key().mid(7), c);
        } else if (it.key().startsWith(QLatin1String("Metrics/"))) {
            static const QRegularExpression number(QStringLiteral("^[0-9]{1,3}$"));
            const int n = it.value().toInt();
            if (!number.match(it.value()).hasMatch() || n > 200)
                return fail(it.key() + QStringLiteral(" isn't a number from 0 to 200: ") + it.value());
            s.metrics.insert(it.key().mid(8), n);
        }
    }
    if (s.flat || s.square || s.ownColors())
        for (const char *key : kSchemeKeys)
            if (!s.colors.contains(QLatin1String(key)))
                return fail(QStringLiteral("Colors/%1 is missing").arg(QLatin1String(key)));
    if (s.square)
        for (const char *key : {"light", "highlight", "edgeShadow", "dark"})
            if (!s.colors.contains(QLatin1String(key)))
                return fail(QStringLiteral("Colors/%1 is missing").arg(QLatin1String(key)));

    const auto font = [&values](const char *key, const QString &otherwise) {
        const QString f = values.value(QStringLiteral("Fonts/") + QLatin1String(key));
        return f.isEmpty() ? otherwise : f;
    };
    s.fontFamily = font("Family", s.fontFamily);
    s.headingFamily = font("Heading", s.fontFamily);
    s.clockFamily = font("Clock", s.fontFamily);
    for (int i = 1; i <= 8; ++i) {
        const QString name = values.value(QStringLiteral("Fonts/File%1").arg(i));
        if (name.isEmpty())
            continue;
        const QString path = asset(folder, name);
        if (path.isEmpty())
            qWarning().noquote() << "skin" << id << "has no font file" << name;
        else
            s.fontFiles << path;
    }
    s.sharpText = values.value(QStringLiteral("Fonts/Sharp")) == QLatin1String("true");
    s.wallpaper = asset(folder, values.value(QStringLiteral("Desktop/Wallpaper")));
    const QString mode = values.value(QStringLiteral("Desktop/WallpaperMode"));
    if (mode == QLatin1String("tile") || mode == QLatin1String("stretch"))
        s.wallpaperMode = mode;
    s.sidebar = values.value(QStringLiteral("StartMenu/Sidebar")) != QLatin1String("false");
    s.startLabel = values.value(QStringLiteral("StartMenu/Label"));
    s.startCurved = s.flat && values.value(QStringLiteral("StartMenu/Button")) == QLatin1String("curved");
    s.titleCentered = (s.flat || s.square) && values.value(QStringLiteral("Frame/Title")) == QLatin1String("center");
    s.heading = values.value(QStringLiteral("StartMenu/Heading"));
    // (names are looked up, so nothing outside the folder is ever named)
    const auto icons = [&folder](const char *sub) {
        static const QRegularExpression iconName(QStringLiteral("^[a-zA-Z0-9][a-zA-Z0-9-]{0,62}$"));
        QHash<QString, QString> found;
        const QDir dir(folder + QLatin1String(sub));
        const QStringList files = dir.entryList({QStringLiteral("*.svg")}, QDir::Files | QDir::NoSymLinks);
        for (const QString &f : files)
            if (iconName.match(f.chopped(4)).hasMatch())
                found.insert(f.chopped(4), QUrl::fromLocalFile(dir.filePath(f)).toString());
        return found;
    };
    s.tintPrograms = values.value(QStringLiteral("Icons/Programs")) == QLatin1String("tint");
    s.icons = icons("/icons");
    s.smallIcons = icons("/icons/small");
    s.sizedIcons = {{16, icons("/icons/16")}, {20, icons("/icons/20")}, {24, icons("/icons/24")}};
    *skin = s;
    return true;
}

QString Skin::icon(const QStringList &names, int size) const
{
    for (const QString &name : names) {
        const auto it = icons.constFind(name);
        if (it == icons.cend())
            continue;
        const QString sized = sizedIcons.value(size).value(name);
        return !sized.isEmpty() ? sized : size <= 20 ? smallIcons.value(name, *it) : *it;
    }
    return {};
}

QList<Skin> Skin::all()
{
    QList<Skin> list{Skin()};
    QSet<QString> seen{DefaultId};
    for (const QString &dir : folders()) {
        const QStringList ids = QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &id : ids) {
            Skin s;
            if (seen.contains(id) || !load(id, &s))
                continue;
            seen.insert(id);
            list << s;
        }
    }
    return list;
}

QVariantMap Skin::style() const
{
    QVariantMap map{
        {QStringLiteral("id"), id},
        {QStringLiteral("flat"), flat},
        {QStringLiteral("square"), square},
        {QStringLiteral("fontFamily"), fontFamily},
        {QStringLiteral("headingFamily"), headingFamily},
        {QStringLiteral("clockFamily"), clockFamily},
        {QStringLiteral("sidebar"), sidebar},
        {QStringLiteral("heading"), heading},
        {QStringLiteral("startLabel"), startLabel},
        {QStringLiteral("startCurved"), startCurved},
        {QStringLiteral("titleCentered"), titleCentered},
    };
    for (auto it = defaultMetrics().cbegin(); it != defaultMetrics().cend(); ++it)
        map.insert(it.key(), metrics.value(it.key(), it.value()));
    return map;
}

// Qt Quick draws text from scalable shapes, the same at any size but with its
// strokes between pixels: smeared over two or three. The native way draws each
// size by itself, and with full hinting the font's own instructions put the
// strokes on whole pixels. Fontconfig is where Qt asks how to hint a font.
void Skin::applyText() const
{
    static QSet<QString> hinted;
    if (sharpText)
        for (const QString &family : {fontFamily, headingFamily, clockFamily}) {
            if (hinted.contains(family))
                continue;
            hinted.insert(family);
            const QByteArray rule = QStringLiteral(
                "<?xml version=\"1.0\"?><!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\"><fontconfig>"
                "<match target=\"pattern\"><test qual=\"first\" name=\"family\"><string>%1</string></test>"
                "<edit name=\"hintstyle\" mode=\"assign\" binding=\"strong\"><const>hintfull</const></edit>"
                "</match></fontconfig>").arg(family.toHtmlEscaped()).toUtf8();
            FcConfigParseAndLoadFromMemory(FcConfigGetCurrent(), reinterpret_cast<const FcChar8 *>(rule.constData()), FcTrue);
        }
    const auto type = sharpText ? QQuickWindow::NativeTextRendering : QQuickWindow::QtTextRendering;
    if (type == QQuickWindow::textRenderType())
        return;
    QQuickWindow::setTextRenderType(type); // (for text made from now on)
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
    const std::function<void(QQuickItem *)> change = [&change, type](QQuickItem *item) {
        if (item->metaObject()->indexOfProperty("renderType") >= 0)
            item->setProperty("renderType", int(type));
        const QList<QQuickItem *> children = item->childItems();
        for (QQuickItem *child : children)
            change(child);
    };
    const QWindowList windows = QGuiApplication::allWindows();
    for (QWindow *w : windows)
        if (auto *window = qobject_cast<QQuickWindow *>(w))
            change(window->contentItem());
}

void Skin::loadFonts() const
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
    static QSet<QString> loaded;
    for (const QString &path : fontFiles) {
        if (loaded.contains(path))
            continue;
        loaded.insert(path);
        if (QFontDatabase::addApplicationFont(path) < 0)
            qWarning().noquote() << "can't use the skin's font" << path;
    }
}
