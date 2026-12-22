// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QList>
#include <QObject>
#include <QRect>
#include <QScreen>
#include <QTimer>
#include <gst/gst.h>

struct zkde_screencast_unstable_v1;
struct zkde_screencast_stream_unstable_v1;

// Records an area, a window or a screen: KWin's PipeWire feed, AV1 on the graphics card, Opus sound, MP4.
class Recorder : public QObject
{
    Q_OBJECT
public:
    struct Options {
        QString file;
        QString codec;   // av1, hevc, h264; anything else: the best there is
        int fps = 60;
        int quality = 1; // 0 small, 1 high, 2 best
        bool sound = true, mic = false, cursor = true;
    };
    struct Codec { QString id, name, element; bool hardware; };
    static const QList<Codec> &codecs(); // what this PC can record, best first
    static Codec choose(const QString &id);
    static QSize step(const Codec &codec); // widths and heights must be multiples of this
    enum State { Idle, Starting, Recording, Finishing };

    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;
    State state() const { return m_state; }
    bool active() const { return m_state != Idle; }
    void area(const QRect &rect, const Options &o);
    void window(const QString &uuid, const Options &o);
    void screen(QScreen *screen, const Options &o);
    void stop();

Q_SIGNALS:
    void stateChanged();
    // silent: what made no sound at all, in words. problem: why it ended early, if something went wrong.
    void finished(const QString &file, const QString &silent, const QString &problem);
    void failed(const QString &why);

private:
    bool prepare(const Options &o);
    void watch(zkde_screencast_stream_unstable_v1 *stream);
    void start(const QString &target);
    void poll();
    void fail(const QString &why);
    void cleanUp();
    void setState(State s);
    static QStringList soundSources();

    zkde_screencast_unstable_v1 *m_cast = nullptr;
    zkde_screencast_stream_unstable_v1 *m_stream = nullptr;
    GstElement *m_pipeline = nullptr;
    Options m_options;
    State m_state = Idle;
    QString m_problem;      // what broke while recording
    void finish();
    QString silence() const;
    quint64 m_serial = 0;
    QList<double> m_peaks;  // loudest moment of each sound source, in dB
    int m_micSource = -1;
    QTimer m_bus, m_patience;
    friend struct Wl;
};
