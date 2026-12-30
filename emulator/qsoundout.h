#ifndef QSOUNDOUT_H
#define QSOUNDOUT_H

#include <QAudioOutput>
#include <QIODevice>
#include <QMutex>
#include <QThread>
#include <QVector>

#define SAMPLERATE          22050
#define SAMPLESIZE          16
#define CHANNELS            2

// Sound output in pull mode: the emulator feeds samples into a ring buffer, the audio backend reads them
// when it needs them. The ring keeps a bounded amount of sound, so the delay stays short.
// The audio output lives in its own thread: in the GUI thread, emulator frames and repaints delayed
// the refills of the short backend buffer, so it ran dry now and then and the delay kept growing.
// FeedDAC() may be called from any thread.
class QSoundOut : public QIODevice
{
    Q_OBJECT
public:
    QSoundOut();  // No parent: the object moves to the audio thread
    ~QSoundOut();

    void FeedDAC(unsigned short left, unsigned short right);
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char *data, qint64 maxlen) override;
    qint64 writeData(const char *data, qint64 len) override;

private:
    QThread m_thread;
    QAudioOutput * m_audio;
    QMutex  m_lock;
    QVector<qint16> m_ring;  // Interleaved stereo samples
    int m_ringRead;          // Index of the oldest sample
    int m_ringCount;         // Samples in the ring
    qint16 m_lastLeft, m_lastRight;  // Repeated when the ring runs dry, the BK speaker keeps its level
    bool m_buffering;        // Holding the last level until the ring has its cushion again
    double m_fillAverage;    // Average ring fill, in frames, for the drift correction
    int m_adjustCounter = 0; // Frames since the last dropped or repeated sample
};

#endif // QSOUNDOUT_H
