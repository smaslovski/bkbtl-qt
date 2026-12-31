#include "stdafx.h"
#include <QtGui>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOptionFocusRect>
#include <QToolBar>
#include "main.h"
#include "mainwindow.h"
#include "qmemoryview.h"
#include "Emulator.h"
#include "emubase/Emubase.h"
#include "qdialogs.h"


//////////////////////////////////////////////////////////////////////


enum MemoryViewNumeralMode
{
    MEMMODENUM_OCT = 0,
    MEMMODENUM_HEX = 1,
};

const int MEMVIEW_LEFT = 38;  // The toolbar is to the left of it
const int MEMVIEW_VALUES_CHARPOS = 9;  // The values start here, in characters from MEMVIEW_LEFT


QMemoryView::QMemoryView()
{
    m_ByteMode = Settings_GetDebugMemoryByte();
    m_NumeralMode = Settings_GetDebugMemoryNumeral();
    m_wCurrentAddress = Settings_GetDebugMemoryAddress() & ~1;
    m_wBaseAddress = Settings_GetDebugMemoryBase() & ~15;

    QFont font = Common_GetMonospacedFont();
    QFontMetrics fontmetrics(font);
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();

    m_cxChar = cxChar;
    m_cyLine = cyLine;
    m_cyDescent = fontmetrics.descent();

    this->setFont(font);
    this->setMinimumSize(cxChar * 68, cyLine * 9 + cyLine / 2);

    m_scrollbar = new QScrollBar(Qt::Vertical, this);
    m_scrollbar->setRange(0, 65536 - 16);
    m_scrollbar->setSingleStep(16);
    QObject::connect(m_scrollbar, SIGNAL(valueChanged(int)), this, SLOT(scrollValueChanged()));

    m_toolbar = new QToolBar(this);
    m_toolbar->setGeometry(4, 4, 36, 2000);
    m_toolbar->setOrientation(Qt::Vertical);
    m_toolbar->setIconSize(QSize(24, 24));
    m_toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_toolbar->setFocusPolicy(Qt::NoFocus);
    m_toolbar->setStyle(QStyleFactory::create("windows"));  // fix for macOS to remove gradient background

    QAction* actionGotoAddr = m_toolbar->addAction(QIcon(":/images/iconEditAddress.svg"), "");
    m_toolbar->addSeparator();
    QAction* actionWordByte = m_toolbar->addAction(QIcon(":/images/iconWordByte.svg"), "");
    m_actionOctalHex = m_toolbar->addAction(QIcon(":/images/iconHex.svg"), "");

    m_actionOctalHex->setCheckable(true);
    m_actionOctalHex->setChecked(m_NumeralMode == MEMMODENUM_HEX);

    QObject::connect(actionGotoAddr, SIGNAL(triggered()), this, SLOT(gotoAddress()));
    QObject::connect(actionWordByte, SIGNAL(triggered()), this, SLOT(changeWordByteMode()));
    QObject::connect(m_actionOctalHex, SIGNAL(triggered()), this, SLOT(changeNumeralMode()));

    setFocusPolicy(Qt::ClickFocus);

    updateScrollPos();
}

QMemoryView::~QMemoryView()
{
    delete m_scrollbar;
}

void QMemoryView::updateWindowText()
{
    parentWidget()->setWindowTitle(tr("Memory - %1").arg(formatValue(m_wCurrentAddress)));
}

QString QMemoryView::formatValue(quint16 value) const
{
    char buffer[7];
    if (m_NumeralMode == MEMMODENUM_OCT)
        PrintOctalValue(buffer, value);
    else
        PrintHexValue(buffer, value);
    return QString::fromLatin1(buffer);
}

void QMemoryView::updateScrollPos()
{
    m_scrollbar->setValue(m_wBaseAddress);
}

int QMemoryView::pageSize() const
{
    int lines = (this->height() - m_cyDescent) / m_cyLine - 1;  // Without the header line
    return lines > 0 ? lines : 1;
}

void QMemoryView::updateData()
{
}

void QMemoryView::focusInEvent(QFocusEvent *)
{
    repaint();  // Need to draw focus rect
}
void QMemoryView::focusOutEvent(QFocusEvent *)
{
    repaint();  // Need to draw focus rect
}

void QMemoryView::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QPoint pos = event->globalPos();

    if (event->reason() == QContextMenuEvent::Mouse)
    {
        int address = addressByPoint(event->x(), event->y());
        if (address >= 0)
            setCurrentAddress((quint16)address);
    }
    QRect rect = currentValueRect();
    if (!rect.isNull())  // The selected word is visible
    {
        pos = mapToGlobal(rect.bottomLeft());

        int addrtype;
        quint16 value = g_pBoard->GetWordView(m_wCurrentAddress, false, &addrtype);
        if ((addrtype & (ADDRTYPE_IO | ADDRTYPE_DENY)) == 0)
            menu.addAction(tr("Copy Value: %1").arg(formatValue(value)), this, SLOT(copyValue()));
        menu.addAction(tr("Copy Address: %1").arg(formatValue(m_wCurrentAddress)), this, SLOT(copyAddress()));
        menu.addSeparator();
    }

    menu.addAction(QIcon(":/images/iconEditAddress.svg"), tr("Go to Address...\tG"), this, SLOT(gotoAddress()));
    menu.addSeparator();
    menu.addAction(QIcon(":/images/iconWordByte.svg"), tr("Words / Bytes\tB"), this, SLOT(changeWordByteMode()));
    menu.addAction(QIcon(":/images/iconHex.svg"), tr("Octal / Hex\tH"), this, SLOT(changeNumeralMode()));

    menu.exec(pos);
}

void QMemoryView::copyAddress()
{
    CopyTextToClipboard(formatValue(m_wCurrentAddress).toLatin1());
}

void QMemoryView::copyValue()
{
    int addrtype;
    quint16 value = g_pBoard->GetWordView(m_wCurrentAddress, false, &addrtype);
    CopyTextToClipboard(formatValue(value).toLatin1());
}

void QMemoryView::changeWordByteMode()
{
    m_ByteMode = !m_ByteMode;
    Settings_SetDebugMemoryByte(m_ByteMode);

    repaint();
}

void QMemoryView::changeNumeralMode()
{
    int newMode = m_NumeralMode ^ 1;
    m_NumeralMode = newMode;
    Settings_SetDebugMemoryNumeral(newMode);

    m_actionOctalHex->setChecked(m_NumeralMode == MEMMODENUM_HEX);
    updateWindowText();
    repaint();
}

// Scroll the view, the selected word stays the same
void QMemoryView::scrollBy(qint16 delta)
{
    if (delta == 0) return;

    setBaseAddress((quint16)(m_wBaseAddress + delta));
}

void QMemoryView::setBaseAddress(quint16 address)
{
    m_wBaseAddress = address & ((quint16)~15);
    Settings_SetDebugMemoryBase(m_wBaseAddress);

    updateScrollPos();
    repaint();
}

// Select the word, no scrolling
void QMemoryView::setCurrentAddress(quint16 address)
{
    m_wCurrentAddress = address & ((quint16)~1);
    Settings_SetDebugMemoryAddress(m_wCurrentAddress);

    updateWindowText();
    repaint();
}

// Select the word and scroll just enough to show it
void QMemoryView::moveCurrentAddress(quint16 address)
{
    setCurrentAddress(address);

    // The addresses wrap around 16 bits, so compare the offsets from the first line
    quint16 line = m_wCurrentAddress & ((quint16)~15);
    int offset = (quint16)(line - m_wBaseAddress);
    int pageBytes = pageSize() * 16;
    if (offset >= 0100000)
        setBaseAddress(line);
    else if (offset >= pageBytes)
        setBaseAddress((quint16)(line - (pageBytes - 16)));
}

void QMemoryView::gotoAddress()
{
    quint16 value = m_wCurrentAddress;
    QInputOctalDialog dialog(this, tr("Go to Address"), &value);
    if (dialog.exec() == QDialog::Rejected) return;

    setCurrentAddress(value);
    if ((quint16)(m_wCurrentAddress - m_wBaseAddress) >= pageSize() * 16)
        setBaseAddress(m_wCurrentAddress);
}

// Returns even address 0-65534, or -1 if out of the lines
int QMemoryView::addressByPoint(int x, int y) const
{
    int line = (y - m_cyLine - m_cyDescent) / m_cyLine;
    if (y < m_cyLine + m_cyDescent || line > pageSize())
        return -1;

    int xFirst = MEMVIEW_LEFT + MEMVIEW_VALUES_CHARPOS * m_cxChar;
    int xChars = xFirst + 8 * m_PostionIncrement + m_cxChar;  // The characters at right
    int pos = (x >= xChars) ? (x - xChars) / (2 * m_cxChar) : (x - xFirst + m_cxChar / 2) / m_PostionIncrement;
    pos = qBound(0, pos, 7);

    return (quint16)(m_wBaseAddress + line * 16 + pos * 2);
}

// The place of the selected word, or the null rectangle if it is not visible
QRect QMemoryView::currentValueRect() const
{
    int offset = (quint16)(m_wCurrentAddress - m_wBaseAddress);
    int y = m_cyLine * (offset / 16 + 1) + m_cyDescent;
    if (y >= this->height())
        return QRect();

    int x = MEMVIEW_LEFT + MEMVIEW_VALUES_CHARPOS * m_cxChar + (offset & 15) / 2 * m_PostionIncrement;
    return QRect(x - m_cxChar / 2, y, m_PostionIncrement, m_cyLine);
}

void QMemoryView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        int address = addressByPoint(event->x(), event->y());
        if (address >= 0)
            setCurrentAddress((quint16)address);
    }

    QWidget::mousePressEvent(event);
}

void QMemoryView::resizeEvent(QResizeEvent *)
{
    int cxScroll = this->style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    m_scrollbar->setGeometry(this->width() - cxScroll, 0, cxScroll, this->height());
    m_scrollbar->setPageStep(pageSize() * 16);
}

void QMemoryView::scrollValueChanged()
{
    quint16 value = (quint16)m_scrollbar->value() & ((quint16)~15);
    if (value != m_wBaseAddress)
        setBaseAddress(value);
}

void QMemoryView::paintEvent(QPaintEvent * /*event*/)
{
    if (g_pBoard == nullptr) return;

    QColor colorBackground = palette().color(QPalette::Base);

    QPainter painter(this);
    painter.fillRect(36 + 4, 0, this->width(), this->height(), colorBackground);

    QFont font = Common_GetMonospacedFont();
    painter.setFont(font);
    QFontMetrics fontmetrics(font);
    int cxChar = fontmetrics.averageCharWidth();
    int cyLine = fontmetrics.height();
    QColor colorText = palette().color(QPalette::Text);
    QColor colorChanged = Common_GetColorShifted(palette(), COLOR_VALUECHANGED);
    QColor colorMemoryRom = Common_GetColorShifted(palette(), COLOR_MEMORYROM);
    QColor colorMemoryIO = Common_GetColorShifted(palette(), COLOR_MEMORYIO);
    QColor colorMemoryNA = Common_GetColorShifted(palette(), COLOR_MEMORYNA);

    if (m_NumeralMode == MEMMODENUM_OCT)
        m_PostionIncrement = cxChar * 7;
    else
        m_PostionIncrement = cxChar * 5;
    if (m_ByteMode)
        m_PostionIncrement += cxChar;

    char buffer[7];
    // Header line: each column label is drawn at the same x as the values below it, not as one
    // string, so the columns stay aligned with any font metrics
    painter.setPen(colorText);
    int xFirst = MEMVIEW_LEFT + MEMVIEW_VALUES_CHARPOS * cxChar;  // x of the first value
    painter.drawText(38 + 3 * cxChar, cyLine, "addr");
    int numBase = (m_NumeralMode == MEMMODENUM_OCT) ? 8 : 16;
    if (!m_ByteMode)
    {
        for (int j = 0; j < 8; j++)  // One label per word, the offset of the word
            painter.drawText(xFirst + j * m_PostionIncrement, cyLine, QString::number(j * 2, numBase));
    }
    else
    {
        int cxSecondByte = ((m_NumeralMode == MEMMODENUM_OCT) ? 4 : 3) * cxChar;  // The high byte is drawn here from the low one
        for (int k = 0; k < 16; k++)  // One label per byte, the offset of the byte
            painter.drawText(xFirst + (k / 2) * m_PostionIncrement + (k & 1) * cxSecondByte, cyLine, QString::number(k, numBase));
    }

    // Selected word: the value and its characters at right
    QRect rectCurrent = currentValueRect();
    if (!rectCurrent.isNull())
    {
        QColor colorHighlight = palette().color(QPalette::Highlight);
        colorHighlight.setAlpha(80);  // The colors of the values must be visible
        painter.fillRect(rectCurrent, colorHighlight);
        int xchars = xFirst + 8 * m_PostionIncrement + cxChar + (m_wCurrentAddress & 15) * cxChar;
        painter.fillRect(xchars, rectCurrent.top(), 2 * cxChar, cyLine, colorHighlight);
    }

    quint16 address = m_wBaseAddress;
    int y = 2 * cyLine;
    for (;;)    // Draw lines
    {
        if (m_NumeralMode == MEMMODENUM_OCT)
            DrawOctalValue(painter, 38 + 1 * cxChar, y, address);
        else
            DrawHexValue(painter, 38 + 3 * cxChar, y, address);

        int x = xFirst;
        ushort wchars[16];
        for (int j = 0; j < 8; j++)    // Draw words as octal value
        {
            // Get word from memory
            quint16 word = 0;
            int addrtype;
            quint16 wChanged = 0;

            word = g_pBoard->GetWordView(address, false, &addrtype);
            wChanged = Emulator_GetChangeRamStatus(address);

            if ((addrtype & (ADDRTYPE_IO | ADDRTYPE_DENY)) == 0)
            {
                if (addrtype == ADDRTYPE_ROM)
                    painter.setPen(colorMemoryRom);
                else
                    painter.setPen(wChanged != 0 ? colorChanged : colorText);

                if (m_NumeralMode == MEMMODENUM_OCT && !m_ByteMode)
                    DrawOctalValue(painter, x, y, word);
                else if (m_NumeralMode == MEMMODENUM_OCT && m_ByteMode)
                {
                    PrintOctalValue(buffer, (word & 0xff));
                    painter.drawText(x, y, buffer + 3);
                    PrintOctalValue(buffer, (word >> 8));
                    painter.drawText(x + 4 * cxChar, y, buffer + 3);
                }
                else if (m_NumeralMode == MEMMODENUM_HEX && !m_ByteMode)
                    DrawHexValue(painter, x, y, word);
                else if (m_NumeralMode == MEMMODENUM_HEX && m_ByteMode)
                {
                    PrintHexValue(buffer, word);
                    painter.drawText(x, y, buffer + 2);
                    buffer[2] = 0;
                    painter.drawText(x + 3 * cxChar, y, buffer);
                }
            }
            else  // No value
            {
                if (addrtype == ADDRTYPE_IO)
                {
                    painter.setPen(colorMemoryIO);
                    painter.drawText(x, y, "  IO");
                }
                else
                {
                    painter.setPen(colorMemoryNA);
                    painter.drawText(x, y, "  NA");
                }
            }

            // Prepare characters to draw at right
            quint8 ch1 = (quint8)(word & 0xff); // LOBYTE
            ushort wch1 = Translate_BK_Unicode(ch1);
            if (ch1 < 32) wch1 = 0x00b7;
            wchars[j * 2] = wch1;
            quint8 ch2 = (quint8)((word >> 8) & 0xff); // HIBYTE
            ushort wch2 = Translate_BK_Unicode(ch2);
            if (ch2 < 32) wch2 = 0x00b7;
            wchars[j * 2 + 1] = wch2;

            address += 2;
            x += m_PostionIncrement;
        }
        painter.setPen(colorText);

        // Draw characters at right
        int xch = x + cxChar;
        for (int i = 0; i < 16; i++)  // One by one, to keep them over the highlight with any font metrics
            painter.drawText(xch + i * cxChar, y, QString(QChar(wchars[i])));

        y += cyLine;
        if (y > this->height()) break;
    }  // Draw lines

    // Draw focus rect
    if (hasFocus())
    {
        QStyleOptionFocusRect option;
        option.initFrom(this);
        option.state |= QStyle::State_KeyboardFocusChange;
        option.backgroundColor = QColor(Qt::gray);
        option.rect = !rectCurrent.isNull() ? rectCurrent :
                QRect(MEMVIEW_LEFT, cyLine + fontmetrics.descent(), 28 * cxChar + 8 * m_PostionIncrement, cyLine * pageSize());
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, this);
    }
}

void QMemoryView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_G:
        event->accept();
        gotoAddress();
        break;
    case Qt::Key_B:
    case Qt::Key_W:
        event->accept();
        changeWordByteMode();
        break;
    case Qt::Key_H:
    case Qt::Key_O:
        event->accept();
        changeNumeralMode();
        break;

    case Qt::Key_Escape:
        event->accept();
        Global_getMainWindow()->focusConsole();
        break;

    case Qt::Key_Home:
        event->accept();
        moveCurrentAddress(0);
        break;
    case Qt::Key_End:
        event->accept();
        moveCurrentAddress(0177776);
        break;
    case Qt::Key_Left:
        event->accept();
        moveCurrentAddress(m_wCurrentAddress - 2);
        break;
    case Qt::Key_Right:
        event->accept();
        moveCurrentAddress(m_wCurrentAddress + 2);
        break;
    case Qt::Key_Up:
        event->accept();
        moveCurrentAddress(m_wCurrentAddress - 16);
        break;
    case Qt::Key_Down:
        event->accept();
        moveCurrentAddress(m_wCurrentAddress + 16);
        break;

    case Qt::Key_PageUp:
        event->accept();
        scrollBy(-pageSize() * 16);
        moveCurrentAddress(m_wCurrentAddress - pageSize() * 16);
        break;
    case Qt::Key_PageDown:
        event->accept();
        scrollBy(pageSize() * 16);
        moveCurrentAddress(m_wCurrentAddress + pageSize() * 16);
        break;

    default:
        QWidget::keyPressEvent(event);
        break;
    }
}

void QMemoryView::wheelEvent(QWheelEvent * event)
{
    QPoint delta = event->angleDelta();
    if (delta.y() == 0)
        return;
    event->accept();

    int steps = -delta.y() / 60;
    scrollBy(steps * 16);
}


//////////////////////////////////////////////////////////////////////
