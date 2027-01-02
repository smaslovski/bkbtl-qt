#include "stdafx.h"
#include <QAction>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopWidget>
#include <QDockWidget>
#include <QFileDialog>
#include <QGuiApplication>
#include <QLabel>
#include <QMessageBox>
#include <QScreen>
#include <QSettings>
#include <QSignalMapper>
#include <QTimer>
#include <QVBoxLayout>
#include "main.h"
#include "mainwindow.h"
#include "mcpserver.h"
#include "mcptools.h"
#include "ui_mainwindow.h"
#include "qdialogs.h"
#include "qscreen.h"
#include "qkeyboardview.h"
#include "qconsoleview.h"
#include "qdebugview.h"
#include "qdisasmview.h"
#include "qinstrhistoryview.h"
#include "qmemoryview.h"
#include "qmemorymapview.h"
#include "qspriteview.h"
#include "qteletypeview.h"
#include "qtapeview.h"
#include "videorec.h"
#include "faketape.h"
#include "qscripting.h"
#include "Emulator.h"

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    this->setWindowTitle(tr("BK Back to Life"));

    // Assign signals
    QObject::connect(ui->actionSaveStateImage, SIGNAL(triggered()), this, SLOT(saveStateImage()));
    QObject::connect(ui->actionLoadStateImage, SIGNAL(triggered()), this, SLOT(loadStateImage()));
    QObject::connect(ui->actionFileLoadBin, SIGNAL(triggered()), this, SLOT(fileLoadBin()));
    QObject::connect(ui->actionFileScreenshot, SIGNAL(triggered()), this, SLOT(saveScreenshot()));
    QObject::connect(ui->actionFileScreenshotAs, SIGNAL(triggered()), this, SLOT(saveScreenshotAs()));
    QObject::connect(ui->actionFileScreenshotToClipboard, SIGNAL(triggered()), this, SLOT(screenshotToClipboard()));
    QObject::connect(ui->actionFileRecordVideo, SIGNAL(triggered()), this, SLOT(recordVideo()));
    QObject::connect(ui->actionScriptRun, SIGNAL(triggered()), this, SLOT(scriptRun()));
    QObject::connect(ui->actionFileExit, SIGNAL(triggered()), this, SLOT(close()));
    QObject::connect(ui->actionEmulatorRun, SIGNAL(triggered()), this, SLOT(emulatorRun()));
    QObject::connect(ui->actionEmulatorReset, SIGNAL(triggered()), this, SLOT(emulatorReset()));
    QObject::connect(ui->actionEmulatorAutostart, SIGNAL(triggered()), this, SLOT(emulatorAutostart()));
    QObject::connect(ui->actionEmulatorColorScreen, SIGNAL(triggered()), this, SLOT(emulatorColorScreen()));
    QObject::connect(ui->actionConfBK10Basic, SIGNAL(triggered()), this, SLOT(configurationBK0010Basic()));
    QObject::connect(ui->actionConfBK10Focal, SIGNAL(triggered()), this, SLOT(configurationBK0010Focal()));
    QObject::connect(ui->actionConfBK10Fdd, SIGNAL(triggered()), this, SLOT(configurationBK0010Fdd()));
    QObject::connect(ui->actionConfBK11, SIGNAL(triggered()), this, SLOT(configurationBK0011()));
    QObject::connect(ui->actionConfBK11Fdd, SIGNAL(triggered()), this, SLOT(configurationBK0011Fdd()));
    QObject::connect(ui->actionConfVM1G, SIGNAL(triggered()), this, SLOT(configurationVM1G()));
    QObject::connect(ui->actionDebugConsoleView, SIGNAL(triggered()), this, SLOT(debugConsoleView()));
    QObject::connect(ui->actionDebugDisasmView, SIGNAL(triggered()), this, SLOT(debugDisasmView()));
    QObject::connect(ui->actionDebugInstrHistoryView, SIGNAL(triggered()), this, SLOT(debugInstrHistoryView()));
    QObject::connect(ui->actionDebugMemoryView, SIGNAL(triggered()), this, SLOT(debugMemoryView()));
    QObject::connect(ui->actionDebugMemoryMapView, SIGNAL(triggered()), this, SLOT(debugMemoryMapView()));
    QObject::connect(ui->actionDebugSpriteViewer, SIGNAL(triggered()), this, SLOT(debugSpriteViewer()));
    QObject::connect(ui->actionDebugSubtitles, SIGNAL(triggered()), this, SLOT(debugSubtitles()));
    QObject::connect(ui->actionDebugTeletypeView, SIGNAL(triggered()), this, SLOT(debugTeletypeView()));
    QObject::connect(ui->actionDebugStepInto, SIGNAL(triggered()), this, SLOT(debugStepInto()));
    QObject::connect(ui->actionDebugStepOver, SIGNAL(triggered()), this, SLOT(debugStepOver()));
    QObject::connect(ui->actionDebugStepOut, SIGNAL(triggered()), this, SLOT(debugStepOut()));
    QObject::connect(ui->actionDebugClearConsole, SIGNAL(triggered()), this, SLOT(debugClearConsole()));
    QObject::connect(ui->actionDebugRemoveAllBreakpoints, SIGNAL(triggered()), this, SLOT(debugRemoveAllBreakpoints()));
    QObject::connect(ui->actionDebugMcpServer, SIGNAL(triggered()), this, SLOT(debugMcpServer()));
    QObject::connect(ui->actionHelpAbout, SIGNAL(triggered()), this, SLOT(helpAbout()));
    QObject::connect(ui->actionHelpAboutQt, SIGNAL(triggered()), qApp, SLOT(aboutQt()));
    QObject::connect(ui->actionViewKeyboard, SIGNAL(triggered()), this, SLOT(viewKeyboard()));
    QObject::connect(ui->actionViewTape, SIGNAL(triggered()), this, SLOT(viewTape()));
    QObject::connect(ui->actionViewScanlines, SIGNAL(triggered()), this, SLOT(viewScanlines()));
    QObject::connect(ui->actionViewScanlineOpacity, SIGNAL(triggered()), this, SLOT(viewScanlineOpacity()));
    QObject::connect(ui->actionSoundEnabled, SIGNAL(triggered()), this, SLOT(soundEnabled()));
    QObject::connect(ui->actionSoundCovox, SIGNAL(triggered()), this, SLOT(soundCovox()));
    QObject::connect(ui->actionSoundCovoxStereo, SIGNAL(triggered()), this, SLOT(soundCovoxStereo()));
    QObject::connect(ui->actionSoundAY, SIGNAL(triggered()), this, SLOT(soundAY()));
    QObject::connect(ui->actionNumPadJoystick, SIGNAL(triggered()), this, SLOT(numPadJoystick()));

    QSignalMapper* mapScreenMode = new QSignalMapper(this);
    mapScreenMode->setMapping(ui->actionEmulatorScreen0, 0);
    mapScreenMode->setMapping(ui->actionEmulatorScreen1, 1);
    mapScreenMode->setMapping(ui->actionEmulatorScreen2, 2);
    mapScreenMode->setMapping(ui->actionEmulatorScreen3, 3);
    mapScreenMode->setMapping(ui->actionEmulatorScreen4, 4);
    mapScreenMode->setMapping(ui->actionEmulatorScreen5, 5);
    mapScreenMode->setMapping(ui->actionEmulatorScreen6, 6);
    mapScreenMode->setMapping(ui->actionEmulatorScreen7, 7);
    mapScreenMode->setMapping(ui->actionEmulatorScreen8, 8);
    mapScreenMode->setMapping(ui->actionEmulatorScreen9, 9);
    mapScreenMode->setMapping(ui->actionEmulatorScreen10, 10);
    mapScreenMode->setMapping(ui->actionEmulatorScreen11, 11);
    QObject::connect(mapScreenMode, SIGNAL(mapped(int)), this, SLOT(emulatorScreenMode(int)));
    QObject::connect(ui->actionEmulatorScreen0, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen1, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen2, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen3, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen4, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen5, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen6, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen7, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen8, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen9, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen10, SIGNAL(triggered()), mapScreenMode, SLOT(map()));
    QObject::connect(ui->actionEmulatorScreen11, SIGNAL(triggered()), mapScreenMode, SLOT(map()));

    QSignalMapper* mapFloppy = new QSignalMapper(this);
    mapFloppy->setMapping(ui->actionDrivesFloppy0, 0);
    mapFloppy->setMapping(ui->actionDrivesFloppy1, 1);
    mapFloppy->setMapping(ui->actionDrivesFloppy2, 2);
    mapFloppy->setMapping(ui->actionDrivesFloppy3, 3);
    QObject::connect(mapFloppy, SIGNAL(mapped(int)), this, SLOT(emulatorFloppy(int)));
    QObject::connect(ui->actionDrivesFloppy0, SIGNAL(triggered()), mapFloppy, SLOT(map()));
    QObject::connect(ui->actionDrivesFloppy1, SIGNAL(triggered()), mapFloppy, SLOT(map()));
    QObject::connect(ui->actionDrivesFloppy2, SIGNAL(triggered()), mapFloppy, SLOT(map()));
    QObject::connect(ui->actionDrivesFloppy3, SIGNAL(triggered()), mapFloppy, SLOT(map()));

    ui->actionDebugStepOver->setShortcuts({ QKeySequence(Qt::Key_F10), QKeySequence(Qt::SHIFT + Qt::Key_F11) });

    m_mcpServer = new McpServer(this);
    m_videoRecorder = new VideoRecorder(this);
    QObject::connect(m_videoRecorder, &VideoRecorder::failed, this, &MainWindow::videoFailed, Qt::QueuedConnection);

    // Views
    m_screen = new QEmulatorScreen();
    m_keyboard = new QKeyboardView();
    m_console = new QConsoleView();
    m_debug = new QDebugView(this);
    m_disasm = new QDisasmView();
    m_instrHistory = new QInstrHistoryView();
    m_memory = new QMemoryView();
    m_memoryMap = new QMemoryMapView();
    m_okMemoryMapShown = false;
    m_sprites = nullptr;
    m_teletype = new QTeletypeView();
    m_tape = new QTapeView();

    // Prepare the layout
    QVBoxLayout *vboxlayout = new QVBoxLayout;
    vboxlayout->setMargin(0);
    vboxlayout->setSpacing(0);
    vboxlayout->addWidget(ui->mainToolBar);  // No alignment: an aligned item takes the spare height
    vboxlayout->addWidget(m_screen);
    vboxlayout->addWidget(m_keyboard);
    ui->centralWidget->setLayout(vboxlayout);
    updateCentralWidgetSize();

    m_dockDebug = new QDockWidget(tr("Debug"));
    m_dockDebug->setObjectName("dockDebug");
    m_dockDebug->setWidget(m_debug);
    m_dockDebug->setFeatures(m_dockDebug->features() & ~QDockWidget::DockWidgetClosable);
    m_dockDisasm = new QDockWidget(tr("Disassembly"));
    m_dockDisasm->setObjectName("dockDisasm");
    m_dockDisasm->setWidget(m_disasm);
    m_dockInstrHistory = new QDockWidget(tr("Instruction History"));
    m_dockInstrHistory->setObjectName("dockInstrHistory");
    m_dockInstrHistory->setWidget(m_instrHistory);
    m_dockMemory = new QDockWidget(tr("Memory"));
    m_dockMemory->setObjectName("dockMemory");
    m_dockMemory->setWidget(m_memory);
    m_memory->updateWindowText();
    m_dockMemoryMap = new QDockWidget(tr("Memory Map"));
    m_dockMemoryMap->setObjectName("dockMemoryMap");
    m_dockMemoryMap->setWidget(m_memoryMap);
    m_dockConsole = new QDockWidget(tr("Debug Console"));
    m_dockConsole->setObjectName("dockConsole");
    m_dockConsole->setWidget(m_console);
    m_dockConsole->setFeatures(m_dockConsole->features() & ~QDockWidget::DockWidgetClosable);
    m_dockTeletype = new QDockWidget("Teletype");
    m_dockTeletype->setObjectName("dockTeletype");
    m_dockTeletype->setWidget(m_teletype);
    m_dockTape = new QDockWidget("Tape");
    m_dockTape->setObjectName("dockTape");
    m_dockTape->setWidget(m_tape);

    this->setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    this->setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    this->addDockWidget(Qt::RightDockWidgetArea, m_dockDebug, Qt::Vertical);
    this->addDockWidget(Qt::RightDockWidgetArea, m_dockDisasm, Qt::Vertical);
    this->addDockWidget(Qt::RightDockWidgetArea, m_dockInstrHistory, Qt::Vertical);
    this->splitDockWidget(m_dockDisasm, m_dockInstrHistory, Qt::Horizontal);  // Instruction History is to the right of Disasm
    this->addDockWidget(Qt::RightDockWidgetArea, m_dockMemory, Qt::Vertical);
    this->addDockWidget(Qt::RightDockWidgetArea, m_dockMemoryMap, Qt::Vertical);
    this->splitDockWidget(m_dockMemory, m_dockMemoryMap, Qt::Horizontal);  // Memory Map is to the right of Memory
    this->addDockWidget(Qt::BottomDockWidgetArea, m_dockTape, Qt::Vertical);
    this->addDockWidget(Qt::BottomDockWidgetArea, m_dockConsole, Qt::Vertical);
    this->addDockWidget(Qt::BottomDockWidgetArea, m_dockTeletype);

    // The central widget size limit depends on whether a dock is shown
    for (QDockWidget* dock : findChildren<QDockWidget*>())
    {
        QObject::connect(dock, &QDockWidget::visibilityChanged, this, &MainWindow::updateCentralWidgetSize);
        QObject::connect(dock, &QDockWidget::topLevelChanged, this, &MainWindow::updateCentralWidgetSize);
        QObject::connect(dock, &QDockWidget::dockLocationChanged, this, &MainWindow::updateCentralWidgetSize);
    }

    m_statusLabelInfo = new QLabel(this);
    m_statusLabelFrames = new QLabel(this);
    m_statusLabelUptime = new QLabel(this);
    statusBar()->addWidget(m_statusLabelInfo, 600);
    m_statusLabelVideo = new QLabel(this);
    m_statusLabelVideo->setStyleSheet("color: red");
    m_statusLabelVideo->hide();
    statusBar()->addPermanentWidget(m_statusLabelVideo, 150);
    statusBar()->addPermanentWidget(m_statusLabelFrames, 150);
    statusBar()->addPermanentWidget(m_statusLabelUptime, 150);

    this->setFocusProxy(m_screen);

    autoStartProcessed = false;
    m_frameLeftover = 0;
    m_frameLastNs = 0;
}

MainWindow::~MainWindow()
{
    delete ui;
    delete m_screen;
    delete m_keyboard;
    delete m_console;
    delete m_debug;
    delete m_disasm;
    delete m_instrHistory;
    delete m_memory;
    delete m_memoryMap;
    delete m_sprites;
    delete m_teletype;
    delete m_dockConsole;
    delete m_dockDebug;
    delete m_dockDisasm;
    delete m_dockInstrHistory;
    delete m_dockMemory;
    delete m_dockMemoryMap;
    delete m_dockTeletype;
    delete m_dockTape;
    delete m_statusLabelInfo;
    delete m_statusLabelFrames;
    delete m_statusLabelUptime;
    delete m_statusLabelVideo;
}

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);

    // Process Autostart/Autoboot on first show event
    if (!autoStartProcessed)
    {
        if (Settings_GetAutostart())
        {
            QTimer::singleShot(0, this, SLOT(emulatorRun()));
        }

        autoStartProcessed = true;
    }
}

void MainWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    switch (e->type())
    {
    case QEvent::LanguageChange:
        ui->retranslateUi(this);
        break;
    default:
        break;
    }
}

void MainWindow::closeEvent(QCloseEvent * event)
{
    saveSettings(Global_getSettings());

    QString error;
    if (!stopVideo(&error))
        AlertWarning(error);

    QMainWindow::closeEvent(event);
}

void MainWindow::saveSettings(QSettings * settings)
{
    Global_getSettings()->setValue("MainWindow/ScreenMode", m_screen->mode());

    settings->setValue("MainWindow/Geometry", saveGeometry());
    settings->setValue("MainWindow/WindowState", saveState());

    settings->setValue("MainWindow/KeyboardView", m_keyboard->isVisible());
    settings->setValue("MainWindow/ConsoleView", m_dockConsole->isVisible());
    settings->setValue("MainWindow/DebugView", m_dockDebug->isVisible());
    settings->setValue("MainWindow/DisasmView", m_dockDisasm->isVisible());
    settings->setValue("MainWindow/InstrHistoryView", m_dockInstrHistory->isVisible());
    settings->setValue("MainWindow/MemoryView", m_dockMemory->isVisible());
    settings->setValue("MainWindow/MemoryMapView", m_dockMemoryMap->isVisible());
    settings->setValue("MainWindow/TeletypeView", m_dockTeletype->isVisible());
    settings->setValue("MainWindow/TapeView", m_dockTape->isVisible());
}

void MainWindow::restoreSettings(QSettings * settings)
{
    applyScanlines();
    int scrViewMode = Global_getSettings()->value("MainWindow/ScreenMode").toInt();
    m_screen->setMode(scrViewMode);

    updateCentralWidgetSize();

    QByteArray geometry = Global_getSettings()->value("MainWindow/Geometry").toByteArray();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    if (isMaximized())  //HACK for restoring maximized window, see https://bugreports.qt.io/browse/QTBUG-46620
        setGeometry(QApplication::desktop()->availableGeometry(this));
    restoreState(Global_getSettings()->value("MainWindow/WindowState").toByteArray());

    m_keyboard->setVisible(settings->value("MainWindow/KeyboardView", true).toBool());
    m_dockConsole->setVisible(settings->value("MainWindow/ConsoleView", false).toBool());
    m_dockDebug->setVisible(settings->value("MainWindow/DebugView", false).toBool());
    m_dockDisasm->setVisible(settings->value("MainWindow/DisasmView", false).toBool());
    m_dockInstrHistory->setVisible(settings->value("MainWindow/InstrHistoryView", false).toBool());
    m_dockMemory->setVisible(settings->value("MainWindow/MemoryView", false).toBool());
    m_dockMemoryMap->setVisible(settings->value("MainWindow/MemoryMapView", false).toBool());
    m_dockTeletype->setVisible(settings->value("MainWindow/TeletypeView", false).toBool());
    m_dockTape->setVisible(settings->value("MainWindow/TapeView", false).toBool());

    bool sound = Settings_GetSound();
    ui->actionSoundEnabled->setChecked(sound);
    Emulator_SetSound(sound);  // Not only the check mark: the emulator starts with the sound off
    Emulator_SetCovox(Settings_GetSoundCovox());
    Emulator_SetSoundAY(Settings_GetSoundAY());
}

void MainWindow::updateMenu()
{
    ui->actionEmulatorRun->setChecked(g_okEmulatorRunning);
    ui->actionEmulatorAutostart->setChecked(Settings_GetAutostart());
    ui->actionSoundCovox->setChecked(Settings_GetSoundCovox() == COVOX_MONO);
    ui->actionSoundCovoxStereo->setChecked(Settings_GetSoundCovox() == COVOX_STEREO);
    ui->actionSoundAY->setChecked(Settings_GetSoundAY());
    ui->actionNumPadJoystick->setChecked(Settings_GetNumPadJoystick());
    ui->actionDebugMcpServer->setChecked(m_mcpServer->isActive());
    ui->actionFileRecordVideo->setChecked(m_videoRecorder->isActive());
    ui->actionFileRecordVideo->setText(m_videoRecorder->isActive() ? tr("Stop Recording Video") : tr("Record Video..."));

    ui->actionViewKeyboard->setChecked(m_keyboard->isVisible());
    ui->actionViewTape->setChecked(m_dockTape->isVisible());

    ui->actionEmulatorScreen0->setChecked(m_screen->mode() == 0);
    ui->actionEmulatorScreen1->setChecked(m_screen->mode() == 1);
    ui->actionEmulatorScreen2->setChecked(m_screen->mode() == 2);
    ui->actionEmulatorScreen3->setChecked(m_screen->mode() == 3);
    ui->actionEmulatorScreen4->setChecked(m_screen->mode() == 4);
    ui->actionEmulatorScreen5->setChecked(m_screen->mode() == 5);
    ui->actionEmulatorScreen6->setChecked(m_screen->mode() == 6);
    ui->actionEmulatorScreen7->setChecked(m_screen->mode() == 7);
    ui->actionEmulatorScreen8->setChecked(m_screen->mode() == 8);
    ui->actionEmulatorScreen9->setChecked(m_screen->mode() == 9);
    ui->actionEmulatorScreen10->setChecked(m_screen->mode() == 10);
    ui->actionEmulatorScreen11->setChecked(m_screen->mode() == 11);
    const bool okScanlines = Emulator_HasScanlines(m_screen->mode());
    ui->actionViewScanlines->setEnabled(okScanlines);
    ui->actionViewScanlines->setChecked(Settings_GetScanlines());
    ui->actionViewScanlineOpacity->setEnabled(okScanlines && Settings_GetScanlines());
    ui->actionEmulatorColorScreen->setIcon(QIcon(
            (m_screen->mode() & 1) ? ":/images/iconScreenColor.svg" : ":/images/iconScreenBW.svg" ));

    ui->actionConfBK10Basic->setChecked(g_nEmulatorConfiguration == BK_CONF_BK0010_BASIC);
    ui->actionConfBK10Focal->setChecked(g_nEmulatorConfiguration == BK_CONF_BK0010_FOCAL);
    ui->actionConfBK10Fdd->setChecked(g_nEmulatorConfiguration == BK_CONF_BK0010_FDD);
    ui->actionConfBK11->setChecked(g_nEmulatorConfiguration == BK_CONF_BK0011);
    ui->actionConfBK11Fdd->setChecked(g_nEmulatorConfiguration == BK_CONF_BK0011_FDD);
    ui->actionConfVM1G->setChecked(Settings_GetVM1G());

    ui->actionDrivesFloppy0->setIcon(QIcon(
            g_pBoard->IsFloppyImageAttached(0) ? ":/images/iconFloppy.svg" : ":/images/iconFloppySlot.svg" ));
    ui->actionDrivesFloppy1->setIcon(QIcon(
            g_pBoard->IsFloppyImageAttached(1) ? ":/images/iconFloppy.svg" : ":/images/iconFloppySlot.svg" ));
    ui->actionDrivesFloppy2->setIcon(QIcon(
            g_pBoard->IsFloppyImageAttached(2) ? ":/images/iconFloppy.svg" : ":/images/iconFloppySlot.svg" ));
    ui->actionDrivesFloppy3->setIcon(QIcon(
            g_pBoard->IsFloppyImageAttached(3) ? ":/images/iconFloppy.svg" : ":/images/iconFloppySlot.svg" ));

    ui->actionDebugConsoleView->setChecked(m_console->isVisible());
    ui->actionDebugDisasmView->setChecked(m_dockDisasm->isVisible());
    ui->actionDebugInstrHistoryView->setChecked(m_dockInstrHistory->isVisible());
    ui->actionDebugMemoryView->setChecked(m_dockMemory->isVisible());
    ui->actionDebugMemoryMapView->setChecked(m_dockMemoryMap->isVisible());
    ui->actionDebugTeletypeView->setChecked(m_dockTeletype->isVisible());

    if (m_debug != nullptr)
        m_debug->updateToolbar();
}

void MainWindow::updateAllViews()
{
    Emulator_OnUpdate();

    if (m_debug != nullptr)
        m_debug->updateData();
    if (m_disasm != nullptr)
        m_disasm->updateData();
    if (m_instrHistory != nullptr)
        m_instrHistory->updateData();
    if (m_memory != nullptr)
        m_memory->updateData();
    if (m_memoryMap != nullptr)
        m_memoryMap->updateData();
    if (m_sprites != nullptr)
        m_sprites->updateData();
    if (m_console != nullptr)
        m_console->updatePrompt();

    m_screen->repaint();
    if (m_debug != nullptr)
        m_debug->repaint();
    if (m_disasm != nullptr)
        m_disasm->repaint();
    if (m_instrHistory != nullptr)
        m_instrHistory->repaint();
    if (m_memory != nullptr)
        m_memory->repaint();

    updateMenu();
}

void MainWindow::redrawDebugView()
{
    if (m_debug != nullptr)
    {
        m_debug->updateLayout();
        m_debug->repaint();
    }
}
void MainWindow::redrawDisasmView()
{
    if (m_disasm != nullptr)
        m_disasm->repaint();
}

void MainWindow::focusConsole()
{
    m_console->activate();
}

void MainWindow::updateWindowText()
{
    if (g_okEmulatorRunning)
        this->setWindowTitle(tr("BK Back to Life [run]"));
    else
        this->setWindowTitle(tr("BK Back to Life [stop]"));
}

bool MainWindow::isWavTapeInUse() const
{
    return !m_dockTape->isHidden() || m_tape->isTapeInserted();
}

void MainWindow::showUptime(int uptimeMillisec)
{
    int seconds = (int) (uptimeMillisec % 60);
    int minutes = (int) (uptimeMillisec / 60 % 60);
    int hours   = (int) (uptimeMillisec / 3600 % 60);

    char buffer[20];
    _snprintf(buffer, 20, "%02d:%02d:%02d", hours, minutes, seconds);
    m_statusLabelUptime->setText(tr("Uptime: %1").arg(buffer));

    updateVideoStatus();
}
void MainWindow::showFps(double framesPerSecond)
{
    if (framesPerSecond <= 0)
    {
        m_statusLabelFrames->setText("");
    }
    else
    {
        double speed = framesPerSecond / FRAMERATE * 100.0;
        char buffer[16];
        _snprintf(buffer, 16, "%03.f%%", speed);
        m_statusLabelFrames->setText(buffer);
    }
}

void MainWindow::fileLoadBin()
{
    // Open file dialog
    QFileDialog dlg;
    dlg.setWindowTitle(tr("Load BIN Image"));
    dlg.setNameFilter(tr("BK binary images (*.bin *.BIN);;All files (*)"));  // Both cases: the GTK dialog matches case-sensitively
    if (dlg.exec() == QDialog::Rejected)
        return;

    QString strFileName = dlg.selectedFiles().at(0);
    const char * sFileName = qPrintable(strFileName);

    // Load BIN header
    FILE* fpBin = ::fopen(sFileName, "rb");
    if (fpBin == nullptr)
    {
        AlertWarning(tr("Failed to open file."));
        return;
    }
    unsigned char bufHeader[4];
    size_t dwBytesRead = ::fread(bufHeader, 1, 4, fpBin);
    if (dwBytesRead != 4)
    {
        ::fclose(fpBin);
        AlertWarning(tr("Failed to read file."));
        return;
    }

    // Calculate baseAddress / dataSize
    quint16 baseAddress = *((quint16*)bufHeader);
    quint16 dataSize = *(((quint16*)bufHeader) + 1);

    // Ask user
    char bufMessage[100];
    _snprintf(bufMessage, 100,
            "Loading BIN image from file.\n\nBase address: %06o\nData size: %06o\n\nProceed?",
            baseAddress, dataSize);
    if (!AlertOkCancel(bufMessage))
    {
        ::fclose(fpBin);
        return;
    }

    // Load file data
    quint32 bytesToRead = dataSize;
    quint16 memoryBytes = (dataSize + 1) & 0xfffe;
    void* pBuffer = ::malloc(memoryBytes);
    dwBytesRead = ::fread(pBuffer, 1, bytesToRead, fpBin);
    if (dwBytesRead != bytesToRead)
    {
        ::fclose(fpBin);
        AlertWarning(tr("Failed to read file."));
        return;
    }

    ::fclose(fpBin);

    // Copy data to BK memory
    quint16 address = baseAddress;
    quint16* pData = (quint16*)pBuffer;
    while (address < baseAddress + memoryBytes)
    {
        quint16 value = *pData++;
        g_pBoard->SetRAMWord(address, value);
        address += 2;
    }

    ::free(pBuffer);
}

void MainWindow::saveStateImage()
{
    QFileDialog dlg;
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setWindowTitle(tr("Save State Image"));
    dlg.setNameFilter(tr("BK state images (*.bkst)"));
    if (dlg.exec() == QDialog::Rejected)
        return;

    QString strFileName = dlg.selectedFiles().at(0);

    saveStateImage(strFileName);
}
void MainWindow::saveStateImage(const QString& strFileName)
{
    const char * sFileName = qPrintable(strFileName);
    Emulator_SaveImage(sFileName);
}
void MainWindow::loadStateImage()
{
    QFileDialog dlg;
    dlg.setWindowTitle(tr("Load State Image"));
    dlg.setNameFilter(tr("BK state images (*.bkst)"));
    if (dlg.exec() == QDialog::Rejected)
        return;

    QString strFileName = dlg.selectedFiles().at(0);

    loadStateImage(strFileName);
}
void MainWindow::loadStateImage(const QString& strFileName)
{
    const char * sFileName = qPrintable(strFileName);
    Emulator_LoadImage(sFileName);

    updateMenu();
    updateAllViews();
}

void MainWindow::saveScreenshot()
{
    QString strFileName = QString("%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMddhhmmsszzz"));

    saveScreenshot(strFileName);
}
void MainWindow::saveScreenshotAs()
{
    QFileDialog dlg;
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setWindowTitle(tr("Save Screenshot"));
    dlg.setNameFilter(tr("PNG images (*.png)"));
    if (dlg.exec() == QDialog::Rejected)
        return;

    QString strFileName = dlg.selectedFiles().at(0);

    saveScreenshot(strFileName);
}
void MainWindow::saveScreenshot(const QString& strFileName)
{
    QImage image = m_screen->getScreenshot();
    image.save(strFileName, "PNG", -1);
}

void MainWindow::screenshotToClipboard()
{
    QImage image = m_screen->getScreenshot();

    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->clear();
    clipboard->setImage(image);
}

void MainWindow::recordVideo()
{
    QString error;
    if (m_videoRecorder->isActive())
    {
        const QString fileName = m_videoRecorder->fileName();
        if (stopVideo(&error))
            statusBar()->showMessage(tr("The video is saved to %1").arg(fileName), 10000);
        else
            AlertWarning(error);
        return;
    }

    QFileDialog dlg;
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setWindowTitle(tr("Record Video"));
    QStringList filters(tr("AVI video, lossless (*.avi)"));
    if (VideoRecorder::isMp4Available())
        filters.prepend(tr("MP4 video (*.mp4)"));
    dlg.setNameFilters(filters);
    // Also when the other type is selected. Qt emits the signal with an empty string too, when the dialog opens
    auto setSuffix = [&dlg](const QString& filter)
    {
        if (filter.contains("*.mp4"))
            dlg.setDefaultSuffix("mp4");
        else if (filter.contains("*.avi"))
            dlg.setDefaultSuffix("avi");
    };
    setSuffix(filters.first());
    QObject::connect(&dlg, &QFileDialog::filterSelected, setSuffix);
    // The dialogs of some desktops check the name without the added suffix, so the question is asked here
    dlg.setOption(QFileDialog::DontConfirmOverwrite);
    if (dlg.exec() == QDialog::Accepted)
    {
        setSuffix(dlg.selectedNameFilter());
        const QString fileName = dlg.selectedFiles().at(0);
        if ((!QFile::exists(fileName) || AlertOkCancel(tr("The file exists already. Replace it?\n%1").arg(fileName))) &&
                !startVideo(fileName, m_screen->mode(), -1, &error))
            AlertWarning(error);
    }
    updateMenu();  // The click has changed the check mark
}

bool MainWindow::startVideo(const QString& filename, int screenMode, int scanlines, QString* pError)
{
    const bool ok = m_videoRecorder->start(filename, screenMode, scanlines, pError);
    if (ok)
        Emulator_SetVideoRecorder(m_videoRecorder);
    updateVideoStatus();
    updateMenu();
    return ok;
}

bool MainWindow::stopVideo(QString* pError)
{
    if (!m_videoRecorder->isActive())
        return true;
    Emulator_SetVideoRecorder(nullptr);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = m_videoRecorder->stop(pError);
    QApplication::restoreOverrideCursor();
    updateVideoStatus();
    updateMenu();
    return ok;
}

// The recorder has stopped by itself
void MainWindow::videoFailed(const QString& message)
{
    if (!m_videoRecorder->isActive())  // Otherwise the next recording is on already
        Emulator_SetVideoRecorder(nullptr);
    updateVideoStatus();
    updateMenu();
    AlertWarning(message);
}

void MainWindow::updateVideoStatus()
{
    const bool active = m_videoRecorder->isActive();
    if (active)
    {
        const int seconds = (int)m_videoRecorder->seconds();
        m_statusLabelVideo->setText(QString("REC %1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
    }
    m_statusLabelVideo->setVisible(active);
}

void MainWindow::helpAbout()
{
    QAboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::viewKeyboard()
{
    m_keyboard->setVisible(!m_keyboard->isVisible());
    updateMenu();
    updateCentralWidgetSize();
    shrinkToContents();
}

void MainWindow::viewTape()
{
    m_dockTape->setVisible(!m_dockTape->isVisible());
    updateMenu();
    shrinkToContents();
}

void MainWindow::emulatorFrame()
{
    if (FakeTape_IsBusy())
        return;  // Called from the file dialog, which is open in the middle of a frame

    // The assistant works while the user looks at another window
    if (!g_okEmulatorRunning || (!isActiveWindow() && !m_mcpServer->isActive()))
    {
        m_frameElapsed.invalidate();  // Pause pacing; no catch-up burst on resume
        return;
    }

    // The timer ticks faster than FRAMERATE; run only as many frames as real time allows,
    // so the emulation runs at true FRAMERATE regardless of the timer granularity and jitter
    if (!m_frameElapsed.isValid())
    {
        m_frameElapsed.start();
        m_frameLeftover = 0;
        m_frameLastNs = 0;
    }
    // In nanoseconds: restart() gives whole milliseconds, and the fractions it dropped on each
    // timer tick made the emulation, and the sound it makes, about 5% slower than real time
    qint64 nowNs = m_frameElapsed.nsecsElapsed();
    m_frameLeftover += (nowNs - m_frameLastNs) / 1000000.0;
    m_frameLastNs = nowNs;

    const double frameMs = 1000.0 / FRAMERATE;
    int framesToRun = (int)(m_frameLeftover / frameMs);
    if (framesToRun <= 0)
        return;
    if (framesToRun > 4)  // Limit work per tick; the unrun time stays in the accumulator to catch up
        framesToRun = 4;

    int framesRun = 0;
    for (int i = 0; i < framesToRun; i++)
    {
        McpTools_ProcessKeys();
        if (!Emulator_SystemFrame())
        {
            Emulator_Stop(Emulator_GetStopReason());  // Breakpoint hit
            break;
        }
        framesRun++;
    }
    m_frameLeftover -= framesRun * frameMs;  // Subtract only what ran, so a brief overload catches up
    if (m_frameLeftover > frameMs * 8)       // Bound the backlog if truly CPU-bound
        m_frameLeftover = frameMs * 8;

    m_screen->repaint();
}

void MainWindow::emulatorRun()
{
    if (g_okEmulatorRunning)
    {
        this->setWindowTitle(tr("BK Back to Life"));
        Emulator_Stop();
    }
    else
    {
        this->setWindowTitle(tr("BK Back to Life [run]"));
        Emulator_Start();
    }
    updateMenu();
}

void MainWindow::emulatorReset()
{
    Emulator_Reset();

    m_screen->repaint();
}

void MainWindow::emulatorAutostart()
{
    Settings_SetAutostart(!Settings_GetAutostart());
    updateMenu();
}

void MainWindow::soundEnabled()
{
    bool sound = ui->actionSoundEnabled->isChecked();
    Emulator_SetSound(sound);
    Settings_SetSound(sound);
}

// Covox and Covox Stereo: at most one of the two is checked
void MainWindow::soundCovox()
{
    int mode = (Settings_GetSoundCovox() == COVOX_MONO) ? COVOX_OFF : COVOX_MONO;
    Settings_SetSoundCovox(mode);
    Emulator_SetCovox(mode);
    updateMenu();
}

void MainWindow::soundCovoxStereo()
{
    int mode = (Settings_GetSoundCovox() == COVOX_STEREO) ? COVOX_OFF : COVOX_STEREO;
    Settings_SetSoundCovox(mode);
    Emulator_SetCovox(mode);
    updateMenu();
}

void MainWindow::numPadJoystick()
{
    Settings_SetNumPadJoystick(!Settings_GetNumPadJoystick());
    m_screen->releaseJoystick();
    updateMenu();
}

void MainWindow::soundAY()
{
    bool ay = !Settings_GetSoundAY();
    Settings_SetSoundAY(ay);
    Emulator_SetSoundAY(ay);
    updateMenu();
}

void MainWindow::emulatorColorScreen()
{
    int newMode = m_screen->mode() ^ 1;
    emulatorScreenMode(newMode);
}

void MainWindow::emulatorScreenMode(int mode)
{
    if (mode < 0 || mode > 11) return;

    m_screen->setMode(mode);
    updateMenu();

    updateCentralWidgetSize();
    growToContents();
    shrinkToContents();
}

void MainWindow::applyScanlines()
{
    Emulator_SetScanlines(Settings_GetScanlines() ? Settings_GetScanlineOpacity() : 0);
    m_screen->repaint();
}

void MainWindow::viewScanlines()
{
    Settings_SetScanlines(!Settings_GetScanlines());
    applyScanlines();
    updateMenu();
}

void MainWindow::viewScanlineOpacity()
{
    QScanlinesDialog dialog(this, Settings_GetScanlineOpacity());
    QObject::connect(&dialog, &QScanlinesDialog::opacityChanged, this, [this](int opacity)
    {
        Emulator_SetScanlines(opacity);
        m_screen->repaint();
    });
    if (dialog.exec() == QDialog::Accepted)
        Settings_SetScanlineOpacity(dialog.opacity());
    applyScanlines();
}

// After the screen or the keyboard got smaller, fit the window to them instead of keeping an empty area.
// Not for a maximized or full-screen window, and not while a dock is shown: the user sized the debugger layout.
void MainWindow::shrinkToContents()
{
    if (isMaximized() || isFullScreen())
        return;
    // On Wayland the compositor sizes the window. Qt 5 does not know when it is tiled, and a tiling
    // compositor such as Hyprland stretches a smaller buffer to the tile instead of resizing the window.
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;
    if (isAnyDockShown())
        return;
    // Shrink only: a bigger screen mode grows the window by itself, through the minimum sizes.
    // Not adjustSize(), it limits the window to 2/3 of the screen and would cut the toolbar on a small screen.
    // The layouts are updated later, by an event; the hint must already see a hidden keyboard or dock
    ui->centralWidget->layout()->activate();
    layout()->activate();
    QSize hint = sizeHint().expandedTo(minimumSizeHint());
    resize(size().boundedTo(hint));
}

// Shown docked docks in the given areas
bool MainWindow::isAnyDockShown(Qt::DockWidgetAreas areas) const
{
    for (QDockWidget* dock : findChildren<QDockWidget*>())
    {
        if (dock->isVisible() && !dock->isFloating() && (areas & dockWidgetArea(dock)))
            return true;
    }
    return false;
}

// After the screen got bigger, grow the window to show it at its native size, within the display.
// The minimum size no longer does it: it allows a scaled down screen. Same exceptions as shrinkToContents().
void MainWindow::growToContents()
{
    if (isMaximized() || isFullScreen())
        return;
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;
    ui->centralWidget->layout()->activate();
    layout()->activate();
    QSize available = screen()->availableGeometry().size() - (frameGeometry().size() - size());
    resize(size().expandedTo(sizeHint()).boundedTo(available));
}

// The central widget holds the toolbar, the screen and the keyboard, one above the other.
// The central widget is limited to the useful size of the screen and the keyboard only in a direction
// where docks are shown, so the docks get the rest of the window. In a direction without docks it fills
// the window: QMainWindow would leave an empty, unpainted area next to a smaller central widget.
void MainWindow::updateCentralWidgetSize()
{
    QSize screenMax = m_screen->usefulMaximumSize();
    QSize keyboardMax = m_keyboard->usefulMaximumSize();

    int maxwidth = QWIDGETSIZE_MAX;
    if (isAnyDockShown(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea))
        maxwidth = qMax(screenMax.width(), keyboardMax.width());

    int maxheight = QWIDGETSIZE_MAX;
    if (isAnyDockShown(Qt::TopDockWidgetArea | Qt::BottomDockWidgetArea))
    {
        maxheight = ui->mainToolBar->sizeHint().height() + screenMax.height();
        if (m_keyboard->isVisibleTo(this))
            maxheight += keyboardMax.height();
    }

    ui->centralWidget->setMaximumSize(maxwidth, maxheight);
}

void MainWindow::configurationBK0010Basic() { setConfiguration(BK_CONF_BK0010_BASIC); }
void MainWindow::configurationBK0010Focal() { setConfiguration(BK_CONF_BK0010_FOCAL); }
void MainWindow::configurationBK0010Fdd()   { setConfiguration(BK_CONF_BK0010_FDD); }
void MainWindow::configurationBK0011()      { setConfiguration(BK_CONF_BK0011); }
void MainWindow::configurationBK0011Fdd()   { setConfiguration(BK_CONF_BK0011_FDD); }
void MainWindow::configurationVM1G()
{
    // Ask user -- we have to reset machine to change the processor
    if (!AlertOkCancel(tr("A reset is required after changing the processor.\nProceed?")))
    {
        updateMenu();  // Revert the check mark toggled by the action
        return;
    }

    Settings_SetVM1G(!Settings_GetVM1G());

    // Reinitialize the current configuration to apply the processor variant
    Emulator_InitConfiguration(g_nEmulatorConfiguration);

    updateMenu();
    Global_UpdateAllViews();
}

void MainWindow::setConfiguration(int configuration)
{
    // Check if configuration changed
    if (g_nEmulatorConfiguration == configuration)
        return;

    // Ask user -- we have to reset machine to change configuration
    if (!AlertOkCancel(tr("A reset is required after changing the configuration.\nProceed?")))
        return;

    // Change configuration
    Emulator_InitConfiguration((BKConfiguration)configuration);

    Settings_SetConfiguration(configuration);

    updateMenu();
    Global_UpdateAllViews();
}

void MainWindow::emulatorFloppy(int slot)
{
    if (g_pBoard->IsFloppyImageAttached(slot))
    {
        g_pBoard->DetachFloppyImage(slot);
        Settings_SetFloppyFilePath(slot, nullptr);
    }
    else
    {
        QFileDialog dlg;
        dlg.setWindowTitle(tr("Attach Floppy Image to Drive %1:").arg(QChar('A' + slot)));
        dlg.setNameFilter(tr("BK floppy images (*.img *.bkd *.IMG *.BKD);;All files (*)"));  // Both cases: the GTK dialog matches case-sensitively
        if (dlg.exec() == QDialog::Rejected)
            return;

        QString strFileName = dlg.selectedFiles().at(0);
        const char * sFileName = qPrintable(strFileName);

        if (! g_pBoard->AttachFloppyImage(slot, sFileName))
        {
            AlertWarning(tr("Failed to attach the floppy image."));
            return;
        }

        Settings_SetFloppyFilePath(slot, sFileName);
    }

    updateMenu();
}

bool MainWindow::isDebugMode()
{
    return m_dockConsole->isVisible();
}

void MainWindow::focusScreen()
{
    m_screen->setFocus();
}

void MainWindow::debugConsoleView()
{
    bool okShow = !isDebugMode();
    m_dockConsole->setVisible(okShow);
    m_dockDebug->setVisible(okShow);
    m_dockDisasm->setVisible(okShow);
    m_dockInstrHistory->setVisible(okShow);
    m_dockMemory->setVisible(okShow);
    if (!okShow)
        m_okMemoryMapShown = !m_dockMemoryMap->isHidden();
    m_dockMemoryMap->setVisible(okShow && m_okMemoryMapShown);

    if (!okShow)
    {
        if (this->isMaximized())
            this->showNormal();
        shrinkToContents();
    }

    updateMenu();
}
void MainWindow::debugDisasmView()
{
    m_dockDisasm->setVisible(!m_dockDisasm->isVisible());
    updateMenu();
    shrinkToContents();
}
void MainWindow::debugInstrHistoryView()
{
    m_dockInstrHistory->setVisible(!m_dockInstrHistory->isVisible());
    updateMenu();
    shrinkToContents();
}
void MainWindow::debugMemoryView()
{
    m_dockMemory->setVisible(!m_dockMemory->isVisible());
    updateMenu();
    shrinkToContents();
}
void MainWindow::debugMemoryMapView()
{
    m_dockMemoryMap->setVisible(!m_dockMemoryMap->isVisible());
    updateMenu();
    shrinkToContents();
}
void MainWindow::debugSpriteViewer()
{
    if (m_sprites == nullptr)
        m_sprites = new QSpriteView(this);
    m_sprites->show();
    m_sprites->raise();
    m_sprites->activateWindow();
}
void MainWindow::debugSubtitles()
{
    m_disasm->showHideSubtitles();
}
void MainWindow::debugTeletypeView()
{
    m_dockTeletype->setVisible(!m_dockTeletype->isVisible());
    updateMenu();
    shrinkToContents();
}

void MainWindow::debugStepInto()
{
    if (!g_okEmulatorRunning)
        m_console->execConsoleCommand("s");
}
void MainWindow::debugStepOver()
{
    if (!g_okEmulatorRunning)
        m_console->execConsoleCommand("so");
}
void MainWindow::debugStepOut()
{
    if (!g_okEmulatorRunning)
        m_console->execConsoleCommand("sr");
}

void MainWindow::debugClearConsole()
{
    m_console->clear();
}

void MainWindow::debugRemoveAllBreakpoints()
{
    m_console->execConsoleCommand("bc");
}

void MainWindow::printToTeletype(const QString & message)
{
    if (m_teletype != nullptr)
    {
        m_teletype->print(message);
    }
}

void MainWindow::scriptRun()
{
    if (g_okEmulatorRunning)
        emulatorRun();  // Stop the emulator

    QFileDialog dlg;
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setWindowTitle(tr("Run Script"));
    dlg.setNameFilter(tr("Script files (*.js)"));
    if (dlg.exec() == QDialog::Rejected)
        return;

    QString strFileName = dlg.selectedFiles().at(0);
    QFile file(strFileName);
    file.open(QIODevice::ReadOnly);
    QString strScript = file.readAll();

    QScriptWindow window(this);
    window.runScript(strScript);
}

QString MainWindow::consoleExecute(const QStringList& lines)
{
    return m_console->execute(lines);
}

void MainWindow::startMcpServer(quint16 port)
{
    if (m_mcpServer->start(port))
        consolePrint(tr("  MCP server: http://127.0.0.1:%1/mcp").arg(port));
    else
        AlertWarning(tr("Failed to start the MCP server on port %1:\n%2").arg(port).arg(m_mcpServer->errorString()));
    updateMenu();
}

void MainWindow::debugMcpServer()
{
    if (m_mcpServer->isActive())
    {
        m_mcpServer->stop();
        consolePrint(tr("  MCP server is off."));
        updateMenu();
    }
    else
        startMcpServer(Settings_GetMcpPort());
    Settings_SetMcpServer(m_mcpServer->isActive());
}

void MainWindow::consolePrint(const QString &message)
{
    m_console->printLine(message);
}
