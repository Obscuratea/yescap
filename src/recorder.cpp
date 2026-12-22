// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recorder.h"
#include "zkde-screencast-client.h"
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <qpa/qplatformscreen_p.h>
#include <qpa/qplatformwindow_p.h>
#include <fcntl.h>
#include <unistd.h>
#include <va/va.h>
#include <va/va_drm.h>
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
        if (m_problem.isEmpty())
            m_problem = QStringLiteral("The end of the video could not be written.");
        finish();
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
    m_problem.clear();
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

static bool have(const char *element)
{
    GstElementFactory *f = gst_element_factory_find(element);
    if (f)
        gst_object_unref(f);
    return f;
}

// GStreamer only lists the graphics card's encoders that its driver offers.
// AV1 is smallest; H.264 comes before HEVC because it plays everywhere, browsers and chat apps included.
const QList<Recorder::Codec> &Recorder::codecs()
{
    static const QList<Codec> found = [] {
        const struct { const char *id, *name; bool hardware; QList<const char *> elements; } all[] = {
            {"av1", "AV1", true, {"vaav1enc", "vaav1lpenc", "nvav1enc"}},
            {"h264", "H.264", true, {"vah264enc", "vah264lpenc", "nvh264enc"}},
            {"hevc", "HEVC", true, {"vah265enc", "vah265lpenc", "nvh265enc"}},
            {"h264", "H.264", false, {"x264enc", "openh264enc"}},
        };
        // For trying out other encoders: YESCAP_ENCODERS=x264enc,vah265enc
        const QStringList only = qEnvironmentVariable("YESCAP_ENCODERS").split(QLatin1Char(','), Qt::SkipEmptyParts);
        QList<Codec> out;
        for (const auto &c : all) {
            const QString id = QString::fromLatin1(c.id);
            if (std::any_of(out.begin(), out.end(), [&](const Codec &o) { return o.id == id; }))
                continue;
            for (const char *e : c.elements) {
                if ((only.isEmpty() || only.contains(QLatin1String(e))) && have(e)) {
                    out << Codec{id, QString::fromLatin1(c.name), QString::fromLatin1(e), c.hardware};
                    break;
                }
            }
        }
        return out;
    }();
    return found;
}

Recorder::Codec Recorder::choose(const QString &id)
{
    for (const Codec &c : codecs()) {
        if (c.id == id)
            return c;
    }
    return codecs().isEmpty() ? Codec{} : codecs().first();
}

// The smallest and largest picture an encoder takes: up to 4096 wide for most H.264 ones, for example.
static void limits(const QString &element, QSize *least, QSize *most)
{
    *least = QSize(2, 2);
    *most = QSize(1 << 15, 1 << 15);
    GstElementFactory *f = gst_element_factory_find(element.toLatin1().constData());
    if (!f)
        return;
    for (const GList *t = gst_element_factory_get_static_pad_templates(f); t; t = t->next) {
        auto *pad = static_cast<GstStaticPadTemplate *>(t->data);
        if (pad->direction != GST_PAD_SINK)
            continue;
        GstCaps *caps = gst_static_pad_template_get_caps(pad);
        for (guint i = 0; i < gst_caps_get_size(caps); ++i) {
            const auto range = [&](const char *field, int *low, int *high) {
                const GValue *v = gst_structure_get_value(gst_caps_get_structure(caps, i), field);
                if (v && GST_VALUE_HOLDS_INT_RANGE(v)) {
                    *low = std::max(*low, gst_value_get_int_range_min(v));
                    *high = std::min(*high, gst_value_get_int_range_max(v));
                }
            };
            range("width", &least->rwidth(), &most->rwidth());
            range("height", &least->rheight(), &most->rheight());
        }
        gst_caps_unref(caps);
    }
    gst_object_unref(f);
}

// AV1 encoders round the size up, and unlike H.264 and HEVC they don't note how much of it is real.
// The extra columns then show up as a green strip. The driver knows its rounding: 8 x 2 on an RX 9070, 64 x 16 on RDNA 3.
QSize Recorder::step(const Codec &codec)
{
    if (codec.id != QLatin1String("av1") || !codec.element.startsWith(QLatin1String("va")))
        return QSize(2, 2);
    static const QSize found = [&] {
        QSize out(8, 2);
        QByteArray path = "/dev/dri/renderD128";
        if (GstElement *e = gst_element_factory_make(codec.element.toLatin1().constData(), nullptr)) {
            gchar *device = nullptr;
            g_object_get(e, "device-path", &device, nullptr);
            if (device)
                path = device;
            g_free(device);
            gst_object_unref(e);
        }
        const int fd = open(path.constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            return out;
        VADisplay va = vaGetDisplayDRM(fd);
        int major, minor;
        if (va && vaInitialize(va, &major, &minor) == VA_STATUS_SUCCESS) {
            VAConfigID config;
            const auto entry = codec.element == QLatin1String("vaav1lpenc") ? VAEntrypointEncSliceLP : VAEntrypointEncSlice;
            if (vaCreateConfig(va, VAProfileAV1Profile0, entry, nullptr, 0, &config) == VA_STATUS_SUCCESS) {
                unsigned count = 0;
                vaQuerySurfaceAttributes(va, config, nullptr, &count);
                QList<VASurfaceAttrib> list(count);
                if (count && vaQuerySurfaceAttributes(va, config, list.data(), &count) == VA_STATUS_SUCCESS) {
                    for (const VASurfaceAttrib &a : std::as_const(list)) {
                        if (a.type != VASurfaceAttribAlignmentSize)
                            continue;
                        VASurfaceAttribAlignmentStruct align;
                        align.value = uint32_t(a.value.value.i);
                        out = QSize(std::max(2, 1 << align.bits.log2_width_alignment), std::max(2, 1 << align.bits.log2_height_alignment));
                    }
                }
                vaDestroyConfig(va, config);
            }
            vaTerminate(va);
        }
        close(fd);
        return out;
    }();
    return found;
}

namespace {
struct Fit { QSize least, most, step; GstElement *filter; };
}

// The first picture's size decides the video's size: rounded up for the encoder, or scaled down if it is too large.
// The converter adds black borders for the difference. Later sizes (a window being resized) are fitted into the same one.
static GstPadProbeReturn fitSize(GstPad *, GstPadProbeInfo *info, gpointer data)
{
    GstEvent *event = GST_PAD_PROBE_INFO_EVENT(info);
    if (GST_EVENT_TYPE(event) != GST_EVENT_CAPS)
        return GST_PAD_PROBE_OK;
    const auto *fit = static_cast<const Fit *>(data);
    GstCaps *in = nullptr;
    gst_event_parse_caps(event, &in);
    QSize size;
    const GstStructure *s = gst_caps_get_structure(in, 0);
    if (!gst_structure_get_int(s, "width", &size.rwidth()) || !gst_structure_get_int(s, "height", &size.rheight()))
        return GST_PAD_PROBE_OK;
    const auto up = [](int v, int step) { return (v + step - 1) / step * step; };
    if (size.width() > fit->most.width() || size.height() > fit->most.height()) {
        size.scale(fit->most, Qt::KeepAspectRatio);
        size = QSize(size.width() / fit->step.width() * fit->step.width(), size.height() / fit->step.height() * fit->step.height());
    } else {
        size = QSize(std::min(up(std::max(size.width(), fit->least.width()), fit->step.width()), fit->most.width()),
                     std::min(up(std::max(size.height(), fit->least.height()), fit->step.height()), fit->most.height()));
    }
    GstCaps *out = nullptr;
    g_object_get(fit->filter, "caps", &out, nullptr);
    out = gst_caps_make_writable(out);
    gst_caps_set_simple(out, "width", G_TYPE_INT, size.width(), "height", G_TYPE_INT, size.height(),
                        "pixel-aspect-ratio", GST_TYPE_FRACTION, 1, 1, nullptr); // square pixels: borders, not stretching
    g_object_set(fit->filter, "caps", out, nullptr);
    gst_caps_unref(out);
    return GST_PAD_PROBE_REMOVE;
}

// Encoders differ in what they call things, so set whichever of these options this one has.
static void tune(GstElement *encoder, const Recorder::Codec &codec, int quality, int fps)
{
    const int q = std::clamp(quality, 0, 2);
    const bool av1 = codec.id == QLatin1String("av1");
    const QByteArray qp = QByteArray::number((av1 ? QList<int>{150, 110, 75} : QList<int>{30, 25, 20})[q]);
    const auto set = [encoder](const char *name, const QByteArray &value) {
        if (g_object_class_find_property(G_OBJECT_GET_CLASS(encoder), name))
            gst_util_set_object_arg(G_OBJECT(encoder), name, value.constData());
    };
    const QByteArray keys = QByteArray::number(fps * 4);
    set("key-int-max", keys);
    if (codec.element == QLatin1String("x264enc")) {
        set("pass", "qual");
        set("quantizer", (QList<QByteArray>{"28", "23", "18"})[q]);
        set("speed-preset", "veryfast");
        return;
    }
    if (codec.element == QLatin1String("openh264enc")) {
        set("rate-control", "quality");
        set("bitrate", (QList<QByteArray>{"6000000", "12000000", "25000000"})[q]);
        set("gop-size", keys);
        set("usage-type", "screen");
        set("multi-thread", "0");
        return;
    }
    if (codec.element.startsWith(QLatin1String("nv"))) {
        set("rc-mode", "constqp");
        set("rate-control", "constqp");
        set("qp-const", qp);
        set("gop-size", keys);
    } else {
        set("rate-control", "cqp");
        set("target-usage", "4");
    }
    for (const char *name : {"qp", "qpi", "qpp", "qpb", "qp-i", "qp-p", "qp-b"})
        set(name, qp);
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
    const Codec codec = choose(m_options.codec);
    if (codec.element.isEmpty())
        return fail(QStringLiteral("No video encoder was found. Install the GStreamer plugins for your graphics card, or x264 (gst-plugins-ugly)."));
    // On AMD and Intel the frames stay on the graphics card until they are encoded. Otherwise they come by way of memory.
    const bool va = have("vapostproc") && !codec.element.startsWith(QLatin1String("nv")) && qEnvironmentVariableIsEmpty("YESCAP_NO_VA");
    const QString convert = !va ? QStringLiteral("videoconvertscale n-threads=4 add-borders=true ! capsfilter name=size caps=\"video/x-raw,format=(string){NV12,I420},colorimetry=bt709\"")
        // Two steps, because the driver leaves borders at zero: that is black in RGB, but green in NV12.
        : QStringLiteral("vapostproc add-borders=true ! capsfilter name=size caps=\"video/x-raw(memory:VAMemory),format=BGRx,colorimetry=1:1:5:1\" ! vapostproc ! ")
            + (codec.hardware ? QStringLiteral("video/x-raw(memory:VAMemory),format=NV12,colorimetry=bt709") : QStringLiteral("video/x-raw,format=NV12,colorimetry=bt709 ! videoconvert"));
    const QString parse = codec.id == QLatin1String("av1") ? QStringLiteral("av1parse") : codec.id == QLatin1String("hevc") ? QStringLiteral("h265parse") : QStringLiteral("h264parse");
    // The file name goes in as a property below, never as part of this text.
    // PipeWire's own clock stumbles when a window changes size, and then no pictures arrive, so it isn't used.
    QString p = QStringLiteral(
        "pipewiresrc name=video %1 provide-clock=false do-timestamp=true keepalive-time=100 always-copy=false "
        "! queue max-size-buffers=8 max-size-bytes=0 max-size-time=0 "
        "! videorate ! capsfilter name=rate "
        // KWin labels its picture as gamma 2.2, and the converter would then change every colour. With the same
        // curve on both sides the values stay as they are on screen.
        "! capssetter name=label join=false ! %2 ! queue max-size-buffers=8 max-size-bytes=0 max-size-time=0 ! %3 name=encoder ! %4 "
        "! queue max-size-time=4000000000 max-size-bytes=0 max-size-buffers=0 ! mux. "
        "mp4mux name=mux fragment-duration=1000 fragment-mode=first-moov-then-finalise ! filesink name=file ")
        .arg(target, convert, codec.element, parse);
    QStringList sources;
    if (m_options.sound)
        sources = soundSources();
    m_micSource = m_options.mic ? sources.size() : -1;
    m_peaks.clear();
    if (m_options.mic)
        sources << QStringLiteral("@DEFAULT_SOURCE@");
    if (!sources.isEmpty()) {
        p += QStringLiteral("audiomixer name=mix ! audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=2 "
                            "! %1 ! queue max-size-time=4000000000 max-size-bytes=0 max-size-buffers=0 ! mux. ")
            // H.264 is chosen to play anywhere, and Opus sound in an MP4 does not.
            .arg(codec.id == QLatin1String("h264") && have("avenc_aac") ? QStringLiteral("avenc_aac bitrate=192000 ! aacparse") : QStringLiteral("opusenc bitrate=160000"));
        for (int i = 0; i < sources.size(); ++i)
            p += QStringLiteral("pulsesrc name=sound%1 client-name=yescap ! audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=2 ! level name=level%1 interval=200000000 ! queue ! mix. ").arg(i);
        m_peaks.fill(-1000, sources.size());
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
    GstElement *encoder = gst_bin_get_by_name(GST_BIN(m_pipeline), "encoder");
    tune(encoder, codec, m_options.quality, m_options.fps);
    gst_object_unref(encoder);
    // Any kind of memory, so frames stay on the graphics card.
    GstCaps *caps = gst_caps_new_simple("video/x-raw", "framerate", GST_TYPE_FRACTION, m_options.fps, 1, nullptr);
    gst_caps_set_features(caps, 0, gst_caps_features_new_any());
    GstElement *rate = gst_bin_get_by_name(GST_BIN(m_pipeline), "rate");
    g_object_set(rate, "caps", caps, nullptr);
    gst_object_unref(rate);
    gst_caps_unref(caps);
    GstCaps *label = gst_caps_new_simple("video/x-raw", "colorimetry", G_TYPE_STRING, "1:1:5:1", // full range RGB, BT.709
        "pixel-aspect-ratio", GST_TYPE_FRACTION, 1, 1, nullptr); // PipeWire leaves this out, and then pictures get stretched
    GstElement *setter = gst_bin_get_by_name(GST_BIN(m_pipeline), "label");
    g_object_set(setter, "caps", label, nullptr);
    auto *fit = new Fit;
    limits(codec.element, &fit->least, &fit->most);
    fit->step = step(codec);
    fit->filter = gst_bin_get_by_name(GST_BIN(m_pipeline), "size");
    GstPad *pad = gst_element_get_static_pad(setter, "sink");
    gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM, fitSize, fit, [](gpointer d) {
        gst_object_unref(static_cast<Fit *>(d)->filter);
        delete static_cast<Fit *>(d);
    });
    gst_object_unref(pad);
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
            // The feed itself breaking off is how a closed window looks. Anything else, like a full disk, is a problem.
            if (m_state != Starting && m_problem.isEmpty() && qstrcmp(GST_MESSAGE_SRC_NAME(msg), "video") != 0)
                m_problem = error;
            qWarning("recording: %s (%s)", e->message, detail ? detail : "");
            g_error_free(e);
            g_free(detail);
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ELEMENT && gst_message_has_name(msg, "level")) {
            const int source = QByteArray(GST_MESSAGE_SRC_NAME(msg)).mid(5).toInt();
            const GValue *list = gst_structure_get_value(gst_message_get_structure(msg), "peak");
            G_GNUC_BEGIN_IGNORE_DEPRECATIONS
            auto *peaks = list ? static_cast<GValueArray *>(g_value_get_boxed(list)) : nullptr;
            for (guint i = 0; peaks && source < m_peaks.size() && i < peaks->n_values; ++i)
                m_peaks[source] = std::max(m_peaks[source], g_value_get_double(g_value_array_get_nth(peaks, i)));
            G_GNUC_END_IGNORE_DEPRECATIONS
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
    if (end)
        finish();
}

void Recorder::finish()
{
    const QString file = m_options.file, silent = silence(), problem = m_problem;
    cleanUp();
    setState(Idle);
    if (QFileInfo(file).size() > 0) {
        Q_EMIT finished(file, silent, problem);
    } else {
        QFile::remove(file);
        Q_EMIT failed(problem.isEmpty() ? QStringLiteral("Nothing was recorded.") : problem);
    }
}

QString Recorder::silence() const
{
    double pc = -1000;
    for (int i = 0; i < m_peaks.size(); ++i) {
        if (i != m_micSource)
            pc = std::max(pc, m_peaks[i]);
    }
    QStringList out;
    if (m_options.sound && pc < -80)
        out << QStringLiteral("No PC sound was playing.");
    if (m_micSource >= 0 && m_peaks.value(m_micSource, -1000) < -80)
        out << QStringLiteral("Your microphone was silent, it may be muted.");
    return out.join(QLatin1Char(' '));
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
    const bool begun = m_state != Starting;
    cleanUp();
    if (!begun)
        QFile::remove(m_options.file); // empty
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
