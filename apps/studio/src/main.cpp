#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

#include <functional>
#include <iostream>
#include <utility>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QtQml/qqmlextensionplugin.h>

#include "crashhandler.h"
#include "studioagent.h"
#include "assistantchats.h"
#include "attachments.h"
#include "appsecrets.h"
#include "studiotools.h"
#include "projectfiles.h"
#include <QJsonArray>
#include <QFile>

Q_IMPORT_QML_PLUGIN(Win95UiPlugin)
Q_IMPORT_QML_PLUGIN(Win95AppPlugin)

// win95studio --assistant PROJECT [--model NAME] [--think] [--steps N] [--context N] [--chat ID|new] [--attach FILE]... REQUEST...
// The Assistant without a window: each request in turn on the project, what
// it does printed as JSON lines (the transcript's entries, pictures left
// out) and a last line { "kind": "done", "steps": N }. For tests, and for
// trying models against each other. --chat: kept with the project, as the
// Studio keeps them (ID: that one gone on with; new: a new one), its id
// printed last ({ "kind": "chat", "id" }). --attach: a file sent with the first request,
// copied into the project's attachments/ as the pane does.
static int assistant(QGuiApplication &app, QStringList args)
{
    args.removeFirst(); // (--assistant)
    StudioAgent agent;
    agent.setPersistent(false); // (the Studio's own choices stay as they are)
    QStringList requests;
    QString project;
    QString chat;
    QStringList attach;
    while (!args.isEmpty()) {
        const QString a = args.takeFirst();
        if (a == QLatin1String("--model") && !args.isEmpty())
            agent.setModel(args.takeFirst());
        else if (a == QLatin1String("--think"))
            agent.setThink(true);
        else if (a == QLatin1String("--steps") && !args.isEmpty())
            agent.setMaxSteps(args.takeFirst().toInt());
        else if (a == QLatin1String("--context") && !args.isEmpty())
            agent.setContextLength(args.takeFirst().toInt());
        else if (a == QLatin1String("--url") && !args.isEmpty())
            agent.setOllamaUrl(args.takeFirst());
        else if (a == QLatin1String("--chat") && !args.isEmpty())
            chat = args.takeFirst();
        else if (a == QLatin1String("--attach") && !args.isEmpty())
            attach << QFileInfo(args.takeFirst()).absoluteFilePath();
        else if (project.isEmpty())
            project = QFileInfo(a).absoluteFilePath();
        else
            requests << a;
    }
    if (project.isEmpty() || requests.isEmpty()) {
        std::cerr << "usage: win95studio --assistant PROJECT [--model NAME] [--think] [--steps N] [--context N] [--url URL] REQUEST...\n";
        return 2;
    }
    QString chatId = chat == QLatin1String("new") ? QString() : chat;
    if (!chatId.isEmpty()) {
        const QVariantMap kept = AssistantChats::load(project, chatId);
        if (kept.isEmpty()) {
            std::cerr << "win95studio: there's no chat " << chatId.toStdString() << " kept with that project\n";
            return 2;
        }
        agent.restore(project, kept.value(QStringLiteral("transcript")).toList(), kept.value(QStringLiteral("context")).toMap());
    }
    int printed = int(agent.transcript().size());
    auto print = [&] {
        const QVariantList t = agent.transcript();
        for (; printed < t.size(); ++printed) {
            QVariantMap e = t.at(printed).toMap();
            if (e.value(QStringLiteral("kind")) == QLatin1String("assistant") && e.value(QStringLiteral("text")).toString().isEmpty())
                break; // (still coming)
            e.remove(QStringLiteral("image"));
            std::cout << QJsonDocument(QJsonObject::fromVariantMap(e)).toJson(QJsonDocument::Compact).toStdString() << std::endl;
        }
    };
    int steps = 0;
    std::function<void()> next = [&] {
        if (requests.isEmpty()) {
            print();
            if (!chat.isEmpty()) {
                const QVariantMap state = agent.saveState();
                chatId = AssistantChats::save(project, { { QStringLiteral("id"), chatId }, { QStringLiteral("provider"), QStringLiteral("ollama") },
                                                         { QStringLiteral("model"), agent.model() },
                                                         { QStringLiteral("transcript"), state.value(QStringLiteral("transcript")) },
                                                         { QStringLiteral("context"), state.value(QStringLiteral("context")) } });
                std::cout << QJsonDocument(QJsonObject{ { QStringLiteral("kind"), QStringLiteral("chat") },
                                                        { QStringLiteral("id"), chatId } }).toJson(QJsonDocument::Compact).toStdString() << std::endl;
            }
            std::cout << QJsonDocument(QJsonObject{ { QStringLiteral("kind"), QStringLiteral("done") },
                                                    { QStringLiteral("steps"), steps } }).toJson(QJsonDocument::Compact).toStdString() << std::endl;
            app.quit();
            return;
        }
        QVariantList files;
        for (const QString &f : std::exchange(attach, {}))
            files << f;
        Attachments attachments;
        if (!agent.send(project, requests.takeFirst(), attachments.addFiles(project, files))) {
            print();
            app.exit(1);
        }
    };
    QObject::connect(&agent, &StudioAgent::transcriptChanged, &app, [&] {
        const QVariantList t = agent.transcript();
        // (an assistant entry is printed when it's finished: the next entry, or the end)
        if (printed < t.size() - 1)
            print();
    });
    QObject::connect(&agent, &StudioAgent::statusChanged, &app, [&] {
        if (agent.status() == QLatin1String("Thinking...") || agent.status() == QLatin1String("Reading the project..."))
            ++steps;
    });
    QObject::connect(&agent, &StudioAgent::finished, &app, [&] {
        print();
        QTimer::singleShot(0, &app, next);
    });
    // the model's capabilities first (vision, thinking)
    QObject::connect(&agent, &StudioAgent::modelsChanged, &app, [&] {
        static bool started = false;
        if (std::exchange(started, true))
            return;
        if (!agent.modelsError().isEmpty()) {
            std::cout << QJsonDocument(QJsonObject{ { QStringLiteral("kind"), QStringLiteral("error") },
                                                    { QStringLiteral("text"), agent.modelsError() } }).toJson(QJsonDocument::Compact).toStdString() << std::endl;
            app.exit(1);
            return;
        }
        if (agent.model().isEmpty() && !agent.models().isEmpty())
            agent.setModel(agent.models().first());
        next();
    });
    agent.refreshModels();
    return app.exec();
}

// win95studio --make-installer PROJECT -o FILE.deb: File > Make Installer, with the
// settings it was last given (the project's "installer"), for a script or a build
static int makeInstaller(const QStringList &args)
{
    QString project, out;
    for (int i = 2; i < args.size(); ++i) {
        if (args.at(i) == QLatin1String("-o") && i + 1 < args.size())
            out = args.at(++i);
        else
            project = args.at(i);
    }
    if (project.isEmpty() || out.isEmpty()) {
        std::cerr << "usage: win95studio --make-installer PROJECT.w95proj -o FILE.deb\n";
        return 2;
    }
    QFile f(project);
    if (!f.open(QIODevice::ReadOnly)) {
        std::cerr << "Can't read " << project.toStdString() << "\n";
        return 1;
    }
    const QVariantMap p = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
    const QVariantMap app = p.value(QStringLiteral("app")).toMap();
    QVariantMap options = p.value(QStringLiteral("installer")).toMap();
    StudioTools tools;
    if (!options.contains(QStringLiteral("publisher")))
        options.insert(QStringLiteral("publisher"), tools.installerDefaults().value(QStringLiteral("publisher")));
    if (!options.contains(QStringLiteral("folder")))
        options.insert(QStringLiteral("folder"), QStringLiteral("Accessories"));
    options.insert(QStringLiteral("name"), app.value(QStringLiteral("name")));
    options.insert(QStringLiteral("title"), app.value(QStringLiteral("title"), app.value(QStringLiteral("name"))));
    options.insert(QStringLiteral("version"), app.value(QStringLiteral("version")));
    options.insert(QStringLiteral("urlScheme"), app.value(QStringLiteral("urlScheme")));
    const QVariantMap made = tools.makeInstaller(QFileInfo(project).absoluteFilePath(), options, QFileInfo(out).absoluteFilePath());
    if (!made.value(QStringLiteral("ok")).toBool()) {
        for (const QString &problem : made.value(QStringLiteral("problems")).toStringList())
            std::cerr << problem.toStdString() << "\n";
        return 1;
    }
    std::cout << made.value(QStringLiteral("path")).toString().toStdString() << "\n";
    return 0;
}

// win95studio --project-files PROJECT ACTION [ARG...]: the Project window's
// Files list, without a window (for the tests). ACTION: list [DIR],
// new DIR TITLE KIND, mkdir DIR, rename FILE NAME, delete FILE, path FILE.
// What it gives back, as JSON.
static int projectFiles(const QStringList &args)
{
    if (args.size() < 4) {
        std::cerr << "usage: win95studio --project-files PROJECT list|new|mkdir|rename|delete|path [ARG...]\n";
        return 2;
    }
    const QString project = QFileInfo(args.at(2)).absoluteFilePath();
    const QString action = args.at(3);
    const auto arg = [&](int i) { return args.size() > 4 + i ? args.at(4 + i) : QString(); };
    QJsonValue out;
    if (action == QLatin1String("list"))
        out = QJsonValue::fromVariant(ProjectFiles::list(project, arg(0)));
    else if (action == QLatin1String("new"))
        out = QJsonValue::fromVariant(ProjectFiles::newMarkdown(project, arg(0), arg(1), arg(2)));
    else if (action == QLatin1String("mkdir"))
        out = ProjectFiles::makeFolder(project, arg(0));
    else if (action == QLatin1String("rename"))
        out = QJsonValue::fromVariant(ProjectFiles::rename(project, arg(0), arg(1)));
    else if (action == QLatin1String("delete"))
        out = ProjectFiles::remove(project, arg(0));
    else if (action == QLatin1String("path"))
        out = ProjectFiles::absolute(project, arg(0));
    else {
        std::cerr << "win95studio: no action " << action.toStdString() << "\n";
        return 2;
    }
    std::cout << QJsonDocument(QJsonArray{ out }).toJson(QJsonDocument::Compact).toStdString() << "\n";
    return 0;
}

// usage: win95studio [PROJECT.w95proj]
int main(int argc, char *argv[])
{
    installCrashHandler("win95studio");
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win95studio"));
    app.setOrganizationName(QStringLiteral("win95-wayland"));
    app.setDesktopFileName(QStringLiteral("win95studio"));

    const QStringList args = app.arguments();
    if (args.size() > 1 && args.at(1) == QLatin1String("--assistant")) {
        QStringList rest = args;
        rest.removeFirst();
        return assistant(app, rest);
    }
    if (args.size() > 1 && args.at(1) == QLatin1String("--make-installer"))
        return makeInstaller(args);
    if (args.size() > 1 && args.at(1) == QLatin1String("--project-files"))
        return projectFiles(args);
    const QString initialProject = args.size() > 1 ? QFileInfo(args.at(1)).absoluteFilePath() : QString();

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml")); // Qt 6.4 doesn't search it by default
    engine.rootContext()->setContextProperty(QStringLiteral("initialProject"), initialProject);
    // ${secret:...}: Project > Secrets, and what the Studio's own Tests resolve
    engine.rootContext()->setContextProperty(QStringLiteral("AppSecrets"), AppSecrets::instance());
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Win95Studio/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;
    return app.exec();
}
