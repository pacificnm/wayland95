// Finds buttons and words that don't fit where they are, in any of Wayland 95's
// programs (tests/run.sh, suite `layout`):
//
//   LD_PRELOAD=libw95layout.so W95_LAYOUT_LOG=file win95calendar
//
// Four times a second it goes through what the program's windows show and
// writes, once each:
//
//   PROGRAM|out|Today|13 left|...    a button that sticks out of what it's in
//   PROGRAM|over|OK|Cancel|...       two buttons over each other
//   PROGRAM|words|Date/Time...|...   a button narrower than its words
//
// The last field is the button's place in the program. What scrolls (it's
// clipped) may be larger than its view. With W95_LAYOUT_ALL=1 it also goes to
// each tab and opens each dialog in turn (as they are, with nothing filled in;
// in win95shell, the notification area's pop-ups),
// then writes PROGRAM|done|N looked at.
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

namespace {

QString typeOf(const QObject *o) { return QString::fromLatin1(o->metaObject()->className()).section(QLatin1String("_QML"), 0, 0); }
bool isButton(const QQuickItem *i)
{
    const QString t = typeOf(i);
    return t == QLatin1String("Button95") || t == QLatin1String("AppButton");
}
QString plain(QString s) { return s.remove(QRegularExpression(QStringLiteral("<[^>]*>"))).replace(QLatin1Char('|'), QLatin1Char('/')).simplified(); }

struct Checker
{
    QFile log;
    QSet<QString> said;
    QString where = QStringLiteral("shown"); // or the tab or dialog it went to
    // what's left to go to, and what puts back the last one
    struct Stop { QPointer<QQuickItem> item; int tab; };
    QList<Stop> stops;
    bool listed = false, all = qEnvironmentVariableIntValue("W95_LAYOUT_ALL") > 0;
    int ticks = 0, been = 0;
    QPointer<QQuickItem> open;

    void say(const QString &what, const QString &detail, const QQuickItem *item)
    {
        QStringList path;
        for (const QQuickItem *p = item; p; p = p->parentItem())
            if (!typeOf(p).startsWith(QLatin1String("QQuick")))
                path.prepend(typeOf(p));
        const QString line = QFileInfo(QCoreApplication::applicationFilePath()).fileName() + QLatin1Char('|') + what + QLatin1Char('|')
            + detail + QLatin1Char('|') + where + QLatin1Char('|') + path.join(QLatin1Char('>'));
        if (said.contains(line))
            return;
        said.insert(line);
        log.write(line.toUtf8() + '\n');
        log.flush();
    }

    // something with an edge one can see: a frame, a panel, the window
    static bool framed(const QQuickItem *p)
    {
        const auto edge = [](const QString &t) { return t == QLatin1String("Bevel") || t == QLatin1String("GroupBox95"); };
        if (edge(typeOf(p)) || !p->parentItem()->parentItem())
            return true;
        for (const QQuickItem *c : p->childItems())
            if ((edge(typeOf(c)) || typeOf(c) == QLatin1String("QQuickRectangle")) && c->size() == p->size())
                return true;
        return false;
    }

    // the words in a button, if they're wider than it is
    void words(const QQuickItem *button, const QQuickItem *in)
    {
        for (const QQuickItem *c : in->childItems()) {
            const QVariant wide = c->property("contentWidth");
            if (wide.isValid() && c->isVisible() == button->isVisible() && c->opacity() > 0
                && !c->property("text").toString().isEmpty() && wide.toReal() > button->width() + 0.5)
                say(QStringLiteral("words"), QStringLiteral("%1|%2 in %3").arg(plain(c->property("text").toString()))
                    .arg(qRound(wide.toReal())).arg(qRound(button->width())), button);
            words(button, c);
        }
    }

    void button(const QQuickItem *b)
    {
        const QString text = plain(b->property("text").toString());
        for (const QQuickItem *p = b->parentItem(); p && p->parentItem(); p = p->parentItem()) {
            if (p->width() < 1 || p->height() < 1 || !(p->clip() || framed(p)))
                continue;
            const QRectF r = b->mapRectToItem(p, QRectF(0, 0, b->width(), b->height()));
            const qreal left = -r.left(), right = r.right() - p->width(), up = -r.top(), down = r.bottom() - p->height();
            const qreal most = qMax(qMax(left, right), qMax(up, down));
            if (p->clip()) // (what scrolls; or the button is cut off)
                break;
            if (most > 1) {
                say(QStringLiteral("out"), QStringLiteral("%1|%2 %3 of %4").arg(text).arg(qRound(most))
                    .arg(most == left ? QStringLiteral("left") : most == right ? QStringLiteral("right")
                         : most == up ? QStringLiteral("up") : QStringLiteral("down"), typeOf(p)), b);
                break;
            }
        }
        words(b, b);
        if (!b->parentItem())
            return;
        for (const QQuickItem *o : b->parentItem()->childItems()) {
            if (o == b)
                break;
            const QRectF both = QRectF(o->position(), o->size()) & QRectF(b->position(), b->size());
            if (isButton(o) && o->isVisible() && both.width() > 1 && both.height() > 1)
                say(QStringLiteral("over"), text + QLatin1Char('|') + plain(o->property("text").toString()), b);
        }
    }

    void walk(const QQuickItem *item)
    {
        if (!item->isVisible())
            return;
        if (isButton(item) && item->width() > 0 && item->height() > 0)
            button(item);
        const auto children = item->childItems();
        for (const QQuickItem *c : children)
            walk(c);
    }

    void list(QQuickItem *item)
    {
        const QString t = item->metaObject()->className();
        if (t.startsWith(QLatin1String("TabWidget95")) && item->isVisible())
            for (int i = item->property("titles").toList().size() - 1; i >= 0; --i)
                stops.append({ item, i });
        if (item->isVisible() && item->property("hasPopup").toBool())
            stops.append({ item, -2 });
        for (const QMetaObject *m = item->metaObject(); m; m = m->superClass())
            if (QLatin1String(m->className()).startsWith(QLatin1String("Dialog95")) && !item->isVisible())
                { stops.append({ item, -1 }); break; }
        for (QQuickItem *c : item->childItems())
            list(c);
    }

    void look()
    {
        QList<QQuickItem *> roots;
        const auto windows = QGuiApplication::allWindows();
        for (QWindow *w : windows)
            if (auto *q = qobject_cast<QQuickWindow *>(w); q && q->isVisible())
                roots.append(q->contentItem());
        for (const QQuickItem *r : std::as_const(roots))
            walk(r);
        if (!all || ++ticks < 6) // (what it shows can take a moment)
            return;
        if (open && open->property("hasPopup").toBool())
            QMetaObject::invokeMethod(open, "closePopup");
        else if (open)
            open->setProperty("visible", false);
        open = nullptr;
        if (!listed) {
            for (QQuickItem *r : std::as_const(roots))
                list(r);
            listed = true;
        }
        if (stops.isEmpty()) {
            where = QStringLiteral("shown");
            log.write(QFileInfo(QCoreApplication::applicationFilePath()).fileName().toUtf8() + "|done|" + QByteArray::number(been) + " looked at\n");
            log.flush();
            all = false;
            return;
        }
        const Stop stop = stops.takeFirst();
        if (!stop.item)
            return;
        ++been;
        if (stop.tab >= 0) {
            where = QStringLiteral("tab %1").arg(stop.tab);
            stop.item->setProperty("currentIndex", stop.tab);
        } else if (stop.tab == -2) {
            where = QStringLiteral("pop-up ") + typeOf(stop.item);
            open = stop.item;
            QMetaObject::invokeMethod(open, "openPopup");
        } else {
            where = QStringLiteral("dialog ") + plain(stop.item->property("title").toString());
            open = stop.item;
            QMetaObject::invokeMethod(open, "recenter");
            open->setProperty("visible", true);
        }
    }
};

void start()
{
    const QString file = qEnvironmentVariable("W95_LAYOUT_LOG");
    if (file.isEmpty() || !qobject_cast<QGuiApplication *>(qApp))
        return;
    auto *checker = new Checker; // (as long as the program)
    checker->log.setFileName(file);
    if (!checker->log.open(QIODevice::Append))
        return;
    auto *timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, qApp, [checker] { checker->look(); });
    timer->start(250);
}

}

Q_COREAPP_STARTUP_FUNCTION(start)
