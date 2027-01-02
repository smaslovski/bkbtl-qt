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

// videorec.h  Recording of the BK screen and sound to a video file
//

#ifndef VIDEOREC_H
#define VIDEOREC_H

#include <QByteArray>
#include <QFile>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QVector>

// Two kinds of files:
// .mp4 - H.264 and AAC, for the web and the messengers; the program ffmpeg does the encoding
// .avi - lossless, the frames are PNG pictures; nothing else is needed
// The time in the video is the BK time: each frame has exactly its own sound, no matter how fast the emulator runs.
// On pause nothing is recorded.
class VideoRecorder : public QObject
{
    Q_OBJECT
public:
    explicit VideoRecorder(QObject* parent = nullptr);
    ~VideoRecorder();

    static bool isMp4Available();  // ffmpeg is found

    // The file is overwritten. screenMode, scanlines: how to draw the screen, see Emulator_PrepareScreenRGB32()
    bool start(const QString& fileName, int screenMode, int scanlines, QString* pError);
    bool stop(QString* pError);    // Complete the file; returns false if it is damaged
    bool isActive() const { return m_active; }
    QString fileName() const { return m_fileName; }
    double seconds() const;        // Recorded so far

    void addSample(qint16 left, qint16 right);  // For each sound sample
    void addFrame();               // After each frame

signals:
    void failed(const QString& message);  // The recording has stopped by itself. Comes from the middle of the emulation: use a queued connection

private:
    bool write(const QByteArray& data);
    bool writeChunk(const char* id, const QByteArray& data);
    QByteArray makeHeader() const;
    bool complete(QString* pError);
    QString ffmpegMessage();

private:
    bool        m_active;
    bool        m_mp4;
    QString     m_fileName;
    QFile       m_file;        // For .avi
    QProcess    m_ffmpeg;      // For .mp4; gets uncompressed AVI
    int         m_screenMode;
    int         m_scanlines;
    QImage      m_image;       // The current frame
    QImage      m_previous;    // The last written frame
    QVector<qint16> m_sound;   // Samples of the current frame, left and right
    quint32     m_frames;
    QByteArray  m_index;       // For .avi: the index of the chunks, goes to the end of the file
    qint64      m_moviSize;    // Size of the chunks
};

#endif // VIDEOREC_H
