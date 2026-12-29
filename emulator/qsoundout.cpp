#include "qsoundout.h"
#include <QAudioFormat>

// Delays, in sample frames (one frame is a left and a right sample)
static const int BACKEND_BUFFER_FRAMES = SAMPLERATE * 60 / 1000;  // Audio backend buffer: 60 ms
static const int RING_MAX_FRAMES = SAMPLERATE * 150 / 1000;       // More in the ring: the emulator runs ahead...
static const int RING_TARGET_FRAMES = SAMPLERATE * 60 / 1000;     // ...drop the oldest sound down to 60 ms
static const int RING_SIZE = (RING_MAX_FRAMES + 1) * CHANNELS;

QSoundOut::QSoundOut()
{
    m_audio = nullptr;
    m_ring.resize(RING_SIZE);
    m_ringRead = m_ringCount = 0;
    m_lastLeft = m_lastRight = 0;

    QAudioFormat fmt;
    fmt.setSampleRate(SAMPLERATE);
    fmt.setChannelCount(CHANNELS);
    fmt.setSampleSize(SAMPLESIZE);
    fmt.setByteOrder(QAudioFormat::LittleEndian);
    fmt.setCodec("audio/pcm");
    fmt.setSampleType(QAudioFormat::SignedInt);

    // Unbuffered: QIODevice would otherwise read ahead 16 KB (186 ms) at a time, more than the ring holds
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);

    // The audio output and its refill timer run in the audio thread
    m_thread.setObjectName("Sound");
    moveToThread(&m_thread);
    m_thread.start(QThread::TimeCriticalPriority);
    QMetaObject::invokeMethod(this, [this, fmt]
    {
        m_audio = new QAudioOutput(fmt, this);
        m_audio->setBufferSize(BACKEND_BUFFER_FRAMES * CHANNELS * (SAMPLESIZE / 8));
        m_audio->start(this);
    }, Qt::BlockingQueuedConnection);
}

QSoundOut::~QSoundOut()
{
    QMetaObject::invokeMethod(this, [this]
    {
        m_audio->stop();
        delete m_audio;
        m_audio = nullptr;
    }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    close();
}

// Called by the audio backend; never leaves it short, so the stream does not stop and restart
qint64 QSoundOut::readData(char *data, qint64 maxlen)
{
    qint16* out = reinterpret_cast<qint16*>(data);
    int frames = int(maxlen / (CHANNELS * sizeof(qint16)));

    QMutexLocker locker(&m_lock);
    for (int i = 0; i < frames; i++)
    {
        if (m_ringCount > 0)
        {
            m_lastLeft = m_ring[m_ringRead];
            m_lastRight = m_ring[m_ringRead + 1];
            m_ringRead = (m_ringRead + CHANNELS) % RING_SIZE;
            m_ringCount -= CHANNELS;
        }
        *out++ = m_lastLeft;
        *out++ = m_lastRight;
    }
    return qint64(frames) * CHANNELS * sizeof(qint16);
}

qint64 QSoundOut::writeData(const char * /*data*/, qint64 /*len*/)
{
    return -1;  // Read only
}

void QSoundOut::FeedDAC(unsigned short left, unsigned short right)
{
    QMutexLocker locker(&m_lock);
    if (m_ringCount >= RING_MAX_FRAMES * CHANNELS)
    {
        // The emulator ran ahead of the sound card clock: drop the oldest sound, keep the delay short
        int drop = m_ringCount - RING_TARGET_FRAMES * CHANNELS;
        m_ringRead = (m_ringRead + drop) % RING_SIZE;
        m_ringCount -= drop;
    }
    int write = (m_ringRead + m_ringCount) % RING_SIZE;
    m_ring[write] = qint16(left);
    m_ring[write + 1] = qint16(right);
    m_ringCount += CHANNELS;
}
