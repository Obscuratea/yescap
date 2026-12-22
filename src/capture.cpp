// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "capture.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

static Capture::Shot take(const QString &method, QVariantList args, QVariantMap options)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return {{}, QStringLiteral("Could not open a pipe.")};
    options[QStringLiteral("native-resolution")] = true;
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                               QStringLiteral("org.kde.KWin.ScreenShot2"), method);
    args << options << QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]));
    call.setArguments(args);
    QDBusPendingReply<QVariantMap> reply = QDBusConnection::sessionBus().asyncCall(call, 5000);
    call = {}; // drops our copy of the writing end
    args.clear();
    close(fds[1]);
    reply.waitForFinished();
    Capture::Shot shot;
    if (reply.isError()) {
        shot.error = reply.error().message();
    } else {
        const QVariantMap r = reply.value();
        QImage img(r.value(QStringLiteral("width")).toInt(), r.value(QStringLiteral("height")).toInt(), QImage::Format(r.value(QStringLiteral("format")).toUInt()));
        const qsizetype stride = r.value(QStringLiteral("stride")).toInt();
        if (img.isNull() || stride < img.width()) {
            shot.error = QStringLiteral("KWin sent no picture.");
        } else {
            QByteArray data(stride * img.height(), Qt::Uninitialized);
            qsizetype got = 0;
            while (got < data.size()) {
                pollfd p{fds[0], POLLIN, 0};
                if (poll(&p, 1, 3000) <= 0)
                    break;
                const ssize_t n = read(fds[0], data.data() + got, data.size() - got);
                if (n <= 0)
                    break;
                got += n;
            }
            if (got < data.size()) {
                shot.error = QStringLiteral("The picture from KWin was cut off.");
            } else {
                for (int y = 0; y < img.height(); ++y)
                    memcpy(img.scanLine(y), data.constData() + y * stride, std::min(stride, img.bytesPerLine()));
                shot.image = img;
            }
        }
    }
    close(fds[0]);
    return shot;
}

Capture::Shot Capture::workspace(bool cursor, bool withYescap)
{
    return take(QStringLiteral("CaptureWorkspace"), {}, {{QStringLiteral("include-cursor"), cursor}, {QStringLiteral("hide-caller-windows"), !withYescap}});
}

Capture::Shot Capture::window(const QString &uuid, bool cursor, bool decoration, bool shadow)
{
    return take(QStringLiteral("CaptureWindow"), {uuid}, {{QStringLiteral("include-cursor"), cursor},
        {QStringLiteral("include-decoration"), decoration}, {QStringLiteral("include-shadow"), shadow}});
}

Capture::Shot Capture::activeWindow(bool cursor)
{
    return take(QStringLiteral("CaptureActiveWindow"), {}, {{QStringLiteral("include-cursor"), cursor},
        {QStringLiteral("include-decoration"), true}, {QStringLiteral("include-shadow"), false}});
}
