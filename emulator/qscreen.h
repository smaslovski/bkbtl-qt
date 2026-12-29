#ifndef QEMULATORSCREEN_H
#define QEMULATORSCREEN_H

#include <QWidget>
#include "main.h"


class QEmulatorScreen : public QWidget
{
    Q_OBJECT
public:
    QEmulatorScreen(QWidget *parent = nullptr);
    ~QEmulatorScreen();

public:
    QImage getScreenshot();
    int mode() const { return m_mode; }
    void setMode(int mode);
    // The largest useful size: more is only gray border. The main window applies it while docks are shown.
    QSize usefulMaximumSize() const;

protected:
    void createDisplay();
    void paintEvent(QPaintEvent *event);
    void keyPressEvent(QKeyEvent *event);
    void keyReleaseEvent(QKeyEvent *event);

private:
    QImage* m_image;
    int m_nImageTop;
    int m_nImageLeft;
    int m_mode;

private:
    unsigned char TranslateQtKeyToBkKey(int qtkey, bool okShift);
};

#endif // QEMULATORSCREEN_H
