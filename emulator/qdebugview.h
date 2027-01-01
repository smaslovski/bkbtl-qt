#ifndef QDEBUGVIEW_H
#define QDEBUGVIEW_H

#include <QWidget>
#include "Common.h"

class CMotherboard;
class CProcessor;
class QScrollBar;
class QToolBar;
class QDebugCtrl;

class QDebugView : public QWidget
{
    Q_OBJECT
public:
    QDebugView(QWidget *parent = nullptr);

    CProcessor* getCurrentProc() const;
    void updateToolbar();
    void updateData();
    void updateLayout();  // Call it when the list of watches or breakpoints changes
    QSize sizeHint() const { return minimumSize(); }

protected:
    void paintEvent(QPaintEvent *event);
    void resizeEvent(QResizeEvent *);
    void focusInEvent(QFocusEvent *);
    void focusOutEvent(QFocusEvent *);
    void keyPressEvent(QKeyEvent *);

private:
    QToolBar* m_toolbar;
    QAction* m_actionDebugger;
    QDebugCtrl* m_procCtrl;
    QDebugCtrl* m_stackCtrl;
    QDebugCtrl* m_portsCtrl;
    QDebugCtrl* m_breaksCtrl;
    QDebugCtrl* m_memmapCtrl;
};

struct DebugCtrlHitTest
{
    bool        isValid;
    int         line;       // Line number
    uint16_t    address;
    uint16_t    value;
};

class QDebugCtrl : public QWidget
{
    Q_OBJECT
public:
    QDebugCtrl(QDebugView *debugView);

    virtual void updateData() { }
    virtual int updateScrollBar(int /*height*/) { return 0; }  // Returns the width of the scroll bar, 0 = no scroll bar
    virtual DebugCtrlHitTest hitTest(int x, int y);

public slots:
    void copyAddressOctal();
    void copyValueOctal();
    void copyValueHex();
    void copyValueBinary();

protected:
    QDebugView *m_pDebugView;
    DebugCtrlHitTest m_lastHitTest;

protected:
    CProcessor* getProc() const { return m_pDebugView->getCurrentProc(); }
    void drawAddressAndValue(QPainter &painter, int x, int y, quint16 address);
};

class QDebugProcessorCtrl : public QDebugCtrl
{
    Q_OBJECT
public:
    QDebugProcessorCtrl(QDebugView *debugView);

    virtual void updateData();

protected:
    void paintEvent(QPaintEvent *event);
    void DrawBinaryValueChanged(QPainter &painter, int x, int y, quint16 value, quint16 oldValue, QColor colorChanged, QColor colorText);
    virtual DebugCtrlHitTest hitTest(int x, int y);
    void contextMenuEvent(QContextMenuEvent *event);

private:
    quint16 m_wDebugCpuR[9];  // Old register values - R0..R7, PSW
    bool m_okDebugCpuRChanged[9];   // Register change flags
    quint16 m_wDebugCpuPswOld;      // PSW value on previous step
};

class QDebugStackCtrl : public QDebugCtrl
{
    Q_OBJECT
public:
    QDebugStackCtrl(QDebugView *debugView);

    virtual void updateData();
    virtual DebugCtrlHitTest hitTest(int x, int y);
    void contextMenuEvent(QContextMenuEvent *event);

protected:
    void paintEvent(QPaintEvent *event);

protected:
    quint16 m_wDebugCpuR6;     // SP value on the last update
    quint16 m_wDebugCpuR6Old;  // SP value on previous step
};

// Base for the lists which can be longer than the height of the window; the scroll bar is in lines
class QDebugListCtrl : public QDebugCtrl
{
    Q_OBJECT
public:
    QDebugListCtrl(QDebugView *debugView);

    virtual int updateScrollBar(int height);

protected:
    virtual int lineCount() const = 0;  // All the lines, including the headers
    void resizeEvent(QResizeEvent *);
    void wheelEvent(QWheelEvent *event);

protected:
    QScrollBar* m_scrollbar;
};

class QDebugPortsCtrl : public QDebugListCtrl
{
    Q_OBJECT
public:
    QDebugPortsCtrl(QDebugView *debugView);

protected:
    virtual int lineCount() const;
    void paintEvent(QPaintEvent *event);
};

class QDebugBreakpointsCtrl : public QDebugListCtrl
{
    Q_OBJECT
public:
    QDebugBreakpointsCtrl(QDebugView *debugView);

    static int textWidth();  // The longest breakpoint, in characters

public slots:
    void removeAllBreakpoints();

protected:
    virtual int lineCount() const;
    void paintEvent(QPaintEvent *event);
    void contextMenuEvent(QContextMenuEvent *event);
};

class QDebugMemoryMapCtrl : public QDebugCtrl
{
    Q_OBJECT
public:
    QDebugMemoryMapCtrl(QDebugView *debugView);

protected:
    void paintEvent(QPaintEvent *event);
};

#endif // QDEBUGVIEW_H
