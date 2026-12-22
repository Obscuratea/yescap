// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "canvas.h"
#include "recorder.h"
#include <KConfigGroup>
#include <QImage>
#include <QKeySequence>
#include <QObject>
#include <QRect>
#include <QUrl>
#include <QVariant>


class QAction;
class QNetworkAccessManager;
class QSystemTrayIcon;
class QTimer;
namespace TaskManager { class WindowTasksModel; class VirtualDesktopInfo; }

// Everything behind the windows: taking, saving and copying pictures, shortcuts, recordings.
class App : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.obscuratea.yescap")
    Q_PROPERTY(bool overlayOpen READ overlayOpen NOTIFY overlayChanged)
    Q_PROPERTY(int serial READ serial NOTIFY overlayChanged)
    Q_PROPERTY(QString mode MEMBER m_mode NOTIFY modeChanged)    // area, window, screen
    Q_PROPERTY(bool video MEMBER m_video NOTIFY modeChanged)
    Q_PROPERTY(QList<QObject *> screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY overlayChanged) // topmost first
    Q_PROPERTY(bool recording READ recording NOTIFY recordingStateChanged)
    Q_PROPERTY(QRect recordRect MEMBER m_recordArea NOTIFY recordingStateChanged)
    Q_PROPERTY(int countdown MEMBER m_countdown NOTIFY countdownChanged)
    Q_PROPERTY(QUrl picturesFolder READ picturesFolder CONSTANT)
    Q_PROPERTY(QVariantList codecs READ codecs CONSTANT)              // {id, name, hardware}, best first
    Q_PROPERTY(QVariantList languages READ languages NOTIFY languagesChanged) // {code, name, installed, on}
    Q_PROPERTY(QString downloading READ downloading NOTIFY languagesChanged)   // code of the language on its way
    Q_PROPERTY(QVariantList shortcuts READ shortcuts NOTIFY shortcutsChanged)  // {text, keys}
    Q_PROPERTY(bool keysTaken READ keysTaken NOTIFY shortcutsChanged)  // some of our shortcuts belong to another program
    Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
public:
    explicit App(QObject *parent = nullptr);
    void registerKeys();
    int handle(const QStringList &args, const QString &dir); // command line, also from a second start

    bool overlayOpen() const { return m_open; }
    int serial() const { return m_serial; }
    QList<QObject *> screens() const;
    QVariantList windows() const { return m_windows; }
    bool recording() const { return m_recorder.active(); }
    QUrl picturesFolder() const;

    Q_INVOKABLE void begin(const QString &mode, bool video);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void leaveTo(const QString &window); // close the overlay, then open "editor" or "settings"
    Q_INVOKABLE void beginLater(int seconds);
    // what: edit, copy or save
    Q_INVOKABLE void takeArea(const QRectF &area, const QString &what);
    Q_INVOKABLE void takeWindow(const QString &uuid, const QString &what);
    Q_INVOKABLE void takeEverything(const QString &what);
    Q_INVOKABLE void recordArea(const QRectF &area);
    Q_INVOKABLE void recordWindow(const QString &uuid);
    Q_INVOKABLE void recordScreen(const QString &name);

    Q_INVOKABLE bool load(Canvas *canvas, int key);
    Q_INVOKABLE void open(const QUrl &file);
    Q_INVOKABLE bool openFromClipboard();
    Q_INVOKABLE void copy(Canvas *canvas);
    Q_INVOKABLE void copyText(const QString &text);
    // An empty file name picks one in Pictures/Screenshots. Returns the file name, or nothing on failure.
    Q_INVOKABLE QString save(Canvas *canvas, const QUrl &file = {});
    Q_INVOKABLE QString suggestedFile() const;

    QVariantList codecs() const;
    QVariantList languages() const;
    QString downloading() const { return m_downloading; }
    QVariantList shortcuts() const;
    bool keysTaken() const { return m_keysTaken; }
    bool autostart() const { return m_autostart; }
    void setAutostart(bool on);
    QString version() const { return QStringLiteral(YESCAP_VERSION); }
    Q_INVOKABLE void useLanguage(const QString &code, bool on); // downloads it first if needed
    Q_INVOKABLE void takeKeys();        // take our shortcuts from whoever has them
    Q_INVOKABLE void openKeySettings();
    Q_INVOKABLE QString folder(bool video) const;
    Q_INVOKABLE void setFolder(bool video, const QUrl &folder);

    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &fallback) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);

public Q_SLOTS: // also on D-Bus, for yesbar
    Q_SCRIPTABLE void stopRecording() { m_recorder.stop(); }
    Q_SCRIPTABLE qlonglong recordingSince() const { return m_since; } // ms since 1970, 0 when idle

Q_SIGNALS:
    void overlayChanged();
    void modeChanged();
    void screensChanged();
    void recordingStateChanged();
    void countdownChanged();
    void editorWanted(int key);  // key 0: empty
    void settingsWanted();
    void languagesChanged();
    void shortcutsChanged();
    void autostartChanged();
    Q_SCRIPTABLE void recordingChanged(qlonglong since);

private Q_SLOTS:
    void notificationAction(uint id, const QString &action);
    void notificationClosed(uint id, uint reason);

private:
    void addKey(const QString &id, const QString &text, const QList<QKeySequence> &keys, std::function<void()> run);
    void toggleRecording(const QString &mode);
    void deliver(const QImage &image, const QString &what);
    void edit(const QImage &image);
    void readWindows();
    void close();
    void stopCountdown();
    QImage cropped(const QRectF &area) const;
    Recorder::Options recordOptions() const;
    QString freshFile(bool video) const;
    void updateTray();
    static bool write(const QImage &image, const QString &file, QString *why);
    void notify(const QString &title, const QString &text, const QString &file, bool problem = false);
    static void copyImage(const QImage &image);

    Recorder m_recorder;
    TaskManager::WindowTasksModel *m_tasks;
    TaskManager::VirtualDesktopInfo *m_desktops;
    bool m_open = false, m_video = false;
    int m_serial = 0, m_nextKey = 1, m_countdown = 0;
    QTimer *m_counter;
    qint64 m_since = 0;
    QString m_mode = QStringLiteral("area");
    QRect m_recordArea;
    QVariantList m_windows;
    QHash<int, QImage> m_pending;
    struct Key { QAction *action; QList<QKeySequence> wanted; };
    QList<Key> m_keys;
    bool m_keysTaken = false, m_autostart = false;
    QString m_downloading;
    QNetworkAccessManager *m_net = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QHash<uint, QString> m_notes; // notification id -> file
};
