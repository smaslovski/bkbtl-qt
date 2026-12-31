/*  This file is part of BKBTL.
    Copyright (C) 2026 Stanislav Maslovski
    Based on MemoryMapView.cpp of the Windows version, Copyright (C) 2026 Nikita Zimin
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "stdafx.h"
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>
#include "main.h"
#include "mainwindow.h"
#include "qmemorymapview.h"
#include "Emulator.h"
#include "emubase/Emubase.h"


//////////////////////////////////////////////////////////////////////


const int MEMORYMAP_SIZE = 256;  // Bytes in a line, and lines
const int MEMORYMAP_MAX_SCALE = 40;


QMemoryMapView::QMemoryMapView()
    : m_image(MEMORYMAP_SIZE, MEMORYMAP_SIZE, QImage::Format_RGB32), m_scale(1)
{
    m_image.fill(Qt::black);

    // The scroll bars are in bytes and lines, not in pixels
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    horizontalScrollBar()->setSingleStep(8);
    verticalScrollBar()->setSingleStep(8);

    setMinimumSize(MEMORYMAP_SIZE + verticalScrollBar()->sizeHint().width() + frameWidth() * 2,
            MEMORYMAP_SIZE + horizontalScrollBar()->sizeHint().height() + frameWidth() * 2);
    setFocusPolicy(Qt::ClickFocus);
}

// Update after Run or Step
void QMemoryMapView::updateData()
{
    viewport()->update();
}

void QMemoryMapView::prepareImage()
{
    for (int y = 0; y < MEMORYMAP_SIZE; y++)
    {
        QRgb* pBits = reinterpret_cast<QRgb*>(m_image.scanLine(y));
        for (int x = 0; x < MEMORYMAP_SIZE; x += 2)
        {
            int addrtype;
            quint16 value = g_pBoard->GetWordView((quint16)(y * MEMORYMAP_SIZE + x), false, &addrtype);
            int lo = value & 0xff, hi = value >> 8;
            QRgb color1, color2;
            switch (addrtype & ADDRTYPE_MASK)
            {
            case ADDRTYPE_RAM:
                color1 = qRgb(lo, lo, lo);
                color2 = qRgb(hi, hi, hi);
                break;
            case ADDRTYPE_ROM:
                color1 = qRgb(lo, lo, 192);
                color2 = qRgb(hi, hi, 192);
                break;
            case ADDRTYPE_IO:
                color1 = color2 = qRgb(128, 0, 128);
                break;
            default:  // ADDRTYPE_DENY
                color1 = color2 = qRgb(128, 0, 0);
                break;
            }
            *pBits++ = color1;
            *pBits++ = color2;
        }
    }
}

void QMemoryMapView::paintEvent(QPaintEvent * /*event*/)
{
    if (g_pBoard == nullptr) return;

    prepareImage();

    QPainter painter(viewport());
    QRect target(-horizontalScrollBar()->value() * m_scale, -verticalScrollBar()->value() * m_scale,
            MEMORYMAP_SIZE * m_scale, MEMORYMAP_SIZE * m_scale);
    painter.drawImage(target, m_image);  // No smoothing by default
}

void QMemoryMapView::resizeEvent(QResizeEvent * /*event*/)
{
    updateScrollBars();
}

void QMemoryMapView::updateScrollBars()
{
    int cx = viewport()->width() / m_scale;
    int cy = viewport()->height() / m_scale;
    horizontalScrollBar()->setPageStep(cx);
    horizontalScrollBar()->setRange(0, qMax(0, MEMORYMAP_SIZE - cx));
    verticalScrollBar()->setPageStep(cy);
    verticalScrollBar()->setRange(0, qMax(0, MEMORYMAP_SIZE - cy));
}

void QMemoryMapView::setScale(int scale)
{
    m_scale = qBound(1, scale, MEMORYMAP_MAX_SCALE);
    updateScrollBars();
    viewport()->update();
}

void QMemoryMapView::scrollBy(int dx, int dy)
{
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + dx);
    verticalScrollBar()->setValue(verticalScrollBar()->value() + dy);
}

void QMemoryMapView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_Minus:
        setScale(m_scale - 1);
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:  // The same key without Shift
        setScale(m_scale + 1);
        break;
    case Qt::Key_Left:
        scrollBy(-2, 0);
        break;
    case Qt::Key_Right:
        scrollBy(2, 0);
        break;
    case Qt::Key_Up:
        scrollBy(0, -2);
        break;
    case Qt::Key_Down:
        scrollBy(0, 2);
        break;
    case Qt::Key_Escape:
        Global_getMainWindow()->focusConsole();
        break;
    default:
        QAbstractScrollArea::keyPressEvent(event);
        break;
    }
}

void QMemoryMapView::wheelEvent(QWheelEvent *event)
{
    int delta = event->angleDelta().y();
    if (delta != 0)
        scrollBy(0, delta > 0 ? -24 : 24);
    event->accept();
}


//////////////////////////////////////////////////////////////////////
