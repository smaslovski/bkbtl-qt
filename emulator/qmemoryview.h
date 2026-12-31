#ifndef QMEMORYVIEW_H
#define QMEMORYVIEW_H

#include <QWidget>

class QScrollBar;
class QToolBar;

class QMemoryView : public QWidget
{
    Q_OBJECT
public:
    QMemoryView();
    ~QMemoryView();

    void updateData();
    void updateWindowText();

public slots:
    void changeWordByteMode();
    void changeNumeralMode();
    void gotoAddress();
    void scrollBy(qint16 delta);
    void copyAddress();
    void copyValue();

protected:
    void paintEvent(QPaintEvent *);
    void resizeEvent(QResizeEvent *);
    void keyPressEvent(QKeyEvent *);
    void contextMenuEvent(QContextMenuEvent *);
    void focusInEvent(QFocusEvent *);
    void focusOutEvent(QFocusEvent *);
    void wheelEvent(QWheelEvent *);
    void mousePressEvent(QMouseEvent *);

    void updateScrollPos();

protected slots:
    void scrollValueChanged();

private:
    bool m_ByteMode;  // false - word mode, true - byte mode
    quint16 m_NumeralMode = 0;
    quint16 m_wBaseAddress;     // Address of the first line
    quint16 m_wCurrentAddress;  // Address of the selected word
    int m_cxChar;
    int m_cyLine;
    int m_cyDescent;
    int m_PostionIncrement = 100;  // Increment by X to the next word
    QScrollBar *m_scrollbar;
    QToolBar* m_toolbar;
    QAction* m_actionOctalHex;

    int pageSize() const;  // Number of the lines fully visible, at least 1
    void setBaseAddress(quint16 address);
    void setCurrentAddress(quint16 address);
    void moveCurrentAddress(quint16 address);
    int addressByPoint(int x, int y) const;
    QRect currentValueRect() const;
    QString formatValue(quint16 value) const;
};


#endif // QMEMORYVIEW_H
