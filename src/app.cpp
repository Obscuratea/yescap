// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"
#include "canvas.h"
#include "capture.h"
#include "ocr.h"
#include "shotitem.h"
#include <KGlobalAccel>
#include <KGlobalShortcutInfo>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenFileManagerWindowJob>
#include <KSharedConfig>
#include <KSystemClipboard>
#include <QAction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QIcon>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/virtualdesktopinfo.h>
#include <taskmanager/windowtasksmodel.h>

using namespace TaskManager;

static void systemctl(const QStringList &args, QObject *context, std::function<void(int, QString)> done);

App::App(QObject *parent)
    : QObject(parent), m_tasks(new WindowTasksModel(this)), m_desktops(new VirtualDesktopInfo(this)), m_counter(new QTimer(this))
{
    connect(m_counter, &QTimer::timeout, this, [this] {
        --m_countdown;
        Q_EMIT countdownChanged();
        if (m_countdown > 0)
            return;
        m_counter->stop();
        // Give the countdown a moment to leave the screen.
        QTimer::singleShot(150, this, [this] { begin(m_mode, m_video); });
    });
    connect(qApp, &QGuiApplication::screenAdded, this, &App::screensChanged);
    connect(qApp, &QGuiApplication::screenRemoved, this, [this] { cancel(); Q_EMIT screensChanged(); });
    connect(&m_recorder, &Recorder::stateChanged, this, [this] {
        const qint64 since = m_recorder.state() == Recorder::Recording ? QDateTime::currentMSecsSinceEpoch() : 0;
        if (since != m_since) {
            m_since = since;
            Q_EMIT recordingChanged(m_since);
        }
        updateTray();
        Q_EMIT recordingStateChanged();
    });
    connect(&m_recorder, &Recorder::finished, this, [this](const QString &file, const QString &silent, const QString &problem) {
        const double mb = QFileInfo(file).size() / 1e6;
        const QString what = QStringLiteral("%1 (%2 MB)").arg(QFileInfo(file).fileName()).arg(mb, 0, 'f', mb < 10 ? 1 : 0);
        if (!problem.isEmpty())
            return notify(QStringLiteral("Recording stopped early"), QStringLiteral("%1\nThe part until then: %2").arg(problem, what), file, true);
        notify(QStringLiteral("Recording saved"), what + (silent.isEmpty() ? QString() : QLatin1Char('\n') + silent), file);
    });
    connect(&m_recorder, &Recorder::failed, this, [this](const QString &why) { notify(QStringLiteral("Recording failed"), why, {}, true); });

    systemctl({QStringLiteral("is-enabled"), QStringLiteral("yescap.service")}, this, [this](int code, const QString &) {
        m_autostart = code == 0;
        Q_EMIT autostartChanged();
    });

    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/Yescap"), this, QDBusConnection::ExportScriptableContents);
    const QString s = QStringLiteral("org.freedesktop.Notifications"), p = QStringLiteral("/org/freedesktop/Notifications");
    bus.connect(s, p, s, QStringLiteral("ActionInvoked"), this, SLOT(notificationAction(uint, QString)));
    bus.connect(s, p, s, QStringLiteral("NotificationClosed"), this, SLOT(notificationClosed(uint, uint)));
}

// ---- Shortcuts, the same ones Spectacle uses

void App::registerKeys()
{
    const auto open = [this](const char *mode, bool video) { return [this, mode, video] { m_open ? cancel() : begin(QString::fromLatin1(mode), video); }; };
    const auto record = [this](const char *mode) { return [this, mode] { toggleRecording(QString::fromLatin1(mode)); }; };
    const int M = Qt::META, S = Qt::SHIFT, C = Qt::CTRL, A = Qt::ALT;
    addKey(QStringLiteral("capture"), QStringLiteral("Take a screenshot"), {QKeySequence(Qt::Key_Print), QKeySequence(M | S | Qt::Key_S)}, open("area", false));
    addKey(QStringLiteral("capture area"), QStringLiteral("Capture an area"), {QKeySequence(M | S | Qt::Key_Print)}, open("area", false));
    addKey(QStringLiteral("capture window"), QStringLiteral("Pick a window to capture"), {QKeySequence(M | C | Qt::Key_Print)}, open("window", false));
    addKey(QStringLiteral("capture active window"), QStringLiteral("Capture the active window"), {QKeySequence(M | Qt::Key_Print)}, [this] {
        const auto shot = Capture::activeWindow(false);
        shot.error.isEmpty() ? edit(shot.image) : notify(QStringLiteral("Screenshot failed"), shot.error, {}, true);
    });
    addKey(QStringLiteral("capture everything"), QStringLiteral("Capture all screens"), {QKeySequence(S | Qt::Key_Print)}, [this] {
        const auto shot = Capture::workspace(false);
        shot.error.isEmpty() ? edit(shot.image) : notify(QStringLiteral("Screenshot failed"), shot.error, {}, true);
    });
    addKey(QStringLiteral("record area"), QStringLiteral("Start or stop recording an area"), {QKeySequence(M | Qt::Key_R), QKeySequence(M | S | Qt::Key_R)}, record("area"));
    addKey(QStringLiteral("record screen"), QStringLiteral("Start or stop recording a screen"), {QKeySequence(M | A | Qt::Key_R)}, record("screen"));
    addKey(QStringLiteral("record window"), QStringLiteral("Start or stop recording a window"), {QKeySequence(M | C | Qt::Key_R)}, record("window"));
}

// Free keys are simply used. Keys that belong to another program (Spectacle, usually) are left alone until
// takeKeys(). After that, changes in System Settings are kept.
void App::addKey(const QString &id, const QString &text, const QList<QKeySequence> &keys, std::function<void()> run)
{
    auto *action = new QAction(text, this);
    action->setObjectName(id);
    connect(action, &QAction::triggered, this, [run] { run(); });
    m_keys << Key{action, keys};
    auto *accel = KGlobalAccel::self();
    accel->setDefaultShortcut(action, keys);
    auto taken = KSharedConfig::openStateConfig()->group(QStringLiteral("TookKeys"));
    if (taken.readEntry(id, false)) {
        accel->setShortcut(action, keys, KGlobalAccel::Autoloading);
        return;
    }
    QList<QKeySequence> free;
    for (const QKeySequence &k : keys) {
        const auto owners = KGlobalAccel::globalShortcutsByKey(k);
        const bool others = std::any_of(owners.begin(), owners.end(), [](const KGlobalShortcutInfo &o) { return o.componentUniqueName() != QLatin1String("yescap"); });
        if (!others)
            free << k;
    }
    accel->setShortcut(action, free, KGlobalAccel::NoAutoloading);
    if (free == keys) {
        taken.writeEntry(id, true);
        taken.syncNow();
    } else {
        m_keysTaken = true;
    }
}

void App::takeKeys()
{
    auto taken = KSharedConfig::openStateConfig()->group(QStringLiteral("TookKeys"));
    for (const Key &k : std::as_const(m_keys)) {
        if (taken.readEntry(k.action->objectName(), false))
            continue;
        for (const QKeySequence &key : k.wanted)
            KGlobalAccel::stealShortcutSystemwide(key);
        KGlobalAccel::self()->setShortcut(k.action, k.wanted, KGlobalAccel::NoAutoloading);
        taken.writeEntry(k.action->objectName(), true);
    }
    taken.syncNow();
    m_keysTaken = false;
    Q_EMIT shortcutsChanged();
}

QVariantList App::shortcuts() const
{
    QVariantList out;
    for (const Key &k : m_keys)
        out << QVariantMap{{QStringLiteral("text"), k.action->text()},
                           {QStringLiteral("keys"), QKeySequence::listToString(KGlobalAccel::self()->shortcut(k.action), QKeySequence::NativeText)}};
    return out;
}

void App::openKeySettings()
{
    auto *job = new KIO::CommandLauncherJob(QStringLiteral("systemsettings"), {QStringLiteral("kcm_keys")});
    job->start();
}

// ---- Start at login: the user service that comes with yescap

static void systemctl(const QStringList &args, QObject *context, std::function<void(int, QString)> done)
{
    auto *p = new QProcess(context);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, context, [p, done](int code) {
        done(code, QString::fromUtf8(p->readAll()).trimmed());
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, context, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        done(-1, p->errorString());
        p->deleteLater();
    });
    p->start(QStringLiteral("systemctl"), QStringList{QStringLiteral("--user")} + args);
}

void App::setAutostart(bool on)
{
    // Only from the next login: stopping the service now would close yescap itself.
    systemctl({on ? QStringLiteral("enable") : QStringLiteral("disable"), QStringLiteral("yescap.service")}, this, [this, on](int code, const QString &text) {
        if (code == 0)
            m_autostart = on;
        else
            notify(QStringLiteral("Could not change starting at login"), text, {}, true);
        Q_EMIT autostartChanged();
    });
}

// ---- Languages

QVariantList App::codecs() const
{
    QVariantList out;
    for (const auto &c : Recorder::codecs())
        out << QVariantMap{{QStringLiteral("id"), c.id}, {QStringLiteral("name"), c.name}, {QStringLiteral("hardware"), c.hardware}};
    return out;
}

QVariantList App::languages() const
{
    const QStringList here = Ocr::installed(), on = setting(QStringLiteral("Languages"), QStringList{QStringLiteral("eng")}).toStringList();
    QStringList codes;
    for (const auto &l : Ocr::known())
        codes << l.code;
    for (const QString &c : here) {
        if (!codes.contains(c))
            codes << c;
    }
    QVariantList out;
    for (const QString &c : std::as_const(codes))
        out << QVariantMap{{QStringLiteral("code"), c}, {QStringLiteral("name"), Ocr::nameOf(c)},
                           {QStringLiteral("installed"), here.contains(c)}, {QStringLiteral("on"), here.contains(c) && on.contains(c)}};
    return out;
}

void App::useLanguage(const QString &code, bool on)
{
    const auto put = [this](const QString &c, bool use) {
        QStringList l = setting(QStringLiteral("Languages"), QStringList{QStringLiteral("eng")}).toStringList();
        l.removeAll(c);
        if (use)
            l << c;
        setSetting(QStringLiteral("Languages"), l);
        Q_EMIT languagesChanged();
    };
    if (!on || Ocr::installed().contains(code))
        return put(code, on);
    const auto &known = Ocr::known();
    if (!m_downloading.isEmpty() || std::none_of(known.begin(), known.end(), [&](const auto &l) { return l.code == code; }))
        return;
    m_downloading = code;
    Q_EMIT languagesChanged();
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    // Tesseract's own "fast" models, pinned to a release.
    QNetworkRequest request(QUrl(QStringLiteral("https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/4.1.0/%1.traineddata").arg(code)));
    request.setTransferTimeout(60000);
    auto *reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, code, put] {
        reply->deleteLater();
        m_downloading.clear();
        const QByteArray data = reply->readAll();
        QSaveFile file(Ocr::ownFolder() + QLatin1Char('/') + code + QStringLiteral(".traineddata"));
        QString why;
        if (reply->error() != QNetworkReply::NoError)
            why = reply->errorString();
        else if (data.size() < 50000)
            why = QStringLiteral("The file was incomplete.");
        else if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            why = file.errorString();
        if (why.isEmpty())
            return put(code, true);
        Q_EMIT languagesChanged();
        notify(QStringLiteral("Could not download %1").arg(Ocr::nameOf(code)), why, {}, true);
    });
}

// ---- A tray icon while recording, for desktops without yesbar's own pill

void App::updateTray()
{
    const bool yesbar = QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("io.github.obscuratea.yesbar"));
    if (!m_recorder.active() || yesbar) {
        delete m_tray;
        m_tray = nullptr;
        return;
    }
    if (m_tray)
        return;
    m_tray = new QSystemTrayIcon(QIcon::fromTheme(QStringLiteral("media-record")), this);
    m_tray->setToolTip(QStringLiteral("yescap is recording. Click to stop."));
    connect(m_tray, &QSystemTrayIcon::activated, &m_recorder, &Recorder::stop);
    m_tray->show();
}

int App::handle(const QStringList &args, const QString &dir)
{
    bool did = false;
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args[i], next = args.value(i + 1);
        did = true;
        if (a == QLatin1String("--area") || a == QLatin1String("--window") || a == QLatin1String("--screen")) {
            begin(a.mid(2), false);
        } else if (a == QLatin1String("--record") && (next == QLatin1String("area") || next == QLatin1String("window") || next == QLatin1String("screen"))) {
            toggleRecording(next);
            ++i;
        } else if (a == QLatin1String("--stop")) {
            stopRecording();
        } else if (a == QLatin1String("--full") && !next.isEmpty()) { // for scripts: all screens into a file
            const auto shot = Capture::workspace(false, true);
            QString why = shot.error;
            if (!why.isEmpty() || !write(shot.image, QDir(dir).absoluteFilePath(next), &why)) {
                qWarning("yescap: %s", qPrintable(why));
                return 1;
            }
            ++i;
        } else if (a == QLatin1String("--settings")) {
            Q_EMIT settingsWanted();
        } else if (a == QLatin1String("--background")) {
        } else if (!a.startsWith(QLatin1Char('-'))) {
            open(QUrl::fromUserInput(a, dir, QUrl::AssumeLocalFile));
        } else {
            qWarning("yescap: unknown option %s", qPrintable(a));
            return 2;
        }
    }
    if (!did)
        Q_EMIT editorWanted(0);
    return 0;
}

// ---- Choosing on the frozen screen

QList<QObject *> App::screens() const
{
    QList<QObject *> out;
    const auto all = QGuiApplication::screens();
    for (QScreen *s : all)
        out << s;
    return out;
}

void App::readWindows()
{
    struct W { int order; QVariantMap map; };
    QList<W> found;
    using T = AbstractTasksModel;
    const QVariant desktop = m_desktops->currentDesktop();
    for (int i = 0; i < m_tasks->rowCount(); ++i) {
        const auto at = m_tasks->index(i, 0);
        if (at.data(T::IsMinimized).toBool() || at.data(T::IsHidden).toBool())
            continue;
        const QVariantList on = at.data(T::VirtualDesktops).toList();
        if (!at.data(T::IsOnAllVirtualDesktops).toBool() && !on.isEmpty() && !on.contains(desktop))
            continue;
        const auto ids = at.data(T::WinIdList).toList();
        const QRect r = at.data(T::Geometry).toRect();
        if (ids.isEmpty() || r.isEmpty())
            continue;
        found << W{at.data(T::StackingOrder).toInt(), {{QStringLiteral("id"), ids[0].toString()}, {QStringLiteral("rect"), QRectF(r)},
            {QStringLiteral("title"), at.data(Qt::DisplayRole).toString()}, {QStringLiteral("app"), at.data(T::AppName).toString()}}};
    }
    std::sort(found.begin(), found.end(), [](const W &a, const W &b) { return a.order > b.order; });
    m_windows.clear();
    for (const W &w : std::as_const(found))
        m_windows << w.map;
}

void App::begin(const QString &mode, bool video)
{
    stopCountdown();
    if (!m_open) {
        const auto shot = Capture::workspace(setting(QStringLiteral("PhotoCursor"), false).toBool());
        if (!shot.error.isEmpty())
            return notify(QStringLiteral("Screenshot failed"), shot.error, {}, true);
        ShotItem::frame = shot.image;
        readWindows();
    }
    m_mode = mode;
    m_video = video;
    Q_EMIT modeChanged();
    if (!m_open) {
        ++m_serial;
        m_open = true;
        Q_EMIT overlayChanged();
    }
}

void App::close()
{
    if (!m_open)
        return;
    m_open = false;
    Q_EMIT overlayChanged();
    ShotItem::frame = {};
}

void App::cancel()
{
    stopCountdown();
    close();
}

// The overlay's own buttons call this. Closing destroys them, so what comes next can't be left to their QML.
void App::leaveTo(const QString &window)
{
    QTimer::singleShot(0, this, [this, window] {
        cancel();
        if (window == QLatin1String("settings"))
            Q_EMIT settingsWanted();
        else
            Q_EMIT editorWanted(0);
    });
}

void App::beginLater(int seconds)
{
    close();
    m_countdown = seconds;
    Q_EMIT countdownChanged();
    m_counter->start(1000);
}

void App::stopCountdown()
{
    m_counter->stop();
    if (m_countdown == 0)
        return;
    m_countdown = 0;
    Q_EMIT countdownChanged();
}

QImage App::cropped(const QRectF &area) const
{
    const QRectF desktop = qApp->primaryScreen()->virtualGeometry();
    const qreal s = ShotItem::frame.width() / desktop.width();
    const QRect r = QRectF((area.topLeft() - desktop.topLeft()) * s, area.size() * s).toRect();
    return ShotItem::frame.copy(r & ShotItem::frame.rect());
}

void App::takeArea(const QRectF &area, const QString &what)
{
    const QImage img = cropped(area.normalized());
    if (!img.isNull())
        deliver(img, what);
}

void App::takeWindow(const QString &uuid, const QString &what)
{
    const auto shot = Capture::window(uuid, false);
    if (shot.error.isEmpty())
        return deliver(shot.image, what);
    close();
    notify(QStringLiteral("Screenshot failed"), shot.error, {}, true);
}

void App::takeEverything(const QString &what)
{
    deliver(ShotItem::frame, what);
}

void App::deliver(const QImage &image, const QString &what)
{
    const QImage img = image; // the frozen picture goes away in close()
    if (what == QLatin1String("edit")) {
        if (setting(QStringLiteral("AutoCopy"), false).toBool())
            copyImage(img);
        edit(img);
        close();
        return;
    }
    close();
    if (what == QLatin1String("copy")) {
        copyImage(img);
        notify(QStringLiteral("Screenshot copied"), QStringLiteral("%1 × %2").arg(img.width()).arg(img.height()), {});
        return;
    }
    const QString file = freshFile(false);
    QString why;
    if (write(img, file, &why))
        notify(QStringLiteral("Screenshot saved"), QFileInfo(file).fileName(), file);
    else
        notify(QStringLiteral("Could not save the screenshot"), why, {}, true);
}

// ---- Recording

Recorder::Options App::recordOptions() const
{
    Recorder::Options o;
    o.file = freshFile(true);
    o.codec = setting(QStringLiteral("Codec"), QStringLiteral("auto")).toString();
    o.fps = setting(QStringLiteral("Fps"), 60).toInt();
    o.quality = setting(QStringLiteral("Quality"), 1).toInt();
    o.sound = setting(QStringLiteral("Sound"), true).toBool();
    o.mic = setting(QStringLiteral("Mic"), false).toBool();
    o.cursor = setting(QStringLiteral("VideoCursor"), true).toBool();
    return o;
}

void App::toggleRecording(const QString &mode)
{
    if (m_recorder.active())
        m_recorder.stop();
    else if (m_open)
        cancel();
    else
        begin(mode, true);
}

void App::recordArea(const QRectF &area)
{
    // To the nearest size the encoder takes as it is, a few pixels at most. Large steps get black borders instead.
    QRect r = area.normalized().toRect();
    const QRect desktop = qApp->primaryScreen()->virtualGeometry();
    const QSize step = Recorder::step(Recorder::choose(recordOptions().codec));
    const auto snap = [](int v, int step, int least, int most) {
        if (step > 16)
            step = 2;
        return std::clamp((v + step / 2) / step * step, (least + step - 1) / step * step, most / step * step);
    };
    r.setSize(QSize(snap(r.width(), step.width(), 320, desktop.width()), snap(r.height(), step.height(), 128, desktop.height())));
    r.moveRight(std::min(r.right(), desktop.right()));
    r.moveBottom(std::min(r.bottom(), desktop.bottom()));
    close();
    m_recordArea = r;
    m_recorder.area(r, recordOptions());
}

void App::recordWindow(const QString &uuid)
{
    close();
    m_recordArea = {};
    m_recorder.window(uuid, recordOptions());
}

void App::recordScreen(const QString &name)
{
    close();
    m_recordArea = {};
    const auto all = QGuiApplication::screens();
    for (QScreen *s : all) {
        if (s->name() == name)
            return m_recorder.screen(s, recordOptions());
    }
}

// ---- Pictures

void App::edit(const QImage &image)
{
    m_pending[m_nextKey] = image;
    Q_EMIT editorWanted(m_nextKey++);
}

bool App::load(Canvas *canvas, int key)
{
    const QImage img = m_pending.take(key);
    if (!canvas || img.isNull())
        return false;
    canvas->setPicture(img);
    return true;
}

void App::open(const QUrl &file)
{
    QImageReader reader(file.toLocalFile());
    reader.setAutoTransform(true);
    reader.setAllocationLimit(1024);
    const QImage img = reader.read();
    if (img.isNull())
        return notify(QStringLiteral("Could not open the picture"), QStringLiteral("%1: %2").arg(file.fileName(), reader.errorString()), {}, true);
    edit(img);
}

bool App::openFromClipboard()
{
    const QMimeData *data = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    if (!data)
        return false;
    if (data->hasImage()) {
        const QImage img = qvariant_cast<QImage>(data->imageData());
        if (!img.isNull()) {
            edit(img);
            return true;
        }
    }
    if (data->hasUrls() && data->urls().constFirst().isLocalFile()) {
        open(data->urls().constFirst());
        return true;
    }
    return false;
}

void App::copyImage(const QImage &image)
{
    auto *data = new QMimeData;
    data->setImageData(image);
    KSystemClipboard::instance()->setMimeData(data, QClipboard::Clipboard);
}

void App::copy(Canvas *canvas)
{
    copyImage(canvas->result());
}

void App::copyText(const QString &text)
{
    auto *data = new QMimeData;
    data->setText(text);
    KSystemClipboard::instance()->setMimeData(data, QClipboard::Clipboard);
}

QUrl App::picturesFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
}

QString App::folder(bool video) const
{
    const QString own = setting(video ? QStringLiteral("VideoFolder") : QStringLiteral("PhotoFolder"), QString()).toString();
    if (!own.isEmpty())
        return own;
    return QStandardPaths::writableLocation(video ? QStandardPaths::MoviesLocation : QStandardPaths::PicturesLocation)
        + (video ? QStringLiteral("/Screencasts") : QStringLiteral("/Screenshots"));
}

void App::setFolder(bool video, const QUrl &folder)
{
    setSetting(video ? QStringLiteral("VideoFolder") : QStringLiteral("PhotoFolder"), folder.toLocalFile());
}

QString App::freshFile(bool video) const
{
    const QString folder = this->folder(video);
    QDir().mkpath(folder);
    const QString base = folder + (video ? QStringLiteral("/Recording_") : QStringLiteral("/Screenshot_"))
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString ending = video ? QStringLiteral(".mp4") : QStringLiteral(".png");
    QString file = base + ending;
    for (int i = 2; QFileInfo::exists(file); ++i)
        file = base + QLatin1Char('_') + QString::number(i) + ending;
    return file;
}

QString App::suggestedFile() const
{
    return QUrl::fromLocalFile(freshFile(false)).toString();
}

bool App::write(const QImage &image, const QString &file, QString *why)
{
    QSaveFile out(file); // the old file stays until the new one is complete
    const QByteArray suffix = QFileInfo(file).suffix().toLower().toLatin1();
    if (out.open(QIODevice::WriteOnly) && image.save(&out, suffix.isEmpty() ? "png" : suffix.constData(), suffix == "png" || suffix.isEmpty() ? 60 : 92) && out.commit())
        return true;
    *why = out.error() ? out.errorString() : QStringLiteral("Unknown picture type \"%1\".").arg(QString::fromLatin1(suffix));
    return false;
}

QString App::save(Canvas *canvas, const QUrl &url)
{
    const QString file = url.isEmpty() ? freshFile(false) : url.toLocalFile();
    QString why;
    if (!write(canvas->result(), file, &why)) {
        notify(QStringLiteral("Could not save the picture"), why, {}, true);
        return {};
    }
    canvas->markSaved();
    return file;
}

// ---- Settings and messages

QVariant App::setting(const QString &key, const QVariant &fallback) const
{
    return KSharedConfig::openConfig()->group(QStringLiteral("General")).readEntry(key, fallback);
}

void App::setSetting(const QString &key, const QVariant &value)
{
    auto g = KSharedConfig::openConfig()->group(QStringLiteral("General"));
    g.writeEntry(key, value);
    g.syncNow();
}

void App::notify(const QString &title, const QString &text, const QString &file, bool problem)
{
    const QString s = QStringLiteral("org.freedesktop.Notifications");
    auto call = QDBusMessage::createMethodCall(s, QStringLiteral("/org/freedesktop/Notifications"), s, QStringLiteral("Notify"));
    QStringList actions;
    QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("io.github.obscuratea.yescap")}};
    if (!file.isEmpty()) {
        actions = {QStringLiteral("default"), QStringLiteral("Open"), QStringLiteral("copy"), QStringLiteral("Copy"), QStringLiteral("folder"), QStringLiteral("Show in folder")};
        if (file.endsWith(QLatin1String(".png")))
            hints[QStringLiteral("image-path")] = file;
    }
    call.setArguments({QStringLiteral("yescap"), 0u, problem ? QStringLiteral("dialog-error") : QStringLiteral("camera-photo"),
                       title, text.toHtmlEscaped(), actions, hints, problem ? 10000 : 6000});
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, file] {
        const QDBusPendingReply<uint> r = *w;
        if (!r.isError() && !file.isEmpty())
            m_notes[r.value()] = file;
        w->deleteLater();
    });
}

void App::notificationAction(uint id, const QString &action)
{
    const QString file = m_notes.value(id);
    if (file.isEmpty())
        return;
    if (action == QLatin1String("folder")) {
        KIO::highlightInFileManager({QUrl::fromLocalFile(file)});
    } else if (action == QLatin1String("copy")) {
        auto *data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(file)});
        if (file.endsWith(QLatin1String(".png")))
            data->setImageData(QImage(file));
        KSystemClipboard::instance()->setMimeData(data, QClipboard::Clipboard);
    } else if (file.endsWith(QLatin1String(".png"))) {
        open(QUrl::fromLocalFile(file));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(file));
    }
}

void App::notificationClosed(uint id, uint)
{
    // Closed comes right after an action, which may still be on its way.
    QTimer::singleShot(2000, this, [this, id] { m_notes.remove(id); });
}
