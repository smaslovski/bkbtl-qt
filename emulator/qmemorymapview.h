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

#ifndef QMEMORYMAPVIEW_H
#define QMEMORYMAPVIEW_H

#include <QAbstractScrollArea>
#include <QImage>

// Picture of the whole address space: 256 x 256 bytes, one pixel is one byte
class QMemoryMapView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    QMemoryMapView();

    void updateData();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QImage m_image;
    int m_scale;  // Size of one byte, in pixels

    void prepareImage();
    void updateScrollBars();
    void setScale(int scale);
    void scrollBy(int dx, int dy);
};

#endif // QMEMORYMAPVIEW_H
