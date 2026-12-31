/*  This file is part of BKBTL.
    Copyright (C) 2026 Stanislav Maslovski
    Based on SpriteView.cpp of the Windows version, Copyright (C) 2026 Nikita Zimin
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
#include "qspriteview.h"
#include "qdialogs.h"
#include "Emulator.h"
#include "emubase/Emubase.h"


//////////////////////////////////////////////////////////////////////


const int SPRITE_SCALE = 2;
const int SPRITE_IMAGE_CX = 262;
const int SPRITE_IMAGE_CY = 256;
const int SPRITE_COLUMN_GAP = 2;
const int SPRITE_MAX_WIDTH = SPRITE_IMAGE_CX / 8;


QSpriteView::QSpriteView(QWidget *parent)
    : QAbstractScrollArea(parent), m_image(SPRITE_IMAGE_CX, SPRITE_IMAGE_CY, QImage::Format_RGB32)
{
    setWindowFlags(Qt::Tool);

    m_baseAddress = Settings_GetSpriteAddress();
    m_spriteWidth = qBound(1, (int)Settings_GetSpriteWidth(), SPRITE_MAX_WIDTH);

    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setFixedSize(SPRITE_IMAGE_CX * SPRITE_SCALE + verticalScrollBar()->sizeHint().width(),
            SPRITE_IMAGE_CY * SPRITE_SCALE);
    setFocusPolicy(Qt::StrongFocus);

    verticalScrollBar()->setRange(0, 0177777);
    updateWindow();
    connect(verticalScrollBar(), SIGNAL(valueChanged(int)), this, SLOT(scrollValueChanged(int)));
}

// Update after Run or Step
void QSpriteView::updateData()
{
    viewport()->update();
}

// Bytes in all the columns shown
int QSpriteView::pageBytes() const
{
    int columns = (SPRITE_IMAGE_CX + SPRITE_COLUMN_GAP) / (m_spriteWidth * 8 + SPRITE_COLUMN_GAP);
    return SPRITE_IMAGE_CY * columns * m_spriteWidth;
}

void QSpriteView::updateWindow()
{
    setWindowTitle(tr("Sprite Viewer - address %1, width %2")
            .arg(m_baseAddress, 6, 8, QLatin1Char('0')).arg(m_spriteWidth));

    verticalScrollBar()->setSingleStep(m_spriteWidth);
    verticalScrollBar()->setPageStep(pageBytes());
    verticalScrollBar()->setValue(m_baseAddress);

    viewport()->update();
}

void QSpriteView::gotoAddress(quint16 address)
{
    if (address == m_baseAddress)
        return;

    m_baseAddress = address;
    Settings_SetSpriteAddress(address);
    updateWindow();
}

void QSpriteView::setSpriteWidth(int width)
{
    width = qBound(1, width, SPRITE_MAX_WIDTH);
    if (width == m_spriteWidth)
        return;

    m_spriteWidth = width;
    Settings_SetSpriteWidth((quint16)width);
    updateWindow();
}

void QSpriteView::scrollValueChanged(int value)
{
    gotoAddress((quint16)value);
}

void QSpriteView::prepareImage()
{
    m_image.fill(qRgb(127, 127, 127));

    quint16 address = m_baseAddress;
    int cxSprite = m_spriteWidth * 8;
    for (int x = 0; x + cxSprite <= SPRITE_IMAGE_CX; x += cxSprite + SPRITE_COLUMN_GAP)
    {
        for (int y = 0; y < SPRITE_IMAGE_CY; y++)
        {
            QRgb* pBits = reinterpret_cast<QRgb*>(m_image.scanLine(y)) + x;
            for (int w = 0; w < m_spriteWidth; w++)
            {
                // Get byte from memory
                int addrtype;
                quint16 value = g_pBoard->GetWordView(address & ~1, false, &addrtype);
                if (address & 1)
                    value >>= 8;

                for (int i = 0; i < 8; i++)  // The lowest bit is at the left
                {
                    *pBits++ = (value & 1) ? qRgb(255, 255, 255) : qRgb(0, 0, 0);
                    value >>= 1;
                }

                address++;
            }
        }
    }
}

void QSpriteView::paintEvent(QPaintEvent * /*event*/)
{
    if (g_pBoard == nullptr) return;

    prepareImage();

    QPainter painter(viewport());
    painter.drawImage(QRect(0, 0, SPRITE_IMAGE_CX * SPRITE_SCALE, SPRITE_IMAGE_CY * SPRITE_SCALE), m_image);
}

void QSpriteView::keyPressEvent(QKeyEvent *event)
{
    int lineStep = (event->modifiers() & Qt::ControlModifier) ? m_spriteWidth : 1;

    switch (event->key())
    {
    case Qt::Key_Left:
        gotoAddress(m_baseAddress - SPRITE_IMAGE_CY * m_spriteWidth);
        break;
    case Qt::Key_Right:
        gotoAddress(m_baseAddress + SPRITE_IMAGE_CY * m_spriteWidth);
        break;
    case Qt::Key_Up:
        gotoAddress(m_baseAddress - lineStep);
        break;
    case Qt::Key_Down:
        gotoAddress(m_baseAddress + lineStep);
        break;
    case Qt::Key_BracketLeft:
        setSpriteWidth(m_spriteWidth - 1);
        break;
    case Qt::Key_BracketRight:
        setSpriteWidth(m_spriteWidth + 1);
        break;
    case Qt::Key_G:
        {
            quint16 value = m_baseAddress;
            QInputOctalDialog dialog(this, tr("Go to Address"), &value);
            if (dialog.exec() != QDialog::Rejected)
                gotoAddress(value);
        }
        break;
    case Qt::Key_Home:
        gotoAddress(0);
        break;
    case Qt::Key_End:
        gotoAddress(0177777);
        break;
    case Qt::Key_PageUp:
        gotoAddress(m_baseAddress - pageBytes());
        break;
    case Qt::Key_PageDown:
        gotoAddress(m_baseAddress + pageBytes());
        break;
    default:
        QAbstractScrollArea::keyPressEvent(event);
        break;
    }
}

void QSpriteView::wheelEvent(QWheelEvent *event)
{
    int steps = qBound(-4, event->angleDelta().y() / 120, 4);
    if (steps != 0)
        gotoAddress(m_baseAddress - steps * 3 * m_spriteWidth);
    event->accept();
}


//////////////////////////////////////////////////////////////////////
