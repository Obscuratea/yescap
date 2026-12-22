// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canvas.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCursor>
#include <QDateTime>
#include <QFutureWatcher>
#include <QHoverEvent>
#include <QQuickWindow>
#include <QtConcurrentRun>
#include <cmath>

static const QHash<QString, Mark::Kind> &kinds()
{
    static const QHash<QString, Mark::Kind> k{
        {QStringLiteral("pen"), Mark::Pen}, {QStringLiteral("highlight"), Mark::Highlight}, {QStringLiteral("line"), Mark::Line},
        {QStringLiteral("arrow"), Mark::Arrow}, {QStringLiteral("box"), Mark::Box}, {QStringLiteral("ellipse"), Mark::Ellipse},
        {QStringLiteral("text"), Mark::Text}, {QStringLiteral("number"), Mark::Number}, {QStringLiteral("pixelate"), Mark::Pixelate},
        {QStringLiteral("blur"), Mark::Blur}, {QStringLiteral("spotlight"), Mark::Spotlight}};
    return k;
}

Canvas::Canvas(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    loadStyles();
}

void Canvas::loadStyles()
{
    const auto cfg = KSharedConfig::openConfig()->group(QStringLiteral("Markup"));
    for (auto it = kinds().begin(); it != kinds().end(); ++it) {
        Mark m;
        m.kind = it.value();
        m.color = m.kind == Mark::Highlight ? QColor(0xf9, 0xe2, 0x4f) : QColor(0xf3, 0x3b, 0x5b);
        m.width = m.kind == Mark::Highlight ? 24 : m.kind == Mark::Number ? 40 : m.isRedaction() ? 40 : m.kind == Mark::Arrow ? 8 : 4;
        const auto g = cfg.group(it.key());
        m.color = QColor(g.readEntry("Color", m.color.name()));
        m.width = g.readEntry("Width", m.width);
        m.fontSize = g.readEntry("FontSize", m.fontSize);
        m.strength = g.readEntry("Strength", m.strength);
        m.fill = g.readEntry("Fill", m.fill);
        m.shadow = g.readEntry("Shadow", m.shadow);
        m.brush = m.isRedaction() && g.readEntry("Brush", m.brush);
        m_styles[it.key()] = m;
    }
}

void Canvas::saveStyles() const
{
    auto cfg = KSharedConfig::openConfig()->group(QStringLiteral("Markup"));
    for (auto it = m_styles.begin(); it != m_styles.end(); ++it) {
        auto g = cfg.group(it.key());
        g.writeEntry("Color", it->color.name());
        g.writeEntry("Width", it->width);
        g.writeEntry("FontSize", it->fontSize);
        g.writeEntry("Strength", it->strength);
        g.writeEntry("Fill", it->fill);
        g.writeEntry("Shadow", it->shadow);
        g.writeEntry("Brush", it->brush);
    }
    cfg.syncNow();
}

QString Canvas::styleOf() const
{
    return m_selected >= 0 ? kinds().key(m_marks[m_selected].kind) : m_tool;
}

const Mark &Canvas::style() const
{
    static const Mark none;
    if (m_selected >= 0)
        return m_marks[m_selected];
    const auto it = m_styles.constFind(m_tool);
    return it == m_styles.constEnd() ? none : *it;
}

// Changes the selected mark, and the tool's setting for the next one.
void Canvas::restyle(const std::function<void(Mark &)> &change)
{
    const QString of = styleOf();
    if (m_selected >= 0) {
        // Dragging a slider is one undo step.
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastRestyle > 800)
            remember();
        m_lastRestyle = now;
        change(m_marks[m_selected]);
        rebuild();
    }
    if (m_styles.contains(of)) {
        change(m_styles[of]);
        saveStyles();
    }
    Q_EMIT styleChanged();
}

void Canvas::setPicture(const QImage &image)
{
    m_picture = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_picture.setDevicePixelRatio(1);
    m_crop = m_picture.rect();
    m_marks.clear();
    m_undo.clear();
    m_redo.clear();
    m_selected = m_active = -1;
    m_words.clear();
    m_wordA = m_wordB = -1;
    m_read = m_reading = false;
    ++m_generation;
    m_modified = false;
    rebuild();
    fit();
    Q_EMIT pictureChanged();
    Q_EMIT historyChanged();
    Q_EMIT textChanged();
    Q_EMIT textSelectionChanged();
    if (m_textMode) {
        m_textMode = false;
        setTextMode(true);
    }
}

QImage Canvas::result() const
{
    QImage out = m_picture;
    Markup::draw(out, m_marks);
    return out.copy(m_crop);
}

void Canvas::rebuild()
{
    m_flat = m_picture;
    Markup::draw(m_flat, m_marks, m_active >= 0 ? m_active : m_marks.size()); // spotlights are added in paint()
    update();
}

void Canvas::remember()
{
    m_undo << State{m_marks, m_crop};
    if (m_undo.size() > 200)
        m_undo.removeFirst();
    m_redo.clear();
    m_modified = true;
    Q_EMIT historyChanged();
}

void Canvas::restore(const State &s)
{
    const bool resize = s.crop != m_crop;
    m_marks = s.marks;
    m_crop = s.crop;
    m_selected = m_active = -1;
    m_modified = true;
    m_lastRestyle = 0;
    if (cropping())
        m_cropDraft = m_crop;
    rebuild();
    if (resize) {
        fit();
        Q_EMIT pictureChanged();
        Q_EMIT cropChanged();
    }
    Q_EMIT historyChanged();
    Q_EMIT styleChanged();
}

void Canvas::undo()
{
    if (m_undo.isEmpty() || m_drag != None)
        return;
    m_redo << State{m_marks, m_crop};
    restore(m_undo.takeLast());
}

void Canvas::redo()
{
    if (m_redo.isEmpty() || m_drag != None)
        return;
    m_undo << State{m_marks, m_crop};
    restore(m_redo.takeLast());
}

void Canvas::markSaved()
{
    m_modified = false;
    Q_EMIT historyChanged();
}

void Canvas::setTool(const QString &t)
{
    if (t == m_tool && !m_textMode)
        return;
    setTextMode(false);
    m_tool = t;
    m_selected = -1;
    m_cropDraft = m_crop;
    fit();
    update();
    Q_EMIT toolChanged();
    Q_EMIT cropChanged();
    Q_EMIT styleChanged();
}

void Canvas::deselect()
{
    m_selected = -1;
    m_wordA = m_wordB = -1;
    update();
    Q_EMIT styleChanged();
    Q_EMIT textSelectionChanged();
}

void Canvas::removeSelected()
{
    if (m_selected < 0)
        return;
    remember();
    m_marks.removeAt(m_selected);
    m_selected = -1;
    rebuild();
    Q_EMIT styleChanged();
}

void Canvas::nudge(int dx, int dy)
{
    if (m_selected < 0)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastRestyle > 800)
        remember();
    m_lastRestyle = now;
    for (QPointF &p : m_marks[m_selected].points)
        p += QPointF(dx, dy);
    rebuild();
}

void Canvas::applyCrop()
{
    const QRect r = m_cropDraft.toAlignedRect() & m_picture.rect();
    if (r.width() > 1 && r.height() > 1 && r != m_crop) {
        remember();
        m_crop = r;
        Q_EMIT pictureChanged();
    }
    setTool(QStringLiteral("select"));
    fit();
}

// ---- View

void Canvas::fit()
{
    // While cropping the whole picture is shown, so a crop can be undone or widened.
    const QRectF r = cropping() ? QRectF(m_picture.rect()) : QRectF(m_crop);
    if (r.isEmpty() || width() < 1 || height() < 1)
        return;
    const qreal pad = cropping() ? 24 : 0;
    m_zoom = std::min({1.0, (width() - pad) / r.width(), (height() - pad) / r.height()});
    m_offset = QPointF(width(), height()) / 2 - r.center() * m_zoom;
    m_offset = QPointF(std::round(m_offset.x()), std::round(m_offset.y()));
    m_fitted = true;
    update();
    Q_EMIT viewChanged();
}

void Canvas::zoomTo(qreal zoom)
{
    const QPointF middle(width() / 2, height() / 2), at = toPicture(middle);
    m_zoom = std::clamp(zoom, 0.05, 16.0);
    m_offset = middle - at * m_zoom;
    m_fitted = false;
    clampView();
}

void Canvas::clampView()
{
    const QRectF r = cropping() ? QRectF(m_picture.rect()) : QRectF(m_crop);
    const auto axis = [](qreal off, qreal from, qreal size, qreal view) {
        if (size <= view)
            return (view - size) / 2 - from;
        return std::clamp(off, view - size - from, -from);
    };
    m_offset = QPointF(std::round(axis(m_offset.x(), r.x() * m_zoom, r.width() * m_zoom, width())),
                       std::round(axis(m_offset.y(), r.y() * m_zoom, r.height() * m_zoom, height())));
    update();
    Q_EMIT viewChanged();
}

void Canvas::geometryChange(const QRectF &now, const QRectF &old)
{
    QQuickPaintedItem::geometryChange(now, old);
    m_fitted ? fit() : clampView();
}

void Canvas::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        const QPointF at = toPicture(e->position());
        m_zoom = std::clamp(m_zoom * std::pow(1.0015, std::clamp(e->angleDelta().y(), -120, 120)), 0.05, 16.0);
        m_offset = e->position() - at * m_zoom;
        m_fitted = false;
    } else {
        QPointF d = e->angleDelta();
        if (e->modifiers() & Qt::ShiftModifier)
            d = d.transposed();
        m_offset += d * 0.6;
    }
    clampView();
    e->accept();
}

// ---- Handles

QVector<QPointF> Canvas::boxHandles(const QRectF &r)
{
    const QPointF c = r.center();
    return {r.topLeft(), {c.x(), r.top()}, r.topRight(), {r.right(), c.y()}, r.bottomRight(), {c.x(), r.bottom()}, r.bottomLeft(), {r.left(), c.y()}};
}

QVector<QPointF> Canvas::handles(const Mark &m) const
{
    if (m.kind == Mark::Text || m.kind == Mark::Number)
        return {};
    if (m.isLine())
        return {m.points[0], m.points.last()};
    return boxHandles(m.box());
}

QRectF Canvas::resized(QRectF r, int h, QPointF to)
{
    if (h == 0 || h == 6 || h == 7) r.setLeft(to.x());
    if (h == 2 || h == 3 || h == 4) r.setRight(to.x());
    if (h <= 2) r.setTop(to.y());
    if (h >= 4 && h <= 6) r.setBottom(to.y());
    return r;
}

int Canvas::handleAt(const QVector<QPointF> &hs, QPointF at) const
{
    for (int i = hs.size() - 1; i >= 0; --i) {
        const QPointF d = (hs[i] - at) * m_zoom;
        if (std::abs(d.x()) <= 9 && std::abs(d.y()) <= 9)
            return i;
    }
    return -1;
}

int Canvas::markAt(QPointF at) const
{
    for (int i = m_marks.size() - 1; i >= 0; --i) {
        if (m_marks[i].hit(at, 5 / m_zoom))
            return i;
    }
    return -1;
}

// ---- Mouse

// Shift: squares, circles, and lines in steps of 45 degrees.
static QPointF constrained(QPointF from, QPointF to, bool line)
{
    const QPointF d = to - from;
    if (line) {
        const qreal step = M_PI / 4, a = std::round(std::atan2(d.y(), d.x()) / step) * step, len = std::hypot(d.x(), d.y());
        return from + QPointF(std::cos(a), std::sin(a)) * len;
    }
    const qreal s = std::max(std::abs(d.x()), std::abs(d.y()));
    return from + QPointF(std::copysign(s, d.x()), std::copysign(s, d.y()));
}

void Canvas::press(QPointF at, Qt::KeyboardModifiers)
{
    m_from = at;
    m_moved = false;
    m_before = {m_marks, m_crop};
    if (m_textMode) {
        m_wordA = m_wordB = wordAt(at);
        m_drag = Selecting;
        update();
        Q_EMIT textSelectionChanged();
        return;
    }
    if (cropping()) {
        m_handle = handleAt(boxHandles(m_cropDraft), at);
        m_cropStart = m_cropDraft;
        // A drag across the untouched full picture starts a new crop.
        if (m_handle < 0 && (m_cropDraft == QRectF(m_picture.rect()) || !m_cropDraft.contains(at))) {
            m_handle = 4;
            m_cropStart = m_cropDraft = QRectF(at, QSizeF(0, 0));
        }
        m_drag = Cropping;
        return;
    }
    if (m_selected >= 0) {
        m_handle = handleAt(handles(m_marks[m_selected]), at);
        if (m_handle >= 0) {
            m_drag = Resizing;
            m_active = m_selected;
            m_dragOriginal = m_marks[m_selected];
            rebuild();
            return;
        }
    }
    const int under = markAt(at);
    // The mark you just drew stays selected and can be moved straight away, whatever the tool.
    if (m_tool == QLatin1String("select") || (under >= 0 && under == m_selected)) {
        m_selected = under;
        m_lastRestyle = 0;
        if (under >= 0) {
            m_drag = Moving;
            m_active = under;
            m_dragOriginal = m_marks[under];
            rebuild();
        }
        update();
        Q_EMIT styleChanged();
        return;
    }
    m_selected = -1;
    m_draft = m_styles.value(m_tool);
    m_draft.points = {at};
    if (m_draft.kind == Mark::Text) {
        m_editing = -1;
        Q_EMIT styleChanged();
        Q_EMIT textWanted(toView(at - QPointF(0, m_draft.fontSize * 0.7)), m_draft.fontSize * m_zoom, m_draft.color, QString());
        m_draft.points = {at - QPointF(0, m_draft.fontSize * 0.7)};
        return;
    }
    if (m_draft.kind == Mark::Number) {
        m_draft.number = 1;
        for (const Mark &m : std::as_const(m_marks)) {
            if (m.kind == Mark::Number)
                m_draft.number = std::max(m_draft.number, m.number + 1);
        }
    } else if (!m_draft.isStroke()) {
        m_draft.points << at;
    }
    m_drag = Drawing;
    m_active = m_marks.size();
    m_marks << m_draft;
    rebuild();
    Q_EMIT styleChanged();
}

void Canvas::move(QPointF at, Qt::KeyboardModifiers mods)
{
    const bool shift = mods & Qt::ShiftModifier;
    if (!m_moved && std::hypot(at.x() - m_from.x(), at.y() - m_from.y()) * m_zoom < 3 && m_drag != Drawing)
        return;
    m_moved = true;
    switch (m_drag) {
    case Drawing: {
        Mark &m = m_marks[m_active];
        if (m.kind == Mark::Number)
            m.points[0] = at;
        else if (!m.isStroke())
            m.points[1] = shift ? constrained(m_from, at, m.isLine()) : at;
        else if (shift)
            m.points = {m_from, constrained(m_from, at, true)};
        else if (std::hypot(at.x() - m.points.last().x(), at.y() - m.points.last().y()) * m_zoom >= 1.5)
            m.points << at;
        break;
    }
    case Moving: {
        Mark &m = m_marks[m_active];
        for (int i = 0; i < m.points.size(); ++i)
            m.points[i] = m_dragOriginal.points[i] + at - m_from;
        break;
    }
    case Resizing: {
        Mark &m = m_marks[m_active];
        if (m.isLine()) {
            const int other = m_handle ? 0 : m.points.size() - 1;
            m.points[m_handle ? m.points.size() - 1 : 0] = shift ? constrained(m.points[other], at, true) : at;
            break;
        }
        const QRectF from = m_dragOriginal.box(), to = resized(from, m_handle, at);
        const auto map = [](qreal v, qreal a, qreal w, qreal b, qreal x) { return w > 0 ? b + (v - a) / w * x : v; };
        for (int i = 0; i < m.points.size(); ++i) {
            const QPointF o = m_dragOriginal.points[i];
            m.points[i] = QPointF(map(o.x(), from.x(), from.width(), to.x(), to.width()), map(o.y(), from.y(), from.height(), to.y(), to.height()));
        }
        break;
    }
    case Cropping: {
        const QRectF all(m_picture.rect());
        if (m_handle >= 0) {
            m_cropDraft = resized(m_cropStart, m_handle, at).normalized() & all;
        } else {
            QRectF r = m_cropStart.translated(at - m_from);
            r.moveLeft(std::clamp(r.left(), 0.0, all.width() - r.width()));
            r.moveTop(std::clamp(r.top(), 0.0, all.height() - r.height()));
            m_cropDraft = r;
        }
        Q_EMIT cropChanged();
        break;
    }
    case Selecting: {
        const int w = wordAt(at);
        if (m_wordA < 0)
            m_wordA = w;
        if (w >= 0)
            m_wordB = w;
        Q_EMIT textSelectionChanged();
        break;
    }
    default:
        break;
    }
    update();
}

void Canvas::release()
{
    const Drag was = m_drag;
    m_drag = None;
    if (was == Drawing || was == Moving || was == Resizing) {
        const int at = m_active;
        m_active = -1;
        Mark &m = m_marks[at];
        const bool twoPoints = !m.isStroke() && m.kind != Mark::Number && m.kind != Mark::Text;
        const QSizeF size = m.box().size();
        if (was == Drawing && twoPoints && std::max(size.width(), size.height()) * m_zoom < 4) {
            m_marks.removeAt(at); // just a click
        } else if (was == Drawing || m_moved) {
            if (twoPoints && !m.isLine())
                m.points = {m.box().topLeft(), m.box().bottomRight()};
            std::swap(m_before.marks, m_marks);
            remember();
            std::swap(m_before.marks, m_marks);
            // Strokes come in quick succession, so they aren't selected after drawing.
            if (was == Drawing)
                m_selected = m.isStroke() || m.kind == Mark::Number ? -1 : at;
        }
        m_lastRestyle = 0;
        rebuild();
        Q_EMIT styleChanged();
    } else if (was == Cropping && (m_cropDraft.width() < 4 || m_cropDraft.height() < 4)) {
        m_cropDraft = m_picture.rect();
        update();
        Q_EMIT cropChanged();
    } else if (was == Selecting && !m_moved && m_wordA < 0) {
        deselect();
    }
}

void Canvas::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(); // closes an open text field first
    if (e->button() == Qt::MiddleButton) {
        m_drag = Panning;
        m_panFrom = e->position() - m_offset;
        setCursor(Qt::ClosedHandCursor);
    } else if (e->button() == Qt::RightButton) {
        deselect();
    } else {
        press(toPicture(e->position()), e->modifiers());
    }
}

void Canvas::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag == Panning) {
        m_offset = e->position() - m_panFrom;
        m_fitted = false;
        clampView();
    } else if (m_drag != None) {
        move(toPicture(e->position()), e->modifiers());
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_drag == Panning)
        m_drag = None;
    else
        release();
    updateCursor(toPicture(e->position()));
}

void Canvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    const QPointF at = toPicture(e->position());
    if (cropping())
        return applyCrop();
    if (m_textMode) {
        m_wordA = m_wordB = wordAt(at);
        // A double click takes the whole line.
        if (m_wordA >= 0) {
            while (m_wordA > 0 && m_words[m_wordA - 1].line == m_words[m_wordB].line)
                --m_wordA;
            while (m_wordB + 1 < m_words.size() && m_words[m_wordB + 1].line == m_words[m_wordA].line)
                ++m_wordB;
        }
        update();
        Q_EMIT textSelectionChanged();
        return;
    }
    const int i = markAt(at);
    if (i >= 0 && m_marks[i].kind == Mark::Text) {
        m_editing = i;
        const Mark m = m_marks[i];
        m_draft = m;
        m_selected = -1;
        m_active = i; // hidden while it is edited
        rebuild();
        Q_EMIT styleChanged();
        Q_EMIT textWanted(toView(m.points[0]), m.fontSize * m_zoom, m.color, m.text);
    }
}

void Canvas::commitText(const QString &text)
{
    m_active = -1;
    const bool empty = text.trimmed().isEmpty();
    if (m_editing >= 0) {
        if (text != m_marks[m_editing].text) {
            remember();
            if (empty)
                m_marks.removeAt(m_editing);
            else
                m_marks[m_editing].text = text;
        }
    } else if (!empty) {
        remember();
        m_draft.text = text;
        m_marks << m_draft;
        m_selected = m_marks.size() - 1;
    }
    m_editing = -1;
    rebuild();
    Q_EMIT styleChanged();
}

void Canvas::hoverMoveEvent(QHoverEvent *e)
{
    updateCursor(toPicture(e->position()));
}

void Canvas::updateCursor(QPointF at)
{
    static const Qt::CursorShape box[] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor,
                                          Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor};
    Qt::CursorShape shape = m_tool == QLatin1String("select") ? Qt::ArrowCursor : m_tool == QLatin1String("text") ? Qt::IBeamCursor : Qt::CrossCursor;
    if (m_textMode) {
        shape = wordAt(at) >= 0 ? Qt::IBeamCursor : Qt::ArrowCursor;
    } else if (cropping()) {
        const int h = handleAt(boxHandles(m_cropDraft), at);
        if (h >= 0)
            shape = box[h];
        else if (m_cropDraft != QRectF(m_picture.rect()) && m_cropDraft.contains(at))
            shape = Qt::SizeAllCursor;
    } else {
        const int h = m_selected >= 0 ? handleAt(handles(m_marks[m_selected]), at) : -1;
        const int m = markAt(at);
        if (h >= 0)
            shape = m_marks[m_selected].isLine() ? Qt::SizeAllCursor : box[h];
        else if (m >= 0 && (m == m_selected || m_tool == QLatin1String("select")))
            shape = Qt::SizeAllCursor;
    }
    setCursor(shape);
}

void Canvas::drag(QPointF from, QPointF to, int modifiers)
{
    const Qt::KeyboardModifiers mods(modifiers);
    press(from, mods);
    for (int i = 1; i <= 20; ++i)
        move(from + (to - from) * i / 20, mods);
    release();
}

// ---- Text in the picture

void Canvas::setTextMode(bool on)
{
    if (on == m_textMode)
        return;
    m_textMode = on;
    m_selected = -1;
    m_wordA = m_wordB = -1;
    Q_EMIT textModeChanged();
    Q_EMIT styleChanged();
    Q_EMIT textSelectionChanged();
    if (on && cropping()) {
        m_tool = QStringLiteral("select");
        fit();
        Q_EMIT toolChanged();
        Q_EMIT cropChanged();
    }
    update();
    if (!on || m_read || m_reading || m_picture.isNull())
        return;
    m_reading = true;
    Q_EMIT textChanged();
    auto *w = new QFutureWatcher<OcrResult>(this);
    connect(w, &QFutureWatcherBase::finished, this, [this, w, gen = m_generation] {
        w->deleteLater();
        if (gen != m_generation)
            return; // another picture by now
        const OcrResult r = w->result();
        m_reading = false;
        m_read = r.error.isEmpty();
        m_words = r.words;
        update();
        Q_EMIT textChanged();
        if (!r.error.isEmpty())
            Q_EMIT readFailed(r.error);
    });
    w->setFuture(QtConcurrent::run(Ocr::read, m_picture,
        KSharedConfig::openConfig()->group(QStringLiteral("General")).readEntry("Languages", QStringList{QStringLiteral("eng")})));
}

int Canvas::wordAt(QPointF at) const
{
    int best = -1;
    qreal near = 24 / m_zoom;
    for (int i = 0; i < m_words.size(); ++i) {
        const QRectF r = m_words[i].box;
        if (!m_crop.intersects(r.toAlignedRect()))
            continue;
        const qreal dx = std::max({r.left() - at.x(), 0.0, at.x() - r.right()}), dy = std::max({r.top() - at.y(), 0.0, at.y() - r.bottom()});
        const qreal d = std::hypot(dx, dy * 2);
        if (d < near) {
            near = d;
            best = i;
        }
    }
    return best;
}

// Chinese, Japanese and Thai are written without spaces between words.
static bool spaceless(QChar c)
{
    switch (c.script()) {
    case QChar::Script_Han: case QChar::Script_Hiragana: case QChar::Script_Katakana: case QChar::Script_Thai:
        return true;
    default:
        return c.unicode() >= 0x3000 && c.unicode() <= 0x303f;
    }
}

static QString join(const QVector<Word> &words, int a, int b, const QRect &crop)
{
    QString out;
    int line = -1;
    QRectF last;
    for (int i = a; i <= b; ++i) {
        const Word &w = words[i];
        if (!crop.contains(w.box.center().toPoint()))
            continue;
        if (line >= 0)
            out += w.line == line ? (spaceless(out.back()) && spaceless(w.text.front()) ? QString() : QStringLiteral(" "))
                // A clear gap, or a jump back up to another column, starts a new paragraph.
                : w.box.top() - last.bottom() > 1.6 * last.height() || w.box.bottom() < last.top() ? QStringLiteral("\n\n") : QStringLiteral("\n");
        out += w.text;
        line = w.line;
        last = w.box;
    }
    return out;
}

QString Canvas::selectedText() const
{
    if (m_wordA < 0 || m_wordB < 0 || m_wordA >= m_words.size() || m_wordB >= m_words.size())
        return {};
    return join(m_words, std::min(m_wordA, m_wordB), std::max(m_wordA, m_wordB), m_crop);
}

QString Canvas::allText() const
{
    return join(m_words, 0, m_words.size() - 1, m_crop);
}

void Canvas::selectAllText()
{
    if (m_words.isEmpty())
        return;
    m_wordA = 0;
    m_wordB = m_words.size() - 1;
    update();
    Q_EMIT textSelectionChanged();
}

// ---- Painting

void Canvas::paint(QPainter *p)
{
    if (m_flat.isNull())
        return;
    const QRectF whole(m_picture.rect()), shown = cropping() ? whole : QRectF(m_crop);
    p->save();
    p->translate(m_offset);
    p->scale(m_zoom, m_zoom);
    p->setClipRect(shown);
    p->setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 2);
    // Only the part in view: a 4K picture at 8x would otherwise be scaled whole.
    const QRectF seen = QRectF(toPicture({0, 0}), toPicture({width(), height()})).adjusted(-1, -1, 1, 1) & shown;
    const QRect part = seen.toAlignedRect() & m_picture.rect();
    p->drawImage(part, m_flat, part);
    QVector<QRectF> lights;
    for (const Mark &m : std::as_const(m_marks)) {
        if (m.kind == Mark::Spotlight)
            lights << m.box();
    }
    if (m_active >= 0 && m_active < m_marks.size() && m_editing < 0)
        Markup::drawOne(*p, m_marks[m_active], m_flat);
    Markup::drawSpotlights(*p, lights, shown);
    p->restore();

    p->setRenderHint(QPainter::Antialiasing);
    const QColor accent(0xb4, 0xbe, 0xfe);
    const auto toViewRect = [this](const QRectF &r) { return QRectF(toView(r.topLeft()), toView(r.bottomRight())); };
    const auto dots = [&](const QVector<QPointF> &hs) {
        p->setPen(QPen(QColor(0x11, 0x11, 0x1b), 1.5));
        p->setBrush(accent);
        for (const QPointF &h : hs)
            p->drawEllipse(toView(h), 5, 5);
    };
    if (cropping()) {
        QPainterPath dim, keep;
        dim.addRect(toViewRect(whole));
        keep.addRect(toViewRect(m_cropDraft));
        p->fillPath(dim.subtracted(keep), QColor(0, 0, 0, 150));
        p->setPen(QPen(accent, 1.5));
        p->setBrush(Qt::NoBrush);
        p->drawRect(toViewRect(m_cropDraft));
        dots(boxHandles(m_cropDraft));
    } else if (m_textMode) {
        const int a = std::min(m_wordA, m_wordB), b = std::max(m_wordA, m_wordB);
        p->fillRect(toViewRect(shown), QColor(0x11, 0x11, 0x1b, 50));
        p->setPen(Qt::NoPen);
        for (int i = 0; i < m_words.size(); ++i) {
            const bool on = a >= 0 && i >= a && i <= b;
            p->setBrush(on ? QColor(0x74, 0xc7, 0xec, 120) : QColor(0xb4, 0xbe, 0xfe, 45));
            const QRectF r = toViewRect(m_words[i].box & shown);
            // Selected words on one line join up, like selected text does.
            const bool joins = on && i < b && m_words[i + 1].line == m_words[i].line;
            p->drawRoundedRect(joins ? r.united(QRectF(r.topLeft(), QPointF(toView(m_words[i + 1].box.topLeft()).x(), r.bottom()))) : r.adjusted(-2, -1, 2, 1), 3, 3);
        }
    } else if (m_selected >= 0 && m_active < 0) {
        const Mark &m = m_marks[m_selected];
        if (!m.isLine()) {
            p->setPen(QPen(accent, 1, Qt::DashLine));
            p->setBrush(Qt::NoBrush);
            const qreal g = m.kind == Mark::Text ? 6 : 0;
            p->drawRect(toViewRect(m.box()).adjusted(-g, -g, g, g));
        }
        dots(handles(m));
    }
}
