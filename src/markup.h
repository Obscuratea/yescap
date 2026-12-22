// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QString>
#include <QVector>

// One thing drawn on a picture. All positions are in picture pixels.
struct Mark {
    enum Kind { Pen, Highlight, Line, Arrow, Box, Ellipse, Text, Number, Pixelate, Blur, Spotlight };
    enum Fill { Outline, Tint, Solid };
    Kind kind = Pen;
    QVector<QPointF> points; // two corners or ends, or the whole stroke
    QColor color = Qt::red;
    qreal width = 4;         // line width; for Number the size of the disc
    int fill = Outline;
    bool shadow = true;
    bool brush = false;      // Pixelate and Blur: painted on instead of a box
    qreal strength = 16;     // Pixelate: block size. Blur: radius.
    qreal fontSize = 28;
    QString text;
    int number = 1;

    bool isStroke() const { return kind == Pen || kind == Highlight || ((kind == Pixelate || kind == Blur) && brush); }
    bool isLine() const { return kind == Line || kind == Arrow; }
    bool isRedaction() const { return kind == Pixelate || kind == Blur; }
    QRectF box() const;           // the points' own rectangle
    QRectF bounds() const;        // everything it can touch
    bool hit(QPointF at, qreal slack) const;
    QPainterPath shape() const;   // brush area or box of a redaction
    static QFont font(qreal size);
};

namespace Markup {
// Draws the marks in order. `canvas` must hold the picture; later marks see what earlier ones drew.
void draw(QImage &canvas, const QVector<Mark> &marks, int skip = -1);
// Draws one mark on a painter in picture coordinates. `under` is what a redaction hides.
void drawOne(QPainter &p, const Mark &m, const QImage &under);
void drawSpotlights(QPainter &p, const QVector<QRectF> &lights, const QRectF &area);
}
