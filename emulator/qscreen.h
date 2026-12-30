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
    // The native size of the BK screen image, with a border
    QSize sizeHint() const override;

    // A BK key for a host key, and what to do with the host Shift (НР) for it
    struct BkKey
    {
        enum Shift { ShiftHost, ShiftAdd, ShiftNone };
        quint8 scan;
        Shift shift;  // ShiftHost: the host Shift is НР; ShiftAdd, ShiftNone: the typed character needs НР, or not
    };

protected:
    void createDisplay();
    void paintEvent(QPaintEvent *event);
    void keyPressEvent(QKeyEvent *event);
    void keyReleaseEvent(QKeyEvent *event);
    bool focusNextPrevChild(bool next) override;

private:
    QImage* m_image;
    int m_mode;

private:
    BkKey TranslateQtKeyToBkKey(int qtkey);
};

#endif // QEMULATORSCREEN_H
