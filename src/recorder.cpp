#include "recorder.h"
#include "zkde-screencast-client.h"
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <qpa/qplatformscreen_p.h>
#include <qpa/qplatformwindow_p.h>
#include <wayland-client.h>

struct Wl {
    static void global(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
    {
        auto *r = static_cast<Recorder *>(data);
        if (!qstrcmp(iface, zkde_screencast_unstable_v1_interface.name))
            r->m_cast = static_cast<zkde_screencast_unstable_v1 *>(wl_registry_bind(reg, name, &zkde_screencast_unstable_v1_interface, std::min(version, 6u)));
    }
    static void gone(void *, wl_registry *, uint32_t) {}
    static void closed(void *data, zkde_screencast_stream_unstable_v1 *)
    {
        // The recorded window was closed, or its screen went away: keep what we have.
        auto *r = static_cast<Recorder *>(data);
        QMetaObject::invokeMethod(r, &Recorder::stop, Qt::QueuedConnection);
    }
    static void created(void *data, zkde_screencast_stream_unstable_v1 *, uint32_t node)
    {
        auto *r = static_cast<Recorder *>(data);
        const QString target = r->m_serial ? QStringLiteral("target-object=%1").arg(r->m_serial) : QStringLiteral("path=%1").arg(node);
        QMetaObject::invokeMethod(r, [r, target] { r->start(target); }, Qt::QueuedConnection);
    }
    static void failed(void *data, zkde_screencast_stream_unstable_v1 *, const char *why)
    {
        auto *r = static_cast<Recorder *>(data);
        QMetaObject::invokeMethod(r, [r, s = QString::fromUtf8(why)] { r->fail(s); }, Qt::QueuedConnection);
    }
    static void serial(void *data, zkde_screencast_stream_unstable_v1 *, uint32_t hi, uint32_t lo)
    {
        static_cast<Recorder *>(data)->m_serial = quint64(hi) << 32 | lo;
    }
};
static const wl_registry_listener registryListener{Wl::global, Wl::gone};
static const zkde_screencast_stream_unstable_v1_listener streamListener{Wl::closed, Wl::created, Wl::failed, Wl::serial};

Recorder::Recorder(QObject *parent)
    : QObject(parent)
{
    if (auto *wl = qApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
        wl_registry_add_listener(wl_display_get_registry(wl->display()), &registryListener, this);
        wl_display_roundtrip(wl->display());
    }
    m_bus.setInterval(100);
    connect(&m_bus, &QTimer::timeout, this, &Recorder::poll);
    m_patience.setSingleShot(true);
    connect(&m_patience, &QTimer::timeout, this, [this] {
        if (m_state != Finishing)
            return fail(QStringLiteral("KWin did not start the recording."));
        // Written in pieces of a second, so what is there can be played.
        const QString file = m_options.file;
        cleanUp();
        setState(Idle);
        Q_EMIT finished(file);
    });
}

Recorder::~Recorder()
{
    if (m_pipeline)
        gst_element_set_state(m_pipeline, GST_STATE_NULL);
}

void Recorder::setState(State s)
{
    m_state = s;
    Q_EMIT stateChanged();
}

bool Recorder::prepare(const Options &o)
{
    if (m_state != Idle)
        return false;
    if (!m_cast) {
        Q_EMIT failed(QStringLiteral("KWin does not let yescap record. Reinstall it, then log out and in."));
        return false;
    }
    m_options = o;
    m_serial = 0;
    setState(Starting);
    m_patience.start(8000);
    return true;
}

void Recorder::watch(zkde_screencast_stream_unstable_v1 *stream)
{
    m_stream = stream;
    zkde_screencast_stream_unstable_v1_add_listener(stream, &streamListener, this);
    wl_display_flush(qApp->nativeInterface<QNativeInterface::QWaylandApplication>()->display());
}

static uint32_t pointer(bool cursor)
{
    return cursor ? ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_EMBEDDED : ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_HIDDEN;
}

void Recorder::area(const QRect &r, const Options &o)
{
    if (prepare(o))
        watch(zkde_screencast_unstable_v1_stream_region(m_cast, r.x(), r.y(), r.width(), r.height(), wl_fixed_from_int(0), pointer(o.cursor)));
}

void Recorder::window(const QString &uuid, const Options &o)
{
    if (prepare(o))
        watch(zkde_screencast_unstable_v1_stream_window(m_cast, uuid.toUtf8().constData(), pointer(o.cursor)));
}

void Recorder::screen(QScreen *screen, const Options &o)
{
    auto *native = screen ? screen->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
    if (native && prepare(o))
        watch(zkde_screencast_unstable_v1_stream_output(m_cast, native->output(), pointer(o.cursor)));
}

// What the PC plays. With Vox running, apps play into its virtual outputs, so all of those are recorded.
QStringList Recorder::soundSources()
{
    const auto run = [](const QStringList &args) {
        QProcess p;
        p.start(QStringLiteral("pactl"), args);
        p.waitForFinished(2000);
        return QString::fromUtf8(p.readAllStandardOutput());
    };
    const QString main = run({QStringLiteral("get-default-sink")}).trimmed();
    if (main.isEmpty())
        return {};
    const QString vox = QStringLiteral("vox_obscurus_");
    if (!main.startsWith(vox))
        return {main + QStringLiteral(".monitor")};
    QStringList out;
    const auto lines = run({QStringLiteral("list"), QStringLiteral("short"), QStringLiteral("sinks")}).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString name = line.section(QLatin1Char('\t'), 1, 1);
        if (name.startsWith(vox))
            out << name + QStringLiteral(".monitor");
    }
    return out;
}

void Recorder::start(const QString &target)
{
    if (m_state != Starting)
        return;
    static const int qp[] = {150, 110, 75};
    // The file name goes in as a property below, never as part of this text.
    QString p = QStringLiteral(
        "pipewiresrc name=video %1 do-timestamp=true keepalive-time=100 always-copy=false "
        "! queue max-size-buffers=8 max-size-bytes=0 max-size-time=0 "
        "! videorate ! capsfilter name=rate "
        // KWin labels its picture as gamma 2.2, and vapostproc would then change every colour. With the same
        // curve on both sides the values stay as they are on screen.
        "! capssetter name=label join=false ! vapostproc ! video/x-raw(memory:VAMemory),format=NV12,colorimetry=bt709 "
        "! vaav1enc rate-control=cqp qp=%2 key-int-max=%3 target-usage=4 ! av1parse "
        "! queue max-size-time=4000000000 max-size-bytes=0 max-size-buffers=0 ! mux. "
        "mp4mux name=mux fragment-duration=1000 fragment-mode=first-moov-then-finalise ! filesink name=file ")
        .arg(target).arg(qp[std::clamp(m_options.quality, 0, 2)]).arg(m_options.fps * 4);
    QStringList sources;
    if (m_options.sound)
        sources = soundSources();
    if (m_options.mic)
        sources << QStringLiteral("@DEFAULT_SOURCE@");
    if (!sources.isEmpty()) {
        p += QStringLiteral("audiomixer name=mix ! audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=2 "
                            "! opusenc bitrate=160000 ! queue max-size-time=4000000000 max-size-bytes=0 max-size-buffers=0 ! mux. ");
        for (int i = 0; i < sources.size(); ++i)
            p += QStringLiteral("pulsesrc name=sound%1 client-name=yescap ! audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=2 ! queue ! mix. ").arg(i);
    }
    GError *error = nullptr;
    m_pipeline = gst_parse_launch(p.toUtf8().constData(), &error);
    if (error) {
        const QString why = QString::fromUtf8(error->message);
        g_error_free(error);
        return fail(why);
    }
    const auto set = [this](const char *name, const char *property, const QString &value) {
        GstElement *e = gst_bin_get_by_name(GST_BIN(m_pipeline), name);
        g_object_set(e, property, value.toUtf8().constData(), nullptr);
        gst_object_unref(e);
    };
    set("file", "location", m_options.file);
    for (int i = 0; i < sources.size(); ++i)
        set(QStringLiteral("sound%1").arg(i).toLatin1().constData(), "device", sources[i]);
    // Any kind of memory, so frames stay on the graphics card.
    GstCaps *caps = gst_caps_new_simple("video/x-raw", "framerate", GST_TYPE_FRACTION, m_options.fps, 1, nullptr);
    gst_caps_set_features(caps, 0, gst_caps_features_new_any());
    GstElement *rate = gst_bin_get_by_name(GST_BIN(m_pipeline), "rate");
    g_object_set(rate, "caps", caps, nullptr);
    gst_object_unref(rate);
    gst_caps_unref(caps);
    GstCaps *label = gst_caps_new_simple("video/x-raw", "colorimetry", G_TYPE_STRING, "1:1:5:1", nullptr); // full range RGB, BT.709
    GstElement *setter = gst_bin_get_by_name(GST_BIN(m_pipeline), "label");
    g_object_set(setter, "caps", label, nullptr);
    gst_object_unref(setter);
    gst_caps_unref(label);

    if (gst_element_set_state(m_pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        poll();
        if (m_state != Idle)
            fail(QStringLiteral("The recording could not start."));
        return;
    }
    m_bus.start();
}

void Recorder::poll()
{
    if (!m_pipeline)
        return;
    GstBus *bus = gst_element_get_bus(m_pipeline);
    QString error;
    bool end = false;
    while (GstMessage *msg = gst_bus_pop(bus)) {
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR && error.isEmpty()) {
            GError *e = nullptr;
            gchar *detail = nullptr;
            gst_message_parse_error(msg, &e, &detail);
            error = QString::fromUtf8(e->message);
            qWarning("recording: %s (%s)", e->message, detail ? detail : "");
            g_error_free(e);
            g_free(detail);
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
            end = true;
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_STATE_CHANGED && GST_MESSAGE_SRC(msg) == GST_OBJECT(m_pipeline)) {
            GstState now;
            gst_message_parse_state_changed(msg, nullptr, &now, nullptr);
            if (now == GST_STATE_PLAYING && m_state == Starting) {
                m_patience.stop();
                setState(Recording);
            }
        }
        gst_message_unref(msg);
    }
    gst_object_unref(bus);
    if (!error.isEmpty() && m_state == Starting)
        return fail(error);
    // When the recorded window closes the feed breaks off. The rest of the pipeline can still finish the file.
    if (!error.isEmpty() && m_state == Recording)
        stop();
    if (end) {
        const QString file = m_options.file;
        cleanUp();
        setState(Idle);
        Q_EMIT finished(file);
    }
}

void Recorder::stop()
{
    if (m_state == Starting) {
        const QString file = m_options.file;
        cleanUp();
        QFile::remove(file);
        setState(Idle);
    } else if (m_state == Recording) {
        setState(Finishing);
        m_patience.start(10000);
        gst_element_send_event(m_pipeline, gst_event_new_eos());
    }
}

void Recorder::fail(const QString &why)
{
    if (m_state == Idle)
        return;
    cleanUp();
    setState(Idle);
    Q_EMIT failed(why);
}

void Recorder::cleanUp()
{
    m_bus.stop();
    m_patience.stop();
    if (m_pipeline) {
        gst_element_set_state(m_pipeline, GST_STATE_NULL);
        gst_object_unref(m_pipeline);
        m_pipeline = nullptr;
    }
    if (m_stream) {
        zkde_screencast_stream_unstable_v1_close(m_stream);
        m_stream = nullptr;
    }
}
