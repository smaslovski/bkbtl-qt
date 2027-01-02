/*  This file is part of BKBTL.
    Copyright (C) 2027 Stanislav Maslovski
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

// videorec.cpp  Recording of the BK screen and sound to a video file
//

#include "stdafx.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QStandardPaths>
#include "Emulator.h"
#include "qsoundout.h"
#include "videorec.h"

const int SAMPLES_PER_FRAME = SAMPLERATE / FRAMERATE;
const int SAMPLE_BYTES = CHANNELS * SAMPLESIZE / 8;

// A file AVI can't be longer than 4 GB
const qint64 AVI_MAXSIZE = Q_INT64_C(4000000000);

// The frames waiting for ffmpeg, in bytes. If there are more, the emulator waits too
const qint64 FFMPEG_MAXQUEUE = 64 * 1024 * 1024;
const int FFMPEG_TIMEOUT = 60000;  // Milliseconds without any progress


static void Put16(QByteArray& data, int value)
{
    data.append((char)(value & 0xff)).append((char)((value >> 8) & 0xff));
}
static void Put32(QByteArray& data, quint32 value)
{
    Put16(data, value & 0xffff);
    Put16(data, value >> 16);
}

static QString FindFfmpeg()
{
    const QString path = QStandardPaths::findExecutable("ffmpeg", QStringList(QCoreApplication::applicationDirPath()));
    return path.isEmpty() ? QStandardPaths::findExecutable("ffmpeg") : path;
}

// The screen has few colors even in the modes with the intermediate ones, and a picture with a palette
// is compressed several times faster
static QByteArray MakePng(const QImage& image)
{
    QImage result(image.size(), QImage::Format_Indexed8);
    QVector<QRgb> colors;
    QRgb color = 0;
    int index = -1;
    for (int y = 0; y < image.height() && colors.size() <= 256; y++)
    {
        const QRgb* pSource = (const QRgb*)image.constScanLine(y);
        uchar* pDest = result.scanLine(y);
        for (int x = 0; x < image.width(); x++)
        {
            if (index < 0 || pSource[x] != color)
            {
                color = pSource[x];
                index = colors.indexOf(color);
                if (index < 0)
                {
                    index = colors.size();
                    colors.append(color);
                }
            }
            pDest[x] = (uchar)index;
        }
    }
    if (colors.size() <= 256)
        result.setColorTable(colors);
    else
        result = image.convertToFormat(QImage::Format_RGB888);

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    result.save(&buffer, "PNG", 80);  // 80: fast compression
    return png;
}

//////////////////////////////////////////////////////////////////////


VideoRecorder::VideoRecorder(QObject* parent) :
    QObject(parent), m_active(false), m_mp4(false), m_screenMode(0), m_scanlines(-1), m_frames(0), m_moviSize(0)
{
}

VideoRecorder::~VideoRecorder()
{
    QString error;
    stop(&error);
}

bool VideoRecorder::isMp4Available()
{
    return !FindFfmpeg().isEmpty();
}

double VideoRecorder::seconds() const
{
    return m_frames / (double)FRAMERATE;
}

bool VideoRecorder::start(const QString& fileName, int screenMode, int scanlines, QString* pError)
{
    if (m_active)
    {
        *pError = tr("The video is being recorded already.");
        return false;
    }

    m_mp4 = fileName.endsWith(".mp4", Qt::CaseInsensitive);
    if (!m_mp4 && !fileName.endsWith(".avi", Qt::CaseInsensitive))
    {
        *pError = tr("The name of the video file must end with .mp4 or .avi");
        return false;
    }
    const QString ffmpeg = m_mp4 ? FindFfmpeg() : QString();
    if (m_mp4 && ffmpeg.isEmpty())
    {
        *pError = tr("The program ffmpeg is needed to record MP4, and it is not found. Without it, record AVI.");
        return false;
    }

    // ffmpeg would tell about it too, but too late
    m_file.setFileName(fileName);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        *pError = tr("Failed to create the file %1: %2").arg(fileName, m_file.errorString());
        return false;
    }

    int width, height;
    Emulator_GetScreenSize(screenMode, &width, &height);
    m_screenMode = screenMode;
    m_scanlines = scanlines;
    m_image = QImage(width, height, QImage::Format_RGB32);
    m_image.fill(Qt::black);
    m_previous = QImage();
    m_sound.clear();
    m_index.clear();
    m_frames = 0;
    m_moviSize = 0;
    m_fileName = fileName;

    if (m_mp4)
    {
        m_file.close();
        // The small modes are doubled: H.264 stores the colors with a half of the resolution
        const QSize size = m_image.size() * (height < 720 ? 2 : 1);
        QStringList args;
        args << "-hide_banner" << "-loglevel" << "error" << "-y" << "-f" << "avi" << "-i" << "-"
                // First enlarge the sharp pixels, then average their colors for the half resolution.
                // The players expect the colors by BT.709 in such a big picture
                << "-vf" << QString("scale=%1:%2:flags=neighbor,format=bgr0,scale=flags=area:out_color_matrix=bt709:out_range=tv,format=yuv420p,setsar=1")
                .arg(size.width()).arg(size.height())
                << "-colorspace" << "bt709" << "-color_primaries" << "bt709" << "-color_trc" << "bt709"
                << "-r" << QString::number(FRAMERATE)
                << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "18"
                << "-c:a" << "aac" << "-b:a" << "160k" << "-ar" << "44100"
                << "-movflags" << "+faststart" << "-f" << "mp4"
                << "file:" + fileName;  // The name may look like an option or a protocol
        m_ffmpeg.setStandardOutputFile(QProcess::nullDevice());
        m_ffmpeg.start(ffmpeg, args);
        if (!m_ffmpeg.waitForStarted())
        {
            *pError = tr("Failed to start ffmpeg: %1").arg(m_ffmpeg.errorString());
            return false;
        }
    }

    m_active = true;
    if (!write(makeHeader()))
    {
        m_active = false;
        complete(pError);
        return false;
    }
    return true;
}

bool VideoRecorder::stop(QString* pError)
{
    if (!m_active)
        return true;
    m_active = false;
    return complete(pError);
}

// Returns false and the message if the file is damaged
bool VideoRecorder::complete(QString* pError)
{
    if (m_mp4)
    {
        m_ffmpeg.closeWriteChannel();  // After all the waiting data
        while (m_ffmpeg.state() != QProcess::NotRunning && m_ffmpeg.bytesToWrite() > 0)
        {
            if (!m_ffmpeg.waitForBytesWritten(FFMPEG_TIMEOUT))
                break;
        }
        if (m_ffmpeg.state() != QProcess::NotRunning && !m_ffmpeg.waitForFinished(FFMPEG_TIMEOUT))
        {
            m_ffmpeg.kill();
            m_ffmpeg.waitForFinished();
            *pError = tr("ffmpeg does not respond.");
            return false;
        }
        if (m_ffmpeg.exitStatus() != QProcess::NormalExit || m_ffmpeg.exitCode() != 0)
        {
            *pError = ffmpegMessage();
            return false;
        }
        return true;
    }

    // Now the sizes are known: the index goes to the end, and the header is written again
    bool ok = m_file.error() == QFileDevice::NoError;
    QByteArray index("idx1");
    Put32(index, m_index.size());
    ok = ok && m_file.write(index) == index.size() && m_file.write(m_index) == m_index.size();
    const QByteArray header = makeHeader();
    ok = ok && m_file.seek(0) && m_file.write(header) == header.size() && m_file.flush();
    if (!ok)
        *pError = tr("Failed to write the file %1: %2").arg(m_fileName, m_file.errorString());
    m_file.close();
    return ok;
}

QString VideoRecorder::ffmpegMessage()
{
    const QString text = QString::fromLocal8Bit(m_ffmpeg.readAllStandardError()).trimmed();
    return tr("ffmpeg has failed to write the video.") + (text.isEmpty() ? QString() : "\n" + text.right(1000));
}

bool VideoRecorder::write(const QByteArray& data)
{
    if (!m_mp4)
        return m_file.write(data) == data.size();

    if (m_ffmpeg.state() != QProcess::Running || m_ffmpeg.write(data) != data.size())
        return false;
    while (m_ffmpeg.bytesToWrite() > FFMPEG_MAXQUEUE)
    {
        if (!m_ffmpeg.waitForBytesWritten(FFMPEG_TIMEOUT))
            return false;
    }
    return true;
}

bool VideoRecorder::writeChunk(const char* id, const QByteArray& data)
{
    QByteArray chunk(id, 4);
    Put32(chunk, data.size());
    if (!m_mp4)
    {
        m_index.append(id, 4);
        Put32(m_index, 0x10);  // Key frame
        Put32(m_index, (quint32)(m_moviSize + 4));  // From the word "movi"
        Put32(m_index, data.size());
    }
    chunk.append(data);
    if (data.size() & 1)
        chunk.append('\0');
    m_moviSize += chunk.size();
    return write(chunk);
}

// Everything before the first chunk. The size is always the same. For ffmpeg the lengths are not known,
// zeros there mean that the stream goes on until its end
QByteArray VideoRecorder::makeHeader() const
{
    const QSize size = m_image.size();
    const quint32 imageBytes = size.width() * size.height() * 4;

    QByteArray avih;
    Put32(avih, 1000000 / FRAMERATE);  // Microseconds per frame
    Put32(avih, 0);
    Put32(avih, 0);
    Put32(avih, m_mp4 ? 0x100 : 0x110);  // Interleaved, has the index
    Put32(avih, m_frames);
    Put32(avih, 0);
    Put32(avih, 2);                      // Streams
    Put32(avih, imageBytes);
    Put32(avih, size.width());
    Put32(avih, size.height());
    avih.append(16, '\0');

    QByteArray videoHeader("vids");
    videoHeader.append(m_mp4 ? QByteArray("DIB ") : QByteArray("MPNG"));
    videoHeader.append(12, '\0');
    Put32(videoHeader, 1);               // Rate / scale = frames per second
    Put32(videoHeader, FRAMERATE);
    Put32(videoHeader, 0);
    Put32(videoHeader, m_frames);
    Put32(videoHeader, imageBytes);
    Put32(videoHeader, 0xffffffff);
    Put32(videoHeader, 0);
    Put32(videoHeader, 0);
    Put16(videoHeader, size.width());
    Put16(videoHeader, size.height());

    QByteArray videoFormat;
    Put32(videoFormat, 40);
    Put32(videoFormat, size.width());
    Put32(videoFormat, m_mp4 ? -size.height() : size.height());  // Negative: the top line is the first
    Put16(videoFormat, 1);
    Put16(videoFormat, m_mp4 ? 32 : 24);
    videoFormat.append(m_mp4 ? QByteArray(4, '\0') : QByteArray("MPNG"));
    Put32(videoFormat, imageBytes);
    videoFormat.append(16, '\0');

    QByteArray soundHeader("auds");
    soundHeader.append(16, '\0');
    Put32(soundHeader, SAMPLE_BYTES);
    Put32(soundHeader, SAMPLERATE * SAMPLE_BYTES);
    Put32(soundHeader, 0);
    Put32(soundHeader, m_frames * SAMPLES_PER_FRAME);
    Put32(soundHeader, SAMPLES_PER_FRAME * SAMPLE_BYTES);
    Put32(soundHeader, 0xffffffff);
    Put32(soundHeader, SAMPLE_BYTES);
    soundHeader.append(8, '\0');

    QByteArray soundFormat;
    Put16(soundFormat, 1);  // PCM
    Put16(soundFormat, CHANNELS);
    Put32(soundFormat, SAMPLERATE);
    Put32(soundFormat, SAMPLERATE * SAMPLE_BYTES);
    Put16(soundFormat, SAMPLE_BYTES);
    Put16(soundFormat, SAMPLESIZE);

    auto chunk = [](const char* id, const QByteArray& data)
    {
        QByteArray result(id, 4);
        Put32(result, data.size());
        return result + data;
    };
    const QByteArray video = chunk("LIST", "strl" + chunk("strh", videoHeader) + chunk("strf", videoFormat));
    const QByteArray sound = chunk("LIST", "strl" + chunk("strh", soundHeader) + chunk("strf", soundFormat));
    const QByteArray list = chunk("LIST", "hdrl" + chunk("avih", avih) + video + sound);

    QByteArray header("RIFF");
    Put32(header, m_mp4 ? 0 : (quint32)(4 + list.size() + 12 + m_moviSize + 8 + m_index.size()));
    header += "AVI " + list + "LIST";
    Put32(header, m_mp4 ? 0 : (quint32)(4 + m_moviSize));
    return header + "movi";
}

void VideoRecorder::addSample(qint16 left, qint16 right)
{
    if (m_active)
        m_sound << left << right;
}

void VideoRecorder::addFrame()
{
    if (!m_active)
        return;

    // The first frame can be without its beginning, if the recording was started on pause
    while (m_sound.size() < SAMPLES_PER_FRAME * CHANNELS)
    {
        const qint16 left = m_sound.isEmpty() ? 0 : m_sound[m_sound.size() - 2];
        const qint16 right = m_sound.isEmpty() ? 0 : m_sound[m_sound.size() - 1];
        m_sound << left << right;
    }
    QByteArray sound;
    sound.reserve(SAMPLES_PER_FRAME * SAMPLE_BYTES);
    for (int i = 0; i < SAMPLES_PER_FRAME * CHANNELS; i++)
        Put16(sound, m_sound[i]);
    m_sound.clear();

    Emulator_PrepareScreenRGB32(m_image.bits(), m_screenMode, m_scanlines);
    QByteArray picture;  // An empty chunk in AVI means the same picture as before
    if (m_mp4)
        picture = QByteArray((const char*)m_image.constBits(), (int)m_image.sizeInBytes());
    else if (m_previous != m_image)
    {
        picture = MakePng(m_image);
        m_previous = m_image.copy();
    }

    QString error;
    if (!writeChunk("00dc", picture) || !writeChunk("01wb", sound))
    {
        m_active = false;
        const QString reason = m_mp4 ? QString() : m_file.errorString();
        if (complete(&error))
            error = tr("Failed to write the file %1: %2").arg(m_fileName, reason);
        emit failed(error);
        return;
    }
    m_frames++;

    if (!m_mp4 && m_moviSize + m_index.size() > AVI_MAXSIZE)
    {
        m_active = false;
        if (complete(&error))
            error = tr("The video has reached 4 GB, the limit of AVI, and it is complete: %1").arg(m_fileName);
        emit failed(error);
    }
}
