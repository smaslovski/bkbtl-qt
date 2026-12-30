#include "stdafx.h"
#include <QtGui>
#include "qscreen.h"
#include "Emulator.h"

QEmulatorScreen::QEmulatorScreen(QWidget *parent) :
    QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);

    m_image = nullptr;
    m_mode = 0;
    m_joystickHeld = 0;

    createDisplay();
}

QEmulatorScreen::~QEmulatorScreen()
{
    delete m_image;
}

void QEmulatorScreen::setMode(int mode)
{
    if (m_mode == mode) return;

    m_mode = mode;

    createDisplay();

    this->repaint();
}

QImage QEmulatorScreen::getScreenshot()
{
    QImage image(*m_image);
    return image;
}

void QEmulatorScreen::createDisplay()
{
    if (m_image != nullptr)
    {
        delete m_image;
        m_image = nullptr;
    }

    int cxScreenWidth, cyScreenHeight;
    Emulator_GetScreenSize(m_mode, &cxScreenWidth, &cyScreenHeight);

    m_image = new QImage(cxScreenWidth, cyScreenHeight, QImage::Format_RGB32);

    // The image is scaled down when there is no room for its native size, so a big screen mode
    // still fits a small display: the minimum is the image scaled down to at most 512 pixels wide
    QSize minimum = m_image->size();
    if (minimum.width() > 512)
        minimum.scale(512, cyScreenHeight, Qt::KeepAspectRatio);
    setMinimumSize(minimum + QSize(8, 8));
    updateGeometry();
}

QSize QEmulatorScreen::sizeHint() const
{
    return m_image->size() + QSize(8, 8);
}

QSize QEmulatorScreen::usefulMaximumSize() const
{
    return QSize(std::max(m_image->width() + 100, 1024), m_image->height() + 24);
}

void QEmulatorScreen::paintEvent(QPaintEvent * /*event*/)
{
    Emulator_PrepareScreenRGB32(m_image->bits(), m_mode);

    // Native size when there is room, else scaled down keeping the proportions; centered
    QSize size = m_image->size();
    QSize room = this->size() - QSize(8, 8);
    bool scaled = size.width() > room.width() || size.height() > room.height();
    if (scaled)
        size.scale(room.expandedTo(QSize(1, 1)), Qt::KeepAspectRatio);
    QRect rcImage(QPoint((this->width() - size.width()) / 2, (this->height() - size.height()) / 2), size);

    QPainter painter(this);
    if (scaled)
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(rcImage, *m_image);

    painter.setClipRegion(QRegion(rect()).subtracted(rcImage));
    painter.fillRect(rect(), QColor(115, 115, 115));
}

// The joystick scan code for a key of the numeric keypad, or 0; the same with NumLock on and off
static quint8 NumPadKeyToJoystick(const QKeyEvent *event)
{
    if ((event->modifiers() & Qt::KeypadModifier) == 0)
        return 0;
#ifdef Q_OS_MACOS
    // On macOS the arrow keys have the keypad flag too
    if (event->nativeVirtualKey() >= 123 && event->nativeVirtualKey() <= 126)
        return 0;
#endif
    switch (event->key())
    {
    case Qt::Key_8: case Qt::Key_Up:       return BK_KEY_JOYSTICK_UP;
    case Qt::Key_2: case Qt::Key_Down:     return BK_KEY_JOYSTICK_DOWN;
    case Qt::Key_4: case Qt::Key_Left:     return BK_KEY_JOYSTICK_LEFT;
    case Qt::Key_6: case Qt::Key_Right:    return BK_KEY_JOYSTICK_RIGHT;
    case Qt::Key_7: case Qt::Key_Home:     return BK_KEY_JOYSTICK_BUTTON1;
    case Qt::Key_1: case Qt::Key_End:      return BK_KEY_JOYSTICK_BUTTON2;
    case Qt::Key_9: case Qt::Key_PageUp:   return BK_KEY_JOYSTICK_BUTTON3;
    case Qt::Key_3: case Qt::Key_PageDown: return BK_KEY_JOYSTICK_BUTTON4;
    }
    return 0;
}

void QEmulatorScreen::releaseJoystick()
{
    for (int i = 0; i < 8; i++)
    {
        if (m_joystickHeld & (1 << i))
            Emulator_KeyEvent(BK_KEY_JOYSTICK_BUTTON1 + i, false);
    }
    m_joystickHeld = 0;
}

// The key releases go to another widget from now on
void QEmulatorScreen::focusOutEvent(QFocusEvent *event)
{
    releaseJoystick();
    QWidget::focusOutEvent(event);
}

void QEmulatorScreen::keyPressEvent(QKeyEvent *event)
{
    if (! g_okEmulatorRunning) return;
    if (event->isAutoRepeat()) return;

    if (event->key() == Qt::Key_CapsLock)  // ЗАГЛ / СТР: toggle the keyboard controller case latch
    {
        bool lower = (g_pBoard->GetKeyboardRegister() & KEYB_LOWERREG) != 0;
        Emulator_KeyEvent(lower ? BK_KEY_UPPER : BK_KEY_LOWER, true);
        Emulator_KeyEvent(lower ? BK_KEY_UPPER : BK_KEY_LOWER, false);
        event->accept();
        return;
    }

    quint8 joystick = NumPadKeyToJoystick(event);
    if (joystick != 0 && Settings_GetNumPadJoystick())
    {
        m_joystickHeld |= 1 << (joystick - BK_KEY_JOYSTICK_BUTTON1);
        Emulator_KeyEvent(joystick, true);
        event->accept();
        return;
    }

    BkKey bkkey = TranslateQtKeyToBkKey(event->key());
    if (bkkey.scan == 0) return;

    quint8 modifiers = QtModifiersToBk(event->modifiers());
    if (bkkey.shift == BkKey::ShiftAdd)
        modifiers |= BK_KEYMOD_SHIFT;
    else if (bkkey.shift == BkKey::ShiftNone)
        modifiers &= ~BK_KEYMOD_SHIFT;
    Emulator_KeyEvent(bkkey.scan, true, modifiers);
    event->accept();
}

// Tab is the BK ТАБ key while the emulator runs, not a move to the next widget
bool QEmulatorScreen::focusNextPrevChild(bool next)
{
    if (g_okEmulatorRunning)
        return false;
    return QWidget::focusNextPrevChild(next);
}

void QEmulatorScreen::keyReleaseEvent(QKeyEvent *event)
{
    quint8 joystick = NumPadKeyToJoystick(event);
    quint8 joystickBit = (joystick != 0) ? 1 << (joystick - BK_KEY_JOYSTICK_BUTTON1) : 0;
    if (m_joystickHeld & joystickBit)
    {
        if (!event->isAutoRepeat())  // Auto-repeat sends releases too, the key is still down
        {
            m_joystickHeld &= ~joystickBit;
            Emulator_KeyEvent(joystick, false);
        }
        event->accept();
        return;
    }

    BkKey bkkey = TranslateQtKeyToBkKey(event->key());
    if (bkkey.scan == 0) return;

    Emulator_KeyEvent(bkkey.scan, false);
    event->accept();
}

// The BK keys of the Cyrillic letters, А to Я; the Latin letter of the same key in the comment
static const quint8 arrCyrillicToBk[32] =
{
    0101, 0102, 0127, 0107, 0104, 0105, 0126, 0132,  // А A, Б B, В W, Г G, Д D, Е E, Ж V, З Z
    0111, 0112, 0113, 0114, 0115, 0116, 0117, 0120,  // И I, Й J, К K, Л L, М M, Н N, О O, П P
    0122, 0123, 0124, 0125, 0106, 0110, 0103, 0136,  // Р R, С S, Т T, У U, Ф F, Х H, Ц C, Ч ^
    0133, 0135, 0137, 0131, 0130, 0134, 0100, 0121,  // Ш [, Щ ], Ъ _, Ы Y, Ь X, Э \, Ю @, Я Q
};

static quint8 CyrillicToBk(char16_t letter)
{
    return arrCyrillicToBk[letter - u'А'];
}

// In РУС mode, the host Latin letters and signs are the keys of the PC ЙЦУКЕН layout: A is Ф, comma is Б
static quint8 LatinKeyToRussianBk(int qtkey)
{
    // The Cyrillic letter on the PC key of each Latin letter, A to Z
    static const char16_t russianOfLatin[26] =
    {
        u'Ф', u'И', u'С', u'В', u'У', u'А', u'П', u'Р', u'Ш', u'О', u'Л', u'Д', u'Ь',  // A to M
        u'Т', u'Щ', u'З', u'Й', u'К', u'Ы', u'Е', u'Г', u'М', u'Ц', u'Ч', u'Н', u'Я',  // N to Z
    };
    if (qtkey >= Qt::Key_A && qtkey <= Qt::Key_Z)
        return CyrillicToBk(russianOfLatin[qtkey - Qt::Key_A]);
    switch (qtkey)
    {
    case Qt::Key_Comma:        case Qt::Key_Less:       return CyrillicToBk(u'Б');
    case Qt::Key_Period:       case Qt::Key_Greater:    return CyrillicToBk(u'Ю');
    case Qt::Key_Semicolon:    case Qt::Key_Colon:      return CyrillicToBk(u'Ж');
    case Qt::Key_Apostrophe:   case Qt::Key_QuoteDbl:   return CyrillicToBk(u'Э');
    case Qt::Key_BracketLeft:  case Qt::Key_BraceLeft:  return CyrillicToBk(u'Х');
    case Qt::Key_BracketRight: case Qt::Key_BraceRight: return CyrillicToBk(u'Ъ');
    }
    return 0;
}

// The BK key and НР for a character typed on the host: '!' is the 1 key with НР
static QEmulatorScreen::BkKey CharacterToBk(int qtkey)
{
    typedef QEmulatorScreen::BkKey K;
    if (qtkey >= Qt::Key_0 && qtkey <= Qt::Key_9)
        return { quint8(060 + qtkey - Qt::Key_0), K::ShiftNone };
    switch (qtkey)
    {
    case Qt::Key_Exclam:       return { 0061, K::ShiftAdd };   // !  1
    case Qt::Key_QuoteDbl:     return { 0062, K::ShiftAdd };   // "  2
    case Qt::Key_NumberSign:   return { 0063, K::ShiftAdd };   // #  3
    case Qt::Key_Dollar:       return { 0064, K::ShiftAdd };   // $  4, ¤ on the BK
    case Qt::Key_Percent:      return { 0065, K::ShiftAdd };   // %  5
    case Qt::Key_Ampersand:    return { 0066, K::ShiftAdd };   // &  6
    case Qt::Key_Apostrophe:   return { 0067, K::ShiftAdd };   // '  7
    case Qt::Key_ParenLeft:    return { 0070, K::ShiftAdd };   // (  8
    case Qt::Key_ParenRight:   return { 0071, K::ShiftAdd };   // )  9
    case Qt::Key_Semicolon:    return { 0073, K::ShiftNone };  // ;
    case Qt::Key_Plus:         return { 0073, K::ShiftAdd };   // +  ;
    case Qt::Key_Colon:        return { 0072, K::ShiftNone };  // :
    case Qt::Key_Asterisk:     return { 0072, K::ShiftAdd };   // *  :
    case Qt::Key_Minus:        return { 0055, K::ShiftNone };  // -
    case Qt::Key_Equal:        return { 0055, K::ShiftAdd };   // =  -
    case Qt::Key_Slash:        return { 0057, K::ShiftNone };  // /
    case Qt::Key_Question:     return { 0057, K::ShiftAdd };   // ?  /
    case Qt::Key_Period:       return { 0056, K::ShiftNone };  // .
    case Qt::Key_Greater:      return { 0056, K::ShiftAdd };   // >  .
    case Qt::Key_Comma:        return { 0054, K::ShiftNone };  // ,
    case Qt::Key_Less:         return { 0054, K::ShiftAdd };   // <  ,
    // The keys of the codes 0100-0137 follow the case latch like the letters: these with ЗАГЛ;
    // with СТР they give ` { | } ~ and 0177, which the BK has no other way to type
    case Qt::Key_At:           return { 0100, K::ShiftNone };  // @
    case Qt::Key_BracketLeft:  return { 0133, K::ShiftNone };  // [
    case Qt::Key_Backslash:    return { 0134, K::ShiftNone };  // backslash
    case Qt::Key_BracketRight: return { 0135, K::ShiftNone };  // ]
    case Qt::Key_AsciiCircum:  return { 0136, K::ShiftNone };  // ^
    case Qt::Key_Underscore:   return { 0137, K::ShiftNone };  // _
    }
    return { 0, K::ShiftHost };
}

QEmulatorScreen::BkKey QEmulatorScreen::TranslateQtKeyToBkKey(int qtkey)
{
    switch (qtkey)
    {
    case Qt::Key_Down:      return { 0033, BkKey::ShiftHost };
    case Qt::Key_Up:        return { 0032, BkKey::ShiftHost };
    case Qt::Key_Left:      return { 0010, BkKey::ShiftHost };
    case Qt::Key_Right:     return { 0031, BkKey::ShiftHost };
    case Qt::Key_Enter:     return { 0012, BkKey::ShiftHost };
    case Qt::Key_Return:    return { 0012, BkKey::ShiftHost };
    case Qt::Key_Tab:       return { 0211, BkKey::ShiftHost };  // ТАБ; 015 is СУ/М, set a tab stop
    case Qt::Key_Space:     return { 0040, BkKey::ShiftHost };
    case Qt::Key_Backspace: return { 0030, BkKey::ShiftHost };
    case Qt::Key_Home:      return { 0023, BkKey::ShiftHost };  // ВС
    case Qt::Key_PageUp:    return { 0016, BkKey::ShiftHost };  // РУС
    case Qt::Key_PageDown:  return { 0017, BkKey::ShiftHost };  // ЛАТ
    case Qt::Key_F1:        return { 0201, BkKey::ShiftHost };  // ПОВТ
    case Qt::Key_F2:        return { 0003, BkKey::ShiftHost };  // КТ
    case Qt::Key_F3:        return { 0231, BkKey::ShiftHost };  // =|=>
    case Qt::Key_F4:        return { 0026, BkKey::ShiftHost };  // |<==
    case Qt::Key_F5:        return { 0027, BkKey::ShiftHost };  // |==>
    case Qt::Key_F6:        return { 0202, BkKey::ShiftHost };  // ИНД СУ
    case Qt::Key_F7:        return { 0204, BkKey::ShiftHost };  // БЛОК РЕД
    case Qt::Key_F8:        return { 0220, BkKey::ShiftHost };  // ШАГ
    case Qt::Key_Delete:    return { 0014, BkKey::ShiftHost };  // СБР
    case Qt::Key_Pause:     return { BK_KEY_STOP, BkKey::ShiftHost };  // СТОП
    case Qt::Key_F12:       return { BK_KEY_STOP, BkKey::ShiftHost };  // СТОП
    }

    // Cyrillic letters, from a Russian host layout: the BK key with that letter, in РУС and ЛАТ mode
    if (qtkey == 0x0401)  // Ё
        qtkey = 0x0415;   // Е
    if (qtkey >= 0x0410 && qtkey <= 0x042F)
        return { CyrillicToBk(char16_t(qtkey)), BkKey::ShiftHost };

    // Latin letters: their case is the BK's, set by ЗАГЛ / СТР (Caps Lock); Shift (НР) does not change it
    bool rus = (g_pBoard->GetKeyboardRegister() & KEYB_LAT) == 0;
    if (rus)
    {
        quint8 scan = LatinKeyToRussianBk(qtkey);
        if (scan != 0)
            return { scan, BkKey::ShiftHost };
    }
    else if (qtkey >= Qt::Key_A && qtkey <= Qt::Key_Z)
        return { quint8(0101 + qtkey - Qt::Key_A), BkKey::ShiftHost };

    // Digits and signs: the character typed
    return CharacterToBk(qtkey);
}
