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
