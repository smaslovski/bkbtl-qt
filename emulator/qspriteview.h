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
