// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"
#include <KDBusService>
#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <gst/gst.h>
#ifdef YESCAP_TEST
#include <QPointer>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>
#endif

int main(int argc, char **argv)
{
    gst_init(nullptr, nullptr);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("yescap"));
    app.setApplicationDisplayName(QStringLiteral("yescap"));
    app.setOrganizationDomain(QStringLiteral("obscuratea.github.io"));
    app.setDesktopFileName(QStringLiteral("io.github.obscuratea.yescap"));
    app.setQuitOnLastWindowClosed(false);
    app.setQuitLockEnabled(false); // or the end of any KIO job, like opening a folder, would quit
    QFontDatabase::addApplicationFont(QStringLiteral(":/yescap/fonts/icons.ttf"));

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
    return app.exec();
}
