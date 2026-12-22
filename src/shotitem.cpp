// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shotitem.h"
#include <QQuickWindow>
#include <QSGImageNode>

QImage ShotItem::frame;

QSGNode *ShotItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGImageNode *>(old);
    if (frame.isNull() || m_area.isEmpty()) {
        delete node;
        m_reload = true;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        m_reload = true;
    }
    if (m_reload) {
        node->setTexture(window()->createTextureFromImage(frame.copy(m_area.toAlignedRect()), QQuickWindow::TextureIsOpaque));
        m_reload = false;
    }
    node->setFiltering(m_sharp ? QSGTexture::Nearest : QSGTexture::Linear);
    node->setRect(boundingRect());
    node->setSourceRect(m_view.isEmpty() ? QRectF(QPointF(), m_area.size()) : m_view);
    return node;
}
