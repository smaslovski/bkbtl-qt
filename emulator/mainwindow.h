#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QElapsedTimer>

class QEmulatorScreen;
class QKeyboardView;
class QConsoleView;
class QDebugView;
class QDisasmView;
class QInstrHistoryView;
class QMemoryView;
class QMemoryMapView;
class QSpriteView;
class QTeletypeView;
class QTapeView;
class QLabel;
class QSettings;
class McpServer;
class VideoRecorder;

namespace Ui
{
    class MainWindow;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

public:
    void updateMenu();
    void updateAllViews();
    void redrawDebugView();
    void redrawDisasmView();
    void updateWindowText();
    void saveSettings(QSettings *);
    void restoreSettings(QSettings *);
    void printToTeletype(const QString&);
    void showUptime(int uptimeMillisec);
    // The Tape window is open or has a WAV file, so the BK tape is not for .BIN files
    bool isWavTapeInUse() const;
    void showFps(double framesPerSecond);
    bool isDebugMode();
    void focusScreen();
    void focusConsole();
    QString consoleExecute(const QStringList& lines);  // Commands of the debugger console; returns the output
    void startMcpServer(quint16 port);
    // The screen and the sound go to the file .mp4 or .avi until stopVideo(). Return false and the message if failed
    // scanlines: -1 = as in the window, also when it changes
    bool startVideo(const QString& filename, int screenMode, int scanlines, QString* pError);
    bool stopVideo(QString* pError);
    const VideoRecorder* videoRecorder() const { return m_videoRecorder; }

public:
    void saveStateImage(const QString& filename);
    void loadStateImage(const QString& filename);
    void saveScreenshot(const QString& filename);

public slots:
    void saveStateImage();
    void loadStateImage();
    void fileLoadBin();
    void saveScreenshot();
    void saveScreenshotAs();
    void screenshotToClipboard();
    void recordVideo();
    void videoFailed(const QString& message);
    void helpAbout();
    void emulatorFrame();
    void emulatorRun();
    void emulatorReset();
    void emulatorAutostart();
    void emulatorColorScreen();
    void emulatorScreenMode(int mode);
    void viewScanlines();
    void viewScanlineOpacity();
    void configurationBK0010Basic();
    void configurationBK0010Focal();
    void configurationBK0010Fdd();
    void configurationBK0011();
    void configurationBK0011Fdd();
    void configurationVM1G();
    void emulatorFloppy(int slot);
    void debugConsoleView();
    void debugDisasmView();
    void debugInstrHistoryView();
    void debugMemoryView();
    void debugMemoryMapView();
    void debugSpriteViewer();
    void debugSubtitles();
    void debugTeletypeView();
    void debugStepInto();
    void debugStepOver();
    void debugStepOut();
    void debugClearConsole();
    void debugRemoveAllBreakpoints();
    void debugMcpServer();
    void viewKeyboard();
    void viewTape();
    void soundEnabled();
    void soundCovox();
    void soundCovoxStereo();
    void soundAY();
    void numPadJoystick();
    void scriptRun();
    void consolePrint(const QString&);

protected:
    void showEvent(QShowEvent *);
    void changeEvent(QEvent *);
    void closeEvent(QCloseEvent *);

private:
    Ui::MainWindow *ui;
    bool autoStartProcessed;

    QEmulatorScreen *m_screen;
    QKeyboardView *m_keyboard;
    QConsoleView *m_console;
    QDockWidget* m_dockConsole;
    QDebugView *m_debug;
    QDockWidget* m_dockDebug;
    QDisasmView *m_disasm;
    QDockWidget* m_dockDisasm;
    QInstrHistoryView *m_instrHistory;
    QDockWidget* m_dockInstrHistory;
    QMemoryView * m_memory;
    QDockWidget* m_dockMemory;
    QMemoryMapView * m_memoryMap;
    QDockWidget* m_dockMemoryMap;
    bool m_okMemoryMapShown;  // The Memory Map was open when the debug views were hidden
    QSpriteView * m_sprites;  // Created on the first use
    QTeletypeView * m_teletype;
    QDockWidget* m_dockTeletype;
    QTapeView * m_tape;
    QDockWidget* m_dockTape;

    McpServer* m_mcpServer;
    VideoRecorder* m_videoRecorder;

    QLabel* m_statusLabelInfo;
    QLabel* m_statusLabelFrames;
    QLabel* m_statusLabelUptime;
    QLabel* m_statusLabelVideo;  // Shown only while the video is being recorded

    QElapsedTimer m_frameElapsed;  // Wall-clock pacing for emulatorFrame()
    double m_frameLeftover;        // Accumulated milliseconds not yet turned into frames
    qint64 m_frameLastNs;          // m_frameElapsed time of the last emulatorFrame() call, in nanoseconds

    void setConfiguration(int configuration);
    void updateVideoStatus();
    void applyScanlines();
    void updateCentralWidgetSize();
    void shrinkToContents();
    void growToContents();
    bool isAnyDockShown(Qt::DockWidgetAreas areas = Qt::AllDockWidgetAreas) const;
};

#endif // MAINWINDOW_H
