// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QQuickItem>
#include <qqmlregistration.h>

// Shows part of the frozen screen, drawn by the graphics card. Used by the overlay and its magnifier.
class ShotItem : public QQuickItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Shot)
    Q_PROPERTY(QRectF area READ area WRITE setArea NOTIFY changed)   // part of the frozen picture this item holds
    Q_PROPERTY(QRectF view READ view WRITE setView NOTIFY changed)   // part of `area` to show; empty: all of it
    Q_PROPERTY(int serial READ serial WRITE setSerial NOTIFY changed) // change it to load the picture again
    Q_PROPERTY(bool sharp READ sharp WRITE setSharp NOTIFY changed)
public:
    static QImage frame;
    explicit ShotItem(QQuickItem *parent = nullptr) : QQuickItem(parent) { setFlag(ItemHasContents); }
    QRectF area() const { return m_area; }
    QRectF view() const { return m_view; }
    int serial() const { return m_serial; }
    bool sharp() const { return m_sharp; }
    void setArea(const QRectF &r) { if (r != m_area) { m_area = r; m_reload = true; touch(); } }
    void setView(const QRectF &r) { if (r != m_view) { m_view = r; touch(); } }
    void setSerial(int s) { if (s != m_serial) { m_serial = s; m_reload = true; touch(); } }
    void setSharp(bool s) { if (s != m_sharp) { m_sharp = s; touch(); } }
Q_SIGNALS:
    void changed();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
private:
    void touch() { update(); Q_EMIT changed(); }
    QRectF m_area, m_view;
    int m_serial = 0;
    bool m_sharp = false, m_reload = true;
};
