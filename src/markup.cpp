// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "markup.h"
#include <QFont>
#include <QFontMetricsF>
#include <QLineF>
#include <cmath>

QFont Mark::font(qreal size)
{
    QFont f(QStringLiteral("Noto Sans"));
    f.setPixelSize(std::max(4, qRound(size)));
    f.setWeight(QFont::DemiBold);
    return f;
}

static QSizeF textSize(const Mark &m)
{
    const QFontMetricsF fm(Mark::font(m.fontSize));
    qreal w = 0;
    const auto lines = m.text.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        w = std::max(w, fm.horizontalAdvance(line));
    return QSizeF(std::max(w, 4.0), fm.lineSpacing() * lines.size());
}

QRectF Mark::box() const
{
    if (points.isEmpty())
        return {};
    if (kind == Text)
        return QRectF(points[0], textSize(*this));
    if (kind == Number)
        return QRectF(points[0] - QPointF(width / 2, width / 2), QSizeF(width, width));
    QPointF a = points[0], b = a;
    for (const QPointF &p : points) {
        a = QPointF(std::min(a.x(), p.x()), std::min(a.y(), p.y()));
        b = QPointF(std::max(b.x(), p.x()), std::max(b.y(), p.y()));
    }
    return QRectF(a, b);
}

QRectF Mark::bounds() const
{
    qreal grow = 2;
    if (kind == Arrow)
        grow += width * 3 + 8;
    else if (kind == Text)
        grow += fontSize * 0.4;
    else if (!(isRedaction() && !brush) && kind != Spotlight)
        grow += width;
    if (shadow && !isRedaction() && kind != Highlight && kind != Spotlight)
        grow += 14;
    return box().adjusted(-grow, -grow, grow, grow);
}

static QPainterPath smooth(const QVector<QPointF> &pts)
{
    QPainterPath path;
    if (pts.isEmpty())
        return path;
    path.moveTo(pts[0]);
    if (pts.size() < 3) {
        path.lineTo(pts.last() + (pts.size() == 1 || pts[0] == pts.last() ? QPointF(0.01, 0) : QPointF()));
        return path;
    }
    for (int i = 1; i + 1 < pts.size(); ++i)
        path.quadTo(pts[i], (pts[i] + pts[i + 1]) / 2);
    path.lineTo(pts.last());
    return path;
}

static QPainterPath thick(const QPainterPath &line, qreal width)
{
    QPainterPathStroker s;
    s.setWidth(width);
    s.setCapStyle(Qt::RoundCap);
    s.setJoinStyle(Qt::RoundJoin);
    auto out = s.createStroke(line);
    out.setFillRule(Qt::WindingFill);
    return out;
}

QPainterPath Mark::shape() const
{
    if (brush)
        return thick(smooth(points), width);
    QPainterPath p;
    p.addRect(box());
    return p;
}

bool Mark::hit(QPointF at, qreal slack) const
{
    if (points.isEmpty() || !bounds().adjusted(-slack, -slack, slack, slack).contains(at))
        return false;
    if (kind == Text || kind == Number || (isRedaction() && !brush))
        return box().adjusted(-slack, -slack, slack, slack).contains(at);
    if (isStroke())
        return thick(smooth(points), width + 2 * slack).contains(at);
    QPainterPath p;
    if (isLine()) {
        p.moveTo(points[0]);
        p.lineTo(points.last());
        return thick(p, width + 2 * slack).contains(at);
    }
    kind == Ellipse ? p.addEllipse(box()) : p.addRect(box());
    if (fill != Outline && kind != Spotlight && p.contains(at))
        return true;
    return thick(p, (kind == Spotlight ? 2 : width) + 2 * slack).contains(at);
}

// Three box passes come very close to a Gaussian.
static void boxBlur(QImage &img, int r)
{
    if (r < 1 || img.isNull())
        return;
    const int w = img.width(), h = img.height();
    QVector<QRgb> line(std::max(w, h));
    const auto pass = [&](auto at, int n) {
        for (int i = 0; i < n; ++i)
            line[i] = *at(i);
        int sum[4] = {0, 0, 0, 0};
        const auto add = [&](QRgb c, int s) {
            sum[0] += s * int(c & 255); sum[1] += s * int((c >> 8) & 255);
            sum[2] += s * int((c >> 16) & 255); sum[3] += s * int(c >> 24);
        };
        const int d = 2 * r + 1;
        for (int i = -r; i <= r; ++i)
            add(line[std::clamp(i, 0, n - 1)], 1);
        for (int i = 0; i < n; ++i) {
            *at(i) = QRgb((sum[0] / d) | (sum[1] / d) << 8 | (sum[2] / d) << 16 | uint(sum[3] / d) << 24);
            add(line[std::min(i + r + 1, n - 1)], 1);
            add(line[std::max(i - r, 0)], -1);
        }
    };
    const qsizetype stride = img.bytesPerLine() / 4;
    auto *bits = reinterpret_cast<QRgb *>(img.bits());
    for (int k = 0; k < 3; ++k) {
        for (int y = 0; y < h; ++y)
            pass([&](int i) { return bits + y * stride + i; }, w);
        for (int x = 0; x < w; ++x)
            pass([&](int i) { return bits + i * stride + x; }, h);
    }
}

static void redact(QPainter &p, const Mark &m, const QImage &under)
{
    const QPainterPath shape = m.shape();
    QRect r = shape.boundingRect().toAlignedRect() & under.rect();
    if (r.isEmpty())
        return;
    p.save();
    p.setClipPath(shape, Qt::IntersectClip);
    const int s = std::max(2, qRound(m.strength));
    if (m.kind == Mark::Pixelate) {
        // Blocks sit on a fixed grid, so they don't shimmer while the box is dragged.
        const int x0 = r.left() / s * s, y0 = r.top() / s * s;
        const int nx = (r.right() - x0) / s + 1, ny = (r.bottom() - y0) / s + 1;
        QImage small(nx, ny, QImage::Format_RGB32);
        const QImage src = under.format() == QImage::Format_RGB32 || under.format() == QImage::Format_ARGB32_Premultiplied
            ? under : under.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int by = 0; by < ny; ++by) {
            for (int bx = 0; bx < nx; ++bx) {
                quint64 cr = 0, cg = 0, cb = 0, n = 0;
                const int xe = std::min(x0 + (bx + 1) * s, src.width()), ye = std::min(y0 + (by + 1) * s, src.height());
                for (int y = y0 + by * s; y < ye; ++y) {
                    const auto *row = reinterpret_cast<const QRgb *>(src.constScanLine(y));
                    for (int x = x0 + bx * s; x < xe; ++x, ++n) {
                        cr += qRed(row[x]); cg += qGreen(row[x]); cb += qBlue(row[x]);
                    }
                }
                n = std::max<quint64>(n, 1);
                small.setPixel(bx, by, qRgb(cr / n, cg / n, cb / n));
            }
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(x0, y0, nx * s, ny * s), small);
    } else {
        const int f = std::max(1, s / 6), pad = s * 2;
        const QRect wide = r.adjusted(-pad, -pad, pad, pad) & under.rect();
        QImage img = under.copy(wide).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        img = img.scaled(std::max(1, wide.width() / f), std::max(1, wide.height() / f), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        boxBlur(img, std::max(1, s / f / 2));
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF(wide), img);
    }
    p.restore();
}

static QColor contrast(const QColor &c)
{
    return qGray(c.rgb()) > 140 ? QColor(0x11, 0x11, 0x1b) : QColor(Qt::white);
}

static void paintPlain(QPainter &p, const Mark &m)
{
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(m.color, m.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QRectF box = m.box();
    switch (m.kind) {
    case Mark::Pen:
        p.strokePath(smooth(m.points), pen);
        break;
    case Mark::Line:
        p.setPen(pen);
        p.drawLine(m.points[0], m.points.last());
        break;
    case Mark::Arrow: {
        const QLineF line(m.points[0], m.points.last());
        const qreal len = line.length();
        if (len < 1)
            break;
        const qreal head = std::min(len, m.width * 3.4 + 8), half = head * 0.52;
        const QPointF dir = (line.p2() - line.p1()) / len, side(-dir.y(), dir.x());
        const QPointF neck = line.p2() - dir * head * 0.82, back = line.p2() - dir * head;
        // One tapered shape: thin at the tail, full width at the head.
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        path.moveTo(line.p1() + side * m.width * 0.22);
        path.lineTo(neck + side * m.width * 0.5);
        path.lineTo(back + side * half);
        path.lineTo(line.p2());
        path.lineTo(back - side * half);
        path.lineTo(neck - side * m.width * 0.5);
        path.lineTo(line.p1() - side * m.width * 0.22);
        path.closeSubpath();
        p.setBrush(m.color);
        p.setPen(QPen(m.color, std::min(m.width * 0.5, 4.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        break;
    }
    case Mark::Box:
    case Mark::Ellipse: {
        QColor fill = m.color;
        fill.setAlphaF(m.fill == Mark::Tint ? 0.25f : 1.0f);
        p.setBrush(m.fill == Mark::Outline ? QBrush(Qt::NoBrush) : QBrush(fill));
        p.setPen(m.fill == Mark::Solid ? QPen(Qt::NoPen) : pen);
        const qreal round = m.fill == Mark::Solid ? 0 : std::min({m.width * 1.5, box.width() / 4, box.height() / 4});
        m.kind == Mark::Box ? p.drawRoundedRect(box, round, round) : p.drawEllipse(box);
        break;
    }
    case Mark::Text: {
        QColor ink = m.color;
        if (m.fill != Mark::Outline) {
            const qreal pad = m.fontSize * 0.3;
            QColor back = m.color;
            back.setAlphaF(m.fill == Mark::Tint ? 0.25f : 1.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(back);
            p.drawRoundedRect(box.adjusted(-pad, -pad * 0.5, pad, pad * 0.5), pad, pad);
            if (m.fill == Mark::Solid)
                ink = contrast(m.color);
        }
        const QFont f = Mark::font(m.fontSize);
        const QFontMetricsF fm(f);
        p.setFont(f);
        p.setPen(ink);
        qreal y = box.top() + fm.ascent();
        const auto lines = m.text.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            p.drawText(QPointF(box.left(), y), line);
            y += fm.lineSpacing();
        }
        break;
    }
    case Mark::Number: {
        p.setPen(QPen(contrast(m.color), std::max(1.5, m.width * 0.06)));
        p.setBrush(m.color);
        p.drawEllipse(box);
        const QString s = QString::number(m.number);
        p.setFont(Mark::font(m.width * (s.size() > 2 ? 0.4 : 0.56)));
        p.drawText(box, Qt::AlignCenter, s);
        break;
    }
    default:
        break;
    }
}

void Markup::drawOne(QPainter &p, const Mark &m, const QImage &under)
{
    if (m.points.isEmpty() || m.kind == Mark::Spotlight)
        return;
    if (m.isRedaction())
        return redact(p, m, under);
    if (m.kind == Mark::Highlight) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        // Like ink on light pictures; on dark ones ink would vanish, so there it glows instead.
        QColor ink = m.color;
        const QImage tiny = under.copy(m.bounds().toAlignedRect() & under.rect()).scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (!tiny.isNull() && qGray(tiny.pixel(0, 0)) < 110)
            ink.setAlphaF(0.38f);
        else
            p.setCompositionMode(QPainter::CompositionMode_Multiply);
        p.strokePath(smooth(m.points), QPen(ink, m.width, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        p.restore();
        return;
    }
    if (m.shadow) {
        // At half size it is quick and just as soft.
        const QRect r = m.bounds().toAlignedRect();
        QImage s(r.size() / 2 + QSize(1, 1), QImage::Format_ARGB32_Premultiplied);
        s.fill(Qt::transparent);
        QPainter sp(&s);
        sp.scale(0.5, 0.5);
        sp.translate(-r.topLeft());
        paintPlain(sp, m);
        sp.resetTransform();
        sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        sp.fillRect(s.rect(), QColor(0, 0, 0, 150));
        sp.end();
        boxBlur(s, 1);
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(r.topLeft() + QPointF(1, 2.5), QSizeF(s.size()) * 2), s);
        p.restore();
    }
    p.save();
    paintPlain(p, m);
    p.restore();
}

void Markup::drawSpotlights(QPainter &p, const QVector<QRectF> &lights, const QRectF &area)
{
    if (lights.isEmpty())
        return;
    QPainterPath dim, lit;
    dim.addRect(area);
    for (const QRectF &r : lights) {
        QPainterPath one;
        const qreal round = std::min({8.0, r.width() / 4, r.height() / 4});
        one.addRoundedRect(r, round, round);
        lit = lit.united(one);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(dim.subtracted(lit), QColor(0, 0, 0, 150));
    p.restore();
}

void Markup::draw(QImage &canvas, const QVector<Mark> &marks, int skip)
{
    QVector<QRectF> lights;
    for (int i = 0; i < marks.size(); ++i) {
        if (i == skip)
            continue;
        if (marks[i].kind == Mark::Spotlight) {
            lights << marks[i].box();
            continue;
        }
        const QImage under = marks[i].isRedaction() || marks[i].kind == Mark::Highlight ? canvas.copy() : QImage();
        QPainter p(&canvas);
        drawOne(p, marks[i], under);
    }
    // The active mark is skipped here, and then the canvas adds the dimming itself.
    if (skip < 0) {
        QPainter p(&canvas);
        drawSpotlights(p, lights, canvas.rect());
    }
}
