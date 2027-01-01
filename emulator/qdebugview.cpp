#include "stdafx.h"
#include <QtGui>
#include <QMenu>
#include <QScrollBar>
#include <QStyleFactory>
#include <QStyleOptionFocusRect>
#include <QToolBar>
#include "main.h"
#include "mainwindow.h"
#include "qdebugview.h"
#include "Emulator.h"
#include "emubase/Emubase.h"


//////////////////////////////////////////////////////////////////////


QDebugView::QDebugView(QWidget *mainWindow) :
    QWidget()
{
    QFont font = Common_GetMonospacedFont();
    QFontMetrics fontmetrics(font);
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();
    int cyHeight = cyLine * 16 + cyLine / 2;
    this->setMinimumSize(36 + cxChar * 33, cyHeight);

    m_toolbar = new QToolBar(this);
    m_toolbar->setOrientation(Qt::Vertical);
    m_toolbar->setIconSize(QSize(24, 24));
    m_toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_toolbar->setFocusPolicy(Qt::NoFocus);
    m_toolbar->setStyle(QStyleFactory::create("windows"));  // fix for macOS to remove gradient background

    m_procCtrl = new QDebugProcessorCtrl(this);
    m_stackCtrl = new QDebugStackCtrl(this);
    m_portsCtrl = new QDebugPortsCtrl(this);
    m_breaksCtrl = new QDebugBreakpointsCtrl(this);
    m_memmapCtrl = new QDebugMemoryMapCtrl(this);
    updateLayout();

    m_actionDebugger = m_toolbar->addAction(QIcon(":/images/iconDebugger.svg"), "");
    m_toolbar->addSeparator();
    QAction* actionStepInto = m_toolbar->addAction(QIcon(":/images/iconStepInto.svg"), "");
    QAction* actionStepOver = m_toolbar->addAction(QIcon(":/images/iconStepOver.svg"), "");
    QAction* actionStepOut = m_toolbar->addAction(QIcon(":/images/iconStepOut.svg"), "");
    actionStepOut->setToolTip(tr("Step Out"));
    m_toolbar->addSeparator();
    QAction* actionSprites = m_toolbar->addAction(QIcon(":/images/iconSprites.svg"), "");
    actionSprites->setToolTip(tr("Sprite Viewer"));
    m_actionDebugger->setCheckable(true);

    QObject::connect(m_actionDebugger, SIGNAL(triggered()), mainWindow, SLOT(debugConsoleView()));
    QObject::connect(actionStepInto, SIGNAL(triggered()), mainWindow, SLOT(debugStepInto()));
    QObject::connect(actionStepOver, SIGNAL(triggered()), mainWindow, SLOT(debugStepOver()));
    QObject::connect(actionStepOut, SIGNAL(triggered()), mainWindow, SLOT(debugStepOut()));
    QObject::connect(actionSprites, SIGNAL(triggered()), mainWindow, SLOT(debugSpriteViewer()));

    setFocusPolicy(Qt::ClickFocus);

    updateToolbar();
}

// Place the controls side by side, all of them take the full height
void QDebugView::updateLayout()
{
    int cxChar = QFontMetrics(Common_GetMonospacedFont()).averageCharWidth();
    int cyHeight = this->height();

    m_toolbar->setGeometry(0, 0, 36, cyHeight);

    const struct { QDebugCtrl* ctrl; int width; } controls[] =
    {
        { m_procCtrl,   cxChar * 33 },
        { m_stackCtrl,  cxChar * 17 + cxChar / 2 },
        { m_portsCtrl,  cxChar * 27 },
        { m_breaksCtrl, cxChar * (QDebugBreakpointsCtrl::textWidth() + 1) },
        { m_memmapCtrl, cxChar * 25 },
    };
    int x = 36 + 4;
    for (const auto& item : controls)
    {
        int width = item.width + item.ctrl->updateScrollBar(cyHeight);
        item.ctrl->setGeometry(x, 0, width, cyHeight);
        x += width + 4;
    }
}

void QDebugView::resizeEvent(QResizeEvent *)
{
    updateLayout();
}

CProcessor* QDebugView::getCurrentProc() const
{
    return g_pBoard->GetCPU();
}

void QDebugView::updateToolbar()
{
    m_actionDebugger->setChecked(true);
}

// Update after Run or Step
void QDebugView::updateData()
{
    m_procCtrl->updateData();
    m_stackCtrl->updateData();
    m_portsCtrl->updateData();
    m_breaksCtrl->updateData();
    m_memmapCtrl->updateData();
    updateLayout();  // The number of the ports depends on the configuration
}

void QDebugView::focusInEvent(QFocusEvent *)
{
    repaint();  // Need to draw focus rect
}
void QDebugView::focusOutEvent(QFocusEvent *)
{
    repaint();  // Need to draw focus rect
}

void QDebugView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
        Global_getMainWindow()->focusConsole();
    else
        QWidget::keyPressEvent(event);
}

//void QDebugView::contextMenuEvent(QContextMenuEvent *event)
//{
//    QMenu menu(this);
//    //TODO
//    menu.exec(event->globalPos());
//}

void QDebugView::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);

    // Draw focus rect
    if (hasFocus())
    {
        QStyleOptionFocusRect option;
        option.initFrom(this);
        option.state |= QStyle::State_KeyboardFocusChange;
        option.backgroundColor = QColor(Qt::gray);
        option.rect = this->rect();
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, this);
    }
}

//////////////////////////////////////////////////////////////////////

QDebugCtrl::QDebugCtrl(QDebugView *debugView)
{
    m_pDebugView = debugView;
    setParent(debugView);
    memset(&m_lastHitTest, 0, sizeof(m_lastHitTest));
}

DebugCtrlHitTest QDebugCtrl::hitTest(int /*x*/, int y)
{
    QFont font = Common_GetMonospacedFont();
    QFontMetrics fontmetrics(font);
    int cyLine = fontmetrics.height();

    DebugCtrlHitTest hit;
    hit.isValid = false;
    hit.address = hit.value = 0;
    hit.line = (y - cyLine / 3) / cyLine;

    m_lastHitTest = hit;
    return hit;
}

// Draw the address and the word at this address, the color of the value depends on the memory type
void QDebugCtrl::drawAddressAndValue(QPainter &painter, int x, int y, quint16 address)
{
    int cxChar = painter.fontMetrics().averageCharWidth();
    QColor colorText = palette().color(QPalette::Text);

    painter.setPen(colorText);
    DrawOctalValue(painter, x, y, address);
    x += 7 * cxChar;

    int addrtype;
    quint16 value = g_pBoard->GetWordView(address, false, &addrtype);
    switch (addrtype & ADDRTYPE_MASK)  // Without the RAM page number
    {
    case ADDRTYPE_RAM:
        if (Emulator_GetChangeRamStatus(address) != 0)
            painter.setPen(Common_GetColorShifted(palette(), COLOR_VALUECHANGED));
        DrawOctalValue(painter, x, y, value);
        break;
    case ADDRTYPE_ROM:
        painter.setPen(Common_GetColorShifted(palette(), COLOR_MEMORYROM));
        DrawOctalValue(painter, x, y, value);
        break;
    case ADDRTYPE_IO:
        painter.setPen(Common_GetColorShifted(palette(), COLOR_MEMORYIO));
        DrawOctalValue(painter, x, y, g_pBoard->GetPortView(address));
        break;
    default:
        painter.setPen(Common_GetColorShifted(palette(), COLOR_MEMORYNA));
        painter.drawText(x, y, "  NA  ");
        break;
    }

    painter.setPen(colorText);
}

void QDebugCtrl::copyAddressOctal()
{
    if (!m_lastHitTest.isValid)
        return;
    CopyWordOctalToClipboard(m_lastHitTest.address);
}

void QDebugCtrl::copyValueOctal()
{
    if (!m_lastHitTest.isValid)
        return;
    CopyWordOctalToClipboard(m_lastHitTest.value);
}

void QDebugCtrl::copyValueHex()
{
    if (!m_lastHitTest.isValid)
        return;
    CopyWordHexToClipboard(m_lastHitTest.value);
}

void QDebugCtrl::copyValueBinary()
{
    if (!m_lastHitTest.isValid)
        return;
    CopyWordBinaryToClipboard(m_lastHitTest.value);
}

//////////////////////////////////////////////////////////////////////

QDebugProcessorCtrl::QDebugProcessorCtrl(QDebugView *debugView)
    : QDebugCtrl(debugView)
{
    memset(m_wDebugCpuR, 0, sizeof(m_wDebugCpuR));
    memset(m_okDebugCpuRChanged, 0, sizeof(m_okDebugCpuRChanged));
    m_wDebugCpuPswOld = 0;
}

void QDebugProcessorCtrl::paintEvent(QPaintEvent * /*event*/)
{
    const CProcessor* pProc = getProc();

    quint16* arrR = m_wDebugCpuR;
    bool* arrRChanged = m_okDebugCpuRChanged;

    QColor colorBackground = palette().color(QPalette::Base);
    QPainter painter(this);
    painter.fillRect(0, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics = painter.fontMetrics();
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();
    QColor colorText = palette().color(QPalette::Text);
    QColor colorChanged = Common_GetColorShifted(palette(), COLOR_VALUECHANGED);

    int x = cxChar * 1, y = 0;

    // Header
    painter.setPen(colorText);
    painter.drawText(x, y + 1 * cyLine, "CPU");

    // Registers
    for (int r = 0; r < 8; r++)
    {
        painter.setPen(QColor(arrRChanged[r] ? colorChanged : colorText));

        const char * strRegName = REGISTER_NAME[r];
        painter.drawText(x, y + (2 + r) * cyLine, strRegName);

        quint16 value = arrR[r]; //pProc->GetReg(r);
        DrawOctalValue(painter, x + cxChar * 3, y + (2 + r) * cyLine, value);
        DrawHexValue(painter, x + cxChar * 10, y + (2 + r) * cyLine, value);
        DrawBinaryValue(painter, x + cxChar * 15, y + (2 + r) * cyLine, value);
    }
    painter.setPen(colorText);

    // PSW value
    painter.setPen(QColor(arrRChanged[8] ? colorChanged : colorText));
    painter.drawText(x, y + 12 * cyLine, "PS");
    quint16 psw = arrR[8]; // pProc->GetPSW();
    DrawOctalValue(painter, x + cxChar * 3, y + 12 * cyLine, psw);
    //DrawHexValue(painter, x + cxChar * 10, y + 12 * cyLine, psw);
    painter.setPen(colorText);
    painter.drawText(x + cxChar * 15, y + 11 * cyLine, "       HP  TNZVC");
    DrawBinaryValueChanged(painter, x + cxChar * 15, y + 12 * cyLine, psw, m_wDebugCpuPswOld, colorChanged, colorText);

    // PSW flags as TNZVC string: flag letter if bit is set, '-' otherwise
    const char* tnzvc = "TNZVC";
    QString flagstr;
    for (int j = 0; j < 5; j++)
        flagstr += (psw & (1 << (4 - j))) ? QChar(tnzvc[j]) : QChar('-');
    painter.drawText(x + cxChar * 26, y + 13 * cyLine, flagstr);

    painter.setPen(colorText);

    // Processor mode - HALT or USER
    bool okHaltMode = pProc->IsHaltMode();
    painter.drawText(x, y + 15 * cyLine, okHaltMode ? "HALT" : "USER");

    // "Stopped" flag
    bool okStopped = pProc->IsStopped();
    if (okStopped)
        painter.drawText(x + 6 * cxChar, y + 15 * cyLine, "STOP");
}

void QDebugProcessorCtrl::updateData()
{
    const CProcessor* pCPU = g_pBoard->GetCPU();
    ASSERT(pCPU != nullptr);

    // Get new register values and set change flags
    for (int r = 0; r < 8; r++)
    {
        quint16 value = pCPU->GetReg(r);
        m_okDebugCpuRChanged[r] = (m_wDebugCpuR[r] != value);
        m_wDebugCpuR[r] = value;
    }
    quint16 pswCPU = pCPU->GetPSW();
    m_wDebugCpuPswOld = m_wDebugCpuR[8];
    m_okDebugCpuRChanged[8] = (m_wDebugCpuR[8] != pswCPU);
    m_wDebugCpuR[8] = pswCPU;
}

void QDebugProcessorCtrl::DrawBinaryValueChanged(
    QPainter &painter, int x, int y, quint16 value, quint16 oldValue, QColor colorChanged, QColor colorText)
{
    char buffera[17], bufferb[17];
    for (int b = 0; b < 16; b++)
    {
        int bit = (value >> b) & 1;
        int oldbit = (oldValue >> b) & 1;
        char ch = bit ? '1' : '0';
        buffera[15 - b] = bit == oldbit ? ' ' : ch;
        bufferb[15 - b] = bit == oldbit ? ch : ' ';
    }
    buffera[16] = 0;  bufferb[16] = 0;

    painter.setPen(colorChanged);
    painter.drawText(x, y, buffera);
    painter.setPen(colorText);
    painter.drawText(x, y, bufferb);
}

DebugCtrlHitTest QDebugProcessorCtrl::hitTest(int x, int y)
{
    DebugCtrlHitTest hit = QDebugCtrl::hitTest(x, y);
    if (hit.line < 1 || hit.line == 9 || hit.line == 10 || hit.line > 11)
        return hit;  // Invalid line number
    hit.isValid = true;

    const CProcessor* pProc = getProc();
    if (hit.line >= 1 && hit.line <= 8)
        hit.value = pProc->GetReg(hit.line - 1);
    else if (hit.line == 11)
        hit.value = pProc->GetPSW();

    return hit;
}

void QDebugProcessorCtrl::contextMenuEvent(QContextMenuEvent *event)
{
    DebugCtrlHitTest hit = hitTest(event->x(), event->y());
    if (!hit.isValid)
        return;
    m_lastHitTest = hit;

    char buffer[7], bufferHex[5], bufferBin[17];
    PrintOctalValue(buffer, hit.value);
    PrintHexValue(bufferHex, hit.value);
    PrintBinaryValue(bufferBin, hit.value);

    QMenu menu(this);
    menu.addAction(tr("Copy Value %1").arg(buffer), this, SLOT(copyValueOctal()));
    if (hit.line < 11)
        menu.addAction(tr("Copy Value %1").arg(bufferHex), this, SLOT(copyValueHex()));
    menu.addAction(tr("Copy Value %1").arg(bufferBin), this, SLOT(copyValueBinary()));
    menu.exec(event->globalPos());
}

//////////////////////////////////////////////////////////////////////

QDebugStackCtrl::QDebugStackCtrl(QDebugView *debugView)
    : QDebugCtrl(debugView)
{
    m_wDebugCpuR6 = m_wDebugCpuR6Old = 0;
}

void QDebugStackCtrl::paintEvent(QPaintEvent * /*event*/)
{
    QColor colorBackground = palette().color(QPalette::Base);
    QPainter painter(this);
    painter.fillRect(0, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics = painter.fontMetrics();
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();
    QColor colorText = palette().color(QPalette::Text);
    QColor colorChanged = Common_GetColorShifted(palette(), COLOR_VALUECHANGED);
    QColor colorPrev = Common_GetColorShifted(palette(), COLOR_PREVIOUS);

    int x = cxChar / 2, y = cyLine;

    quint16 current = getProc()->GetSP() & ~1;
    quint16 previous = m_wDebugCpuR6Old & ~1;

    quint16 address = current - 16;
    for (int index = 0; index < 16; index++)    // Draw strings
    {
        drawAddressAndValue(painter, x + 3 * cxChar, y, address);

        // Current position
        if (address == current)
        {
            painter.setPen(colorText);
            painter.drawText(x + 2 * cxChar, y, ">");
            painter.setPen(current != previous ? colorChanged : colorText);
            painter.drawText(x, y, REGISTER_NAME[6]);
        }
        else if (address == previous)
        {
            painter.setPen(colorPrev);
            painter.drawText(x + 2 * cxChar, y, ">");
        }

        address += 2;
        y += cyLine;
    }

    painter.setPen(colorText);
}

void QDebugStackCtrl::updateData()
{
    m_wDebugCpuR6Old = m_wDebugCpuR6;
    m_wDebugCpuR6 = g_pBoard->GetCPU()->GetSP();
}

DebugCtrlHitTest QDebugStackCtrl::hitTest(int x, int y)
{
    DebugCtrlHitTest hit = QDebugCtrl::hitTest(x, y);
    if (hit.line < 0 || hit.line > 15)
        return hit;  // Invalid line number
    hit.isValid = true;

    const CProcessor* pProc = getProc();

    hit.address = (pProc->GetSP() & ~1) - 16 + hit.line * 2;

    int addrtype;
    hit.value = g_pBoard->GetWordView(hit.address, false, &addrtype);
    if ((addrtype & ADDRTYPE_MASK) == ADDRTYPE_IO)
        hit.value = g_pBoard->GetPortView(hit.address);

    return hit;
}

void QDebugStackCtrl::contextMenuEvent(QContextMenuEvent *event)
{
    DebugCtrlHitTest hit = hitTest(event->x(), event->y());
    if (!hit.isValid)
        return;
    m_lastHitTest = hit;

    char bufaddr[7];
    PrintOctalValue(bufaddr, hit.address);
    char bufval[7];
    PrintOctalValue(bufval, hit.value);

    QMenu menu(this);
    menu.addAction(tr("Copy Address %1").arg(bufaddr), this, SLOT(copyAddressOctal()));
    menu.addAction(tr("Copy Value %1").arg(bufval), this, SLOT(copyValueOctal()));
    menu.exec(event->globalPos());
}

//////////////////////////////////////////////////////////////////////

QDebugListCtrl::QDebugListCtrl(QDebugView *debugView)
    : QDebugCtrl(debugView)
{
    m_scrollbar = new QScrollBar(Qt::Vertical, this);
    m_scrollbar->hide();
    QObject::connect(m_scrollbar, SIGNAL(valueChanged(int)), this, SLOT(update()));
}

// Show the scroll bar if the lines don't fit the height
int QDebugListCtrl::updateScrollBar(int height)
{
    int lines = lineCount();
    QFontMetrics fontmetrics(Common_GetMonospacedFont());
    int visible = qMax(1, (height - fontmetrics.descent()) / fontmetrics.height());
    m_scrollbar->setPageStep(visible);
    m_scrollbar->setRange(0, qMax(0, lines - visible));

    bool okShow = lines > visible;
    m_scrollbar->setVisible(okShow);
    return okShow ? m_scrollbar->sizeHint().width() : 0;
}

void QDebugListCtrl::resizeEvent(QResizeEvent *)
{
    int width = m_scrollbar->sizeHint().width();
    m_scrollbar->setGeometry(this->width() - width, 0, width, this->height());
}

void QDebugListCtrl::wheelEvent(QWheelEvent *event)
{
    if (m_scrollbar->isHidden())
        event->ignore();
    else
        QCoreApplication::sendEvent(m_scrollbar, event);
}

//////////////////////////////////////////////////////////////////////

static const struct
{
    uint16_t address;   // Address shown in the first column
    uint16_t portview;  // PORTVIEW_* selector passed to GetPortView
    const char* description;
}
PORTS[] =
{
    { 0177660, PORTVIEW_KEYBSTATUS,  "keyb state" },
    { 0177662, PORTVIEW_KEYBDATA,    "keyb data" },
    { 0177662, PORTVIEW_PALETTE,     "palette" },
    { 0177664, PORTVIEW_SCROLL,      "scroll" },
    { 0177706, PORTVIEW_TIMERREL,    "timer rel" },
    { 0177710, PORTVIEW_TIMERVAL,    "timer val" },
    { 0177712, PORTVIEW_TIMERCTL,    "timer ctl" },
    { 0177714, PORTVIEW_PARALLELIN,  "parallel in" },
    { 0177714, PORTVIEW_PARALLELOUT, "parallel out" },
    { 0177716, PORTVIEW_SYSTEM,      "system" },
    { 0177716, PORTVIEW_SYSTEMMEM,   "system mem" },
    { 0177716, PORTVIEW_SYSTEMTAP,   "system tape" },
};
const int PORTS_COUNT = sizeof(PORTS) / sizeof(PORTS[0]);

QDebugPortsCtrl::QDebugPortsCtrl(QDebugView *debugView)
    : QDebugListCtrl(debugView)
{
}

int QDebugPortsCtrl::lineCount() const
{
    int lines = 1 + PORTS_COUNT;  // With the header line
    if ((g_pBoard != nullptr) && (g_pBoard->GetConfiguration() & BK_COPT_FDD) != 0)
        lines += 2;
    int watches = 0;
    for (const quint16* pws = Emulator_GetWatchList(); watches < MAX_WATCHESCOUNT && pws[watches] != 0177777; )
        watches++;
    if (watches > 0)
        lines += watches + 2;  // The header and the empty line
    return lines;
}

void QDebugPortsCtrl::paintEvent(QPaintEvent * /*event*/)
{
    QColor colorBackground = palette().color(QPalette::Base);
    QPainter painter(this);
    painter.fillRect(0, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics = painter.fontMetrics();
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();

    int x = cxChar, y = cyLine * (1 - m_scrollbar->value());

    // Watches, if any; the ports go below them
    const quint16* pws = Emulator_GetWatchList();
    if (*pws != 0177777)
    {
        painter.drawText(x, y, tr("Watches"));
        y += cyLine;
        for (; *pws != 0177777; pws++)
        {
            drawAddressAndValue(painter, x, y, *pws);
            y += cyLine;
        }
        y += cyLine;
    }

    painter.drawText(x, y, tr("Ports"));
    y += cyLine;

    for (size_t i = 0; i < (size_t)PORTS_COUNT; i++)
    {
        uint16_t value = g_pBoard->GetPortView(PORTS[i].portview);
        DrawOctalValue(painter, x + 0 * cxChar, y, PORTS[i].address);
        DrawOctalValue(painter, x + 7 * cxChar, y, value);
        painter.drawText(x + 14 * cxChar, y, PORTS[i].description);
        y += cyLine;
    }

    if ((g_pBoard->GetConfiguration() & BK_COPT_FDD) != 0)
    {
        uint16_t value;
        value = g_pBoard->GetPortView(PORTVIEW_FDDSTATE);
        DrawOctalValue(painter, x + 0 * cxChar, y, 0177130);
        DrawOctalValue(painter, x + 7 * cxChar, y, value);
        painter.drawText(x + 14 * cxChar, y, "floppy state");
        y += cyLine;
        value = g_pBoard->GetPortView(PORTVIEW_FDDDATA);
        DrawOctalValue(painter, x + 0 * cxChar, y, 0177132);
        DrawOctalValue(painter, x + 7 * cxChar, y, value);
        painter.drawText(x + 14 * cxChar, y, "floppy data");
        y += cyLine;
    }
}

//////////////////////////////////////////////////////////////////////

QDebugBreakpointsCtrl::QDebugBreakpointsCtrl(QDebugView *debugView)
    : QDebugListCtrl(debugView)
{
}

int QDebugBreakpointsCtrl::lineCount() const
{
    return 1 + Emulator_GetBreakpoints().size();  // With the header line
}

// The condition can be too long for the panel, only show that there is one
static QString GetBreakpointText(const EmulatorBreakpoint& bp)
{
    return Emulator_BreakpointToString(bp, false) + (bp.condition.isEmpty() ? "" : " if");
}

int QDebugBreakpointsCtrl::textWidth()
{
    int width = 8;
    for (const EmulatorBreakpoint& bp : Emulator_GetBreakpoints())
        width = qMax(width, GetBreakpointText(bp).length());
    return width;
}

void QDebugBreakpointsCtrl::paintEvent(QPaintEvent * /*event*/)
{
    QColor colorBackground = palette().color(QPalette::Base);
    QPainter painter(this);
    painter.fillRect(0, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics = painter.fontMetrics();
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();

    int x = cxChar / 2, y = cyLine * (1 - m_scrollbar->value());

    painter.drawText(x, y, tr("Breakpts"));
    y += cyLine;

    for (const EmulatorBreakpoint& bp : Emulator_GetBreakpoints())
    {
        painter.setPen(palette().color(bp.enabled ? QPalette::Normal : QPalette::Disabled, QPalette::Text));
        painter.drawText(x, y, GetBreakpointText(bp).rightJustified(textWidth()));
        y += cyLine;
    }
}

void QDebugBreakpointsCtrl::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    menu.addAction(tr("Remove All Breakpoints"), this, SLOT(removeAllBreakpoints()));
    menu.exec(event->globalPos());
}

void QDebugBreakpointsCtrl::removeAllBreakpoints()
{
    Global_getMainWindow()->debugRemoveAllBreakpoints();
}

//////////////////////////////////////////////////////////////////////

QDebugMemoryMapCtrl::QDebugMemoryMapCtrl(QDebugView *debugView)
    : QDebugCtrl(debugView)
{
}

void QDebugMemoryMapCtrl::paintEvent(QPaintEvent * /*event*/)
{
    QColor colorBackground = palette().color(QPalette::Base);
    QPainter painter(this);
    painter.fillRect(0, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics = painter.fontMetrics();
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();

    int x = cxChar, y = 0;
    int x1 = x + cxChar * 7 - cxChar / 2;
    int y1 = y + cxChar / 2;
    int x2 = x1 + cxChar * 13;
    int y2 = y1 + cyLine * 16;
    int xtype = x1 + cxChar * 3;
    int ybase = y + cyLine * 16;
    painter.drawRect(x1, y1, x2 - x1, y2 - y1);
    painter.drawText(x, ybase + 2, "000000");

    bool okBk11 = (g_pBoard->GetConfiguration() & BK_COPT_BK0011) != 0;

    for (int i = 0; i < 8; i++)
    {
        int yp = y2 - cyLine * i * 2;
        quint16 address = (quint16)i * 020000;

        if (i > 0)
        {
            painter.drawLine(x1, yp, x2, yp);
            DrawOctalValue(painter, x, y2 - cyLine * i * 2 + cyLine / 3, address);
        }

        int addrtype;
        g_pBoard->GetWordView(address, false, &addrtype);
        QString addrtypestr;
        switch (addrtype & (ADDRTYPE_RAM | ADDRTYPE_ROM | ADDRTYPE_IO | ADDRTYPE_DENY))
        {
        case ADDRTYPE_ROM:  addrtypestr = "ROM"; break;
        case ADDRTYPE_RAM:
            if (okBk11)
                addrtypestr = QString("RAM %1").arg(addrtype & 7);
            else
                addrtypestr = "RAM";
            break;
        case ADDRTYPE_IO:   addrtypestr = "I/O"; break;
        case ADDRTYPE_DENY: addrtypestr = "N/A"; break;
        default:
            addrtypestr.clear();
        }
        if (!addrtypestr.isEmpty())
            painter.drawText(xtype, yp - (cyLine * 2) / 3, addrtypestr);
    }

    painter.drawLine(x1, y1 + cyLine / 4, x2, y1 + cyLine / 4);

    quint16 sp = getProc()->GetSP();
    int ysp = y2 - ((y2 - y1) * sp / 65536);
    painter.drawLine(x2, ysp, x2 + cxChar, ysp);
    painter.drawText(x2 + cxChar, ysp + cyLine / 4, "SP");

    quint16 pc = getProc()->GetPC();
    int ypc = y2 - ((y2 - y1) * pc / 65536);
    painter.drawLine(x2, ypc, x2 + cxChar, ypc);
    painter.drawText(x2 + cxChar, ypc + cyLine / 4, "PC");
}

//////////////////////////////////////////////////////////////////////
