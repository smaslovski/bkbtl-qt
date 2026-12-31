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

#ifndef QSPRITEVIEW_H
#define QSPRITEVIEW_H

#include <QAbstractScrollArea>
#include <QImage>

// Sprite viewer, a separate window: the memory as columns of black and white pictures of the given width
class QSpriteView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    QSpriteView(QWidget *parent);

    void updateData();

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private slots:
    void scrollValueChanged(int value);

private:
    QImage m_image;
    quint16 m_baseAddress;
    int m_spriteWidth;  // In bytes

    void gotoAddress(quint16 address);
    void setSpriteWidth(int width);
    int pageBytes() const;
    void updateWindow();
    void prepareImage();
};

#endif // QSPRITEVIEW_H
