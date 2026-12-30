#include "qsoundout.h"
#include <QAudioFormat>

// Delays, in sample frames (one frame is a left and a right sample)
// Audio backend buffer: 50 ms, in the low-latency category (see below). The Qt PulseAudio backend
// refills it from a timer, one period at a time. With the default 20 ms periods the refills now and then
// came 40 ms apart, and a 60 ms buffer ran dry and clicked once a minute or so; 100 ms was safe, but
// the beeper came late when typing. With 10 ms periods the refills are at most 30 ms apart.
static const int BACKEND_BUFFER_FRAMES = SAMPLERATE * 50 / 1000;
static const int RING_TARGET_FRAMES = SAMPLERATE * 50 / 1000;     // Cushion kept in the ring: 50 ms
static const int RING_BAND_FRAMES = SAMPLERATE * 10 / 1000;       // No drift correction within 10 ms of the target
static const int RING_MAX_FRAMES = SAMPLERATE * 300 / 1000;       // More in the ring: drop the oldest down to the target
static const int RING_SIZE = (RING_MAX_FRAMES + 1) * CHANNELS;

QSoundOut::QSoundOut()
{
    m_audio = nullptr;
    m_ring.resize(RING_SIZE);
    m_ringRead = m_ringCount = 0;
    m_lastLeft = m_lastRight = 0;
    m_buffering = true;
    m_fillAverage = 0.0;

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
        m_audio->setCategory("game");  // Qt PulseAudio backend: low-latency mode, 10 ms periods instead of 20 ms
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

// Called by the audio backend; never leaves it short, so the stream does not stop and restart.
// The emulator delivers a frame's 441 samples at once, every 20 ms, so without a cushion the ring
// runs dry at the slightest delay of a frame, and the held level breaks a continuous sound (COVOX).
// So playback waits until the ring holds RING_TARGET_FRAMES, at the start and after the ring ran dry.
// The emulator keeps to the system clock, the sound card to its own: to hold the cushion, a sample
// is dropped or repeated now and then, spread over the block, while the average fill is off target.
qint64 QSoundOut::readData(char *data, qint64 maxlen)
{
    qint16* out = reinterpret_cast<qint16*>(data);
    int frames = int(maxlen / (CHANNELS * sizeof(qint16)));

    QMutexLocker locker(&m_lock);

    int ringFrames = m_ringCount / CHANNELS;
    if (m_buffering && ringFrames >= RING_TARGET_FRAMES)
    {
        m_buffering = false;
        m_fillAverage = ringFrames;
    }

    // Drift correction: +1 drops samples, -1 repeats them; 1 in 1000 (0.1%), 1 in 100 when far off
    int adjust = 0, adjustStep = 0;
    if (!m_buffering)
    {
        // Average over about a second: the fill rises by 441 frames every 20 ms and falls in between
        double weight = double(frames) / SAMPLERATE;
        if (weight > 1.0) weight = 1.0;
        m_fillAverage += (ringFrames - m_fillAverage) * weight;
        double excess = m_fillAverage - RING_TARGET_FRAMES;
        if (excess > RING_BAND_FRAMES || excess < -RING_BAND_FRAMES)
        {
            adjust = (excess > 0) ? 1 : -1;
            adjustStep = (excess > 4 * RING_BAND_FRAMES || excess < -4 * RING_BAND_FRAMES) ? 100 : 1000;
        }
    }

    for (int i = 0; i < frames; i++)
    {
        if (!m_buffering && m_ringCount == 0)
            m_buffering = true;  // Ran dry: hold the level until the cushion is back
        if (!m_buffering)
        {
            bool tick = false;
            if (adjust != 0 && ++m_adjustCounter >= adjustStep)
            {
                tick = true;
                m_adjustCounter = 0;
            }
            if (tick && adjust > 0 && m_ringCount > CHANNELS)
            {
                // Drop one sample
                m_ringRead = (m_ringRead + CHANNELS) % RING_SIZE;
                m_ringCount -= CHANNELS;
            }
            m_lastLeft = m_ring[m_ringRead];
            m_lastRight = m_ring[m_ringRead + 1];
            if (!(tick && adjust < 0))  // Repeat one sample: leave it in the ring for the next frame
            {
                m_ringRead = (m_ringRead + CHANNELS) % RING_SIZE;
                m_ringCount -= CHANNELS;
            }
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
        // Far ahead of the sound card, after a burst of catch-up frames: drop the oldest sound
        int drop = m_ringCount - RING_TARGET_FRAMES * CHANNELS;
        m_ringRead = (m_ringRead + drop) % RING_SIZE;
        m_ringCount -= drop;
    }
    int write = (m_ringRead + m_ringCount) % RING_SIZE;
    m_ring[write] = qint16(left);
    m_ring[write + 1] = qint16(right);
    m_ringCount += CHANNELS;
}
