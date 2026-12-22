// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "markup.h"
#include "ocr.h"
#include <QQuickPaintedItem>
#include <functional>
#include <qqmlregistration.h>

// Shows a picture and lets you draw on it.
class Canvas : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString tool READ tool WRITE setTool NOTIFY toolChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(qreal lineWidth READ lineWidth WRITE setLineWidth NOTIFY styleChanged)
    Q_PROPERTY(qreal fontSize READ fontSize WRITE setFontSize NOTIFY styleChanged)
    Q_PROPERTY(qreal strength READ strength WRITE setStrength NOTIFY styleChanged)
    Q_PROPERTY(int fill READ fill WRITE setFill NOTIFY styleChanged)
    Q_PROPERTY(bool shadow READ shadow WRITE setShadow NOTIFY styleChanged)
    Q_PROPERTY(bool brush READ brush WRITE setBrush NOTIFY styleChanged)
    Q_PROPERTY(QString styleOf READ styleOf NOTIFY styleChanged) // the tool the options belong to
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY historyChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY styleChanged)
    Q_PROPERTY(bool cropping READ cropping NOTIFY cropChanged)
    Q_PROPERTY(QRect cropBox READ cropBox NOTIFY cropChanged)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY viewChanged)
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY pictureChanged)
    Q_PROPERTY(bool textMode READ textMode WRITE setTextMode NOTIFY textModeChanged)
    Q_PROPERTY(bool reading READ reading NOTIFY textChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY textChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY textSelectionChanged)
    Q_PROPERTY(QString allText READ allText NOTIFY textChanged)
public:
    explicit Canvas(QQuickItem *parent = nullptr);
    void setPicture(const QImage &image);
    QImage result() const;
    void paint(QPainter *p) override;

    QString tool() const { return m_tool; }
    void setTool(const QString &t);
    QColor color() const { return style().color; }
    qreal lineWidth() const { return style().width; }
    qreal fontSize() const { return style().fontSize; }
    qreal strength() const { return style().strength; }
    int fill() const { return style().fill; }
    bool shadow() const { return style().shadow; }
    bool brush() const { return style().brush; }
    void setColor(const QColor &v) { restyle([&](Mark &m) { m.color = v; }); }
    void setLineWidth(qreal v) { restyle([&](Mark &m) { m.width = v; }); }
    void setFontSize(qreal v) { restyle([&](Mark &m) { m.fontSize = v; }); }
    void setStrength(qreal v) { restyle([&](Mark &m) { m.strength = v; }); }
    void setFill(int v) { restyle([&](Mark &m) { m.fill = v; }); }
    void setShadow(bool v) { restyle([&](Mark &m) { m.shadow = v; }); }
    void setBrush(bool v) { if (m_selected < 0) restyle([&](Mark &m) { m.brush = v; }); }
    QString styleOf() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool modified() const { return m_modified; }
    bool hasSelection() const { return m_selected >= 0; }
    bool cropping() const { return m_tool == QLatin1String("crop"); }
    QRect cropBox() const { return m_cropDraft.toAlignedRect(); }
    qreal zoom() const { return m_zoom; }
    QSize pictureSize() const { return m_crop.size(); }
    bool textMode() const { return m_textMode; }
    void setTextMode(bool on);
    bool reading() const { return m_reading; }
    int wordCount() const { return m_words.size(); }
    QString selectedText() const;
    QString allText() const;

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void deselect();
    Q_INVOKABLE void nudge(int dx, int dy);
    Q_INVOKABLE void applyCrop();
    Q_INVOKABLE void fit();                   // whole picture, never bigger than 1:1
    Q_INVOKABLE void zoomTo(qreal zoom);      // around the middle
    Q_INVOKABLE void commitText(const QString &text);
    Q_INVOKABLE void markSaved();
    Q_INVOKABLE void selectAllText();
    Q_INVOKABLE void drag(QPointF from, QPointF to, int modifiers = 0); // for testing: picture coordinates
    Q_INVOKABLE QPointF toView(QPointF picture) const { return picture * m_zoom + m_offset; }

Q_SIGNALS:
    void toolChanged();
    void styleChanged();
    void historyChanged();
    void cropChanged();
    void viewChanged();
    void pictureChanged();
    void textModeChanged();
    void textChanged();
    void textSelectionChanged();
    void readFailed(const QString &why);
    // Show a text field here (view coordinates); answer with commitText().
    void textWanted(QPointF at, qreal fontPixels, QColor color, const QString &text);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void hoverMoveEvent(QHoverEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void geometryChange(const QRectF &now, const QRectF &old) override;

private:
    struct State { QVector<Mark> marks; QRect crop; };
    enum Drag { None, Drawing, Moving, Resizing, Panning, Cropping, Selecting };

    QPointF toPicture(QPointF view) const { return (view - m_offset) / m_zoom; }
    const Mark &style() const;
    void restyle(const std::function<void(Mark &)> &change);
    void press(QPointF at, Qt::KeyboardModifiers mods);
    void move(QPointF at, Qt::KeyboardModifiers mods);
    void release();
    void remember();                          // push the current state for undo
    void restore(const State &s);
    void rebuild();                           // redraw m_flat
    void clampView();
    int markAt(QPointF at) const;
    int wordAt(QPointF at) const;
    QVector<QPointF> handles(const Mark &m) const;
    int handleAt(const QVector<QPointF> &hs, QPointF at) const;
    static QVector<QPointF> boxHandles(const QRectF &r);
    static QRectF resized(QRectF r, int handle, QPointF to);
    void updateCursor(QPointF at);
    void saveStyles() const;
    void loadStyles();

    QImage m_picture, m_flat; // m_flat: the picture with all marks but the active one
    QVector<Mark> m_marks;
    QRect m_crop;
    QRectF m_cropDraft, m_cropStart;
    QVector<State> m_undo, m_redo;
    QHash<QString, Mark> m_styles;
    QString m_tool = QStringLiteral("arrow");
    Mark m_draft, m_dragOriginal;
    State m_before;
    int m_selected = -1, m_active = -1, m_handle = -1, m_editing = -1;
    Drag m_drag = None;
    bool m_modified = false, m_moved = false, m_fitted = true, m_textMode = false, m_reading = false, m_read = false;
    QPointF m_from, m_offset, m_panFrom;
    qreal m_zoom = 1;
    QVector<Word> m_words;
    int m_wordA = -1, m_wordB = -1, m_generation = 0;
    qint64 m_lastRestyle = 0;
};
