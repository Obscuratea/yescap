// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"
#include <KDBusService>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFontDatabase>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QThread>
#include <cstdio>
#include <gst/gst.h>
#ifdef YESCAP_TEST
#include <QPointer>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>
#endif

static const char help[] = R"(Usage: yescap [option | picture]

Screenshots, markup, text from pictures and screen recording for KDE Plasma.
Without an option it opens an empty editor.

  --area, --window, --screen       take a screenshot
  --record area|window|screen      start a recording, or stop the running one
  --stop                           stop the recording
  --full FILE                      save all screens to a file without asking
  --settings                       open the settings
  --background                     only start, and wait for the shortcuts
  -h, --help                       show this
  -v, --version                    show the version
)";

int main(int argc, char **argv)
{
    // Answered here, in the terminal: everything below may hand over to the copy that is already running.
    for (int i = 1; i < argc; ++i) {
        const QByteArrayView a(argv[i]);
        if (a == "--full") // a file name follows
            ++i;
        else if (a == "--help" || a == "-h")
            return fputs(help, stdout), 0;
        else if (a == "--version" || a == "-v")
            return puts("yescap " YESCAP_VERSION), 0;
    }
    gst_init(nullptr, nullptr);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("yescap"));
    app.setApplicationDisplayName(QStringLiteral("yescap"));
    app.setOrganizationDomain(QStringLiteral("obscuratea.github.io"));
    app.setDesktopFileName(QStringLiteral("io.github.obscuratea.yescap"));
    app.setQuitOnLastWindowClosed(false);
    app.setQuitLockEnabled(false); // or the end of any KIO job, like opening a folder, would quit
    QFontDatabase::addApplicationFont(QStringLiteral(":/yescap/fonts/icons.ttf"));

#ifndef YESCAP_TEST
    static const QStringList known{QStringLiteral("--area"), QStringLiteral("--window"), QStringLiteral("--screen"), QStringLiteral("--record"),
        QStringLiteral("--stop"), QStringLiteral("--full"), QStringLiteral("--settings"), QStringLiteral("--background")};
    const QStringList given = app.arguments();
    for (int i = 1; i < given.size(); ++i) {
        if (given[i].startsWith(QLatin1Char('-')) && !known.contains(given[i])) {
            fprintf(stderr, "yescap: unknown option %s. See yescap --help.\n", qPrintable(given[i]));
            return 2;
        }
        if (given[i] == QLatin1String("--full"))
            ++i;
    }
    // Opened from the launcher while it isn't running: start the service, so that problems get noticed there too.
    if (!qEnvironmentVariableIsSet("YESCAP_SERVICE")) {
        const QString name = QStringLiteral("io.github.obscuratea.yescap");
        const auto running = [&] { return QDBusConnection::sessionBus().interface()->isServiceRegistered(name).value(); };
        if (!running() && QProcess::execute(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("start"), QStringLiteral("yescap.service")}) == 0) {
            for (int i = 0; i < 60 && !running(); ++i)
                QThread::msleep(50);
        }
    }
#endif

    // Stays in the background so the shortcuts answer at once. A second start hands over its arguments.
    KDBusService service(KDBusService::Unique);

    App cap;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Cap"), &cap);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("yescap", "Main");

    QObject::connect(&service, &KDBusService::activateRequested, &cap, [&](const QStringList &args, const QString &dir) {
#ifdef YESCAP_TEST
        // Test builds only: run a line of QML script inside the app.
        if (args.value(1) == QLatin1String("--eval")) {
            QQmlExpression e(engine.rootContext(), engine.rootObjects().value(0), args.value(2));
            const QVariant v = e.evaluate();
            qInfo().noquote() << "eval:" << (e.hasError() ? e.error().toString() : v.toString());
            return;
        }
        // --mouse press|move|release X Y: on the overlay of the screen at that desktop position, or on the
        // newest editor when X Y are followed by its title's start.  --key CODE MODIFIERS: to the same window.
        if (args.value(1) == QLatin1String("--mouse") || args.value(1) == QLatin1String("--key")) {
            static QPointer<QWindow> target;
            const bool mouse = args[1] == QLatin1String("--mouse");
            const QPointF at(args.value(3).toDouble(), args.value(4).toDouble());
            static Qt::MouseButtons down;
            if (mouse && !down) {
                const QString title = args.value(5, QStringLiteral("yescap"));
                const auto all = QGuiApplication::topLevelWindows();
                for (QWindow *w : all) {
                    if (w->isVisible() && w->title().startsWith(title) && (args.size() > 5 || w->screen()->geometry().contains(at.toPoint())))
                        target = w;
                }
            }
            if (!target)
                return qInfo("no window"), void();
            if (mouse) {
                const QPointF local = target->title() == QLatin1String("yescap") ? at - target->screen()->geometry().topLeft() : at;
                const bool press = args[2] == QLatin1String("press"), release = args[2] == QLatin1String("release");
                if (press) down = Qt::LeftButton;
                if (release) down = {};
                QWindowSystemInterface::handleMouseEvent(target, local, at, down, press || release ? Qt::LeftButton : Qt::NoButton,
                    press ? QEvent::MouseButtonPress : release ? QEvent::MouseButtonRelease : QEvent::MouseMove);
            } else {
                if (QGuiApplication::focusWindow())
                    target = QGuiApplication::focusWindow(); // as with real keys
                for (auto type : {QEvent::KeyPress, QEvent::KeyRelease})
                    QWindowSystemInterface::handleKeyEvent(target, type, args[2].toInt(nullptr, 0), Qt::KeyboardModifiers(args.value(3).toInt(nullptr, 0)));
            }
            return;
        }
#endif
        service.setExitValue(cap.handle(args, dir));
    });

    cap.registerKeys();
    // The first start explains itself: which shortcuts, where files go, which codec.
    if (!cap.setting(QStringLiteral("Welcomed"), false).toBool()) {
        cap.setSetting(QStringLiteral("Welcomed"), true);
        Q_EMIT cap.settingsWanted();
    }
    cap.handle(app.arguments(), QDir::currentPath());
    app.exec();
    // Nothing in here ever quits on purpose, and the service stops it with a signal. So this is a bug, and closed.sh reports it.
    qCritical("yescap quit by itself");
    return 70;
}
