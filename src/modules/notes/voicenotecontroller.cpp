#include "voicenotecontroller.h"

#include <QAudioBuffer>
#include <QAudioDevice>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QUrl>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Beacon::Notes
{
    namespace
    {
        struct WavInfo
        {
            quint16 audioFormat{0};
            quint16 numChannels{0};
            quint32 sampleRate{0};
            quint16 bitsPerSample{0};
            qint64 dataOffset{0};
            qint64 dataSize{0};
            bool valid{false};
        };

        WavInfo parseWavHeader(QFile& file)
        {
            WavInfo info;
            if (!file.seek(0)) return info;

            char riff[12];
            if (file.read(riff, 12) != 12) return info;
            if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(riff + 8, "WAVE", 4) != 0) return info;

            bool foundFmt = false;
            bool foundData = false;

            while (!file.atEnd() && (!foundFmt || !foundData))
            {
                char chunkHdr[8];
                if (file.read(chunkHdr, 8) != 8) break;
                const quint32 chunkSize = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(chunkHdr + 4));
                const qint64 chunkDataPos = file.pos();

                if (std::memcmp(chunkHdr, "fmt ", 4) == 0 && chunkSize >= 16)
                {
                    char fmtBuf[16];
                    if (file.read(fmtBuf, 16) != 16) break;
                    info.audioFormat = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(fmtBuf));
                    info.numChannels = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(fmtBuf + 2));
                    info.sampleRate = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(fmtBuf + 4));
                    info.bitsPerSample = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(fmtBuf + 14));
                    foundFmt = true;
                }
                else if (std::memcmp(chunkHdr, "data", 4) == 0)
                {
                    info.dataOffset = chunkDataPos;
                    info.dataSize = std::min<qint64>(chunkSize, std::max<qint64>(0, file.size() - chunkDataPos));
                    foundData = true;
                }

                const qint64 nextPos = chunkDataPos + chunkSize + (chunkSize & 1u);
                if (nextPos < chunkDataPos || nextPos > file.size()) break;
                if (!file.seek(nextPos)) break;
            }

            info.valid = foundFmt && foundData
                && (info.audioFormat == 1 || info.audioFormat == 3)
                && info.numChannels > 0
                && info.sampleRate > 0
                && (info.bitsPerSample == 8 || info.bitsPerSample == 16 || info.bitsPerSample == 24 || info.bitsPerSample == 32);
            return info;
        }

        void writeWavHeader(QFile& file, const quint32 sampleRate, const quint32 dataBytes)
        {
            uchar hdr[44]{};
            std::memcpy(hdr + 0, "RIFF", 4);
            qToLittleEndian<quint32>(36u + dataBytes, hdr + 4);
            std::memcpy(hdr + 8, "WAVE", 4);
            std::memcpy(hdr + 12, "fmt ", 4);
            qToLittleEndian<quint32>(16u, hdr + 16);
            qToLittleEndian<quint16>(1u, hdr + 20);           // PCM
            qToLittleEndian<quint16>(1u, hdr + 22);           // Mono
            qToLittleEndian<quint32>(sampleRate, hdr + 24);
            qToLittleEndian<quint32>(sampleRate * 2u, hdr + 28); // Byte rate
            qToLittleEndian<quint16>(2u, hdr + 32);           // Block align
            qToLittleEndian<quint16>(16u, hdr + 34);          // Bits per sample
            std::memcpy(hdr + 36, "data", 4);
            qToLittleEndian<quint32>(dataBytes, hdr + 40);

            file.seek(0);
            file.write(reinterpret_cast<const char*>(hdr), 44);
        }

        QVariantList normalizePeaksToBars(const std::vector<float>& rawPeaks, const int barCount)
        {
            QVariantList out;
            out.reserve(barCount);
            if (barCount <= 0) return out;

            if (rawPeaks.empty())
            {
                for (int i = 0; i < barCount; ++i) out.append(0.24);
                return out;
            }

            std::vector<float> resampled(static_cast<size_t>(barCount), 0.0f);
            const size_t srcCount = rawPeaks.size();
            for (int i = 0; i < barCount; ++i)
            {
                const size_t startIdx = (static_cast<size_t>(i) * srcCount) / static_cast<size_t>(barCount);
                const size_t endIdx = std::max(startIdx + 1,
                    (static_cast<size_t>(i + 1) * srcCount) / static_cast<size_t>(barCount));
                float maxVal = 0.0f;
                for (size_t j = startIdx; j < endIdx && j < srcCount; ++j)
                {
                    maxVal = std::max(maxVal, rawPeaks[j]);
                }
                resampled[static_cast<size_t>(i)] = maxVal;
            }

            float globalMax = 0.001f;
            for (const float v : resampled) globalMax = std::max(globalMax, v);

            for (const float v : resampled)
            {
                const float norm = std::clamp(v / globalMax, 0.0f, 1.0f);
                // Mild perceptual lift so quieter speech still shows organic bar variation
                const float shaped = 0.14f + 0.86f * std::pow(norm, 0.72f);
                out.append(static_cast<double>(std::clamp(shaped, 0.14f, 1.0f)));
            }
            return out;
        }

        float readNormalizedSample(const QAudioFormat& fmt, const char* framePtr, const int channel)
        {
            const int bps = fmt.bytesPerSample();
            const char* p = framePtr + static_cast<ptrdiff_t>(channel) * bps;
            switch (fmt.sampleFormat())
            {
            case QAudioFormat::UInt8:
                return (static_cast<int>(*reinterpret_cast<const uint8_t*>(p)) - 128) / 128.0f;
            case QAudioFormat::Int16:
            {
                int16_t s = 0;
                std::memcpy(&s, p, sizeof(s));
                return static_cast<float>(s) / 32768.0f;
            }
            case QAudioFormat::Int32:
            {
                int32_t s = 0;
                std::memcpy(&s, p, sizeof(s));
                return static_cast<float>(s) / 2147483648.0f;
            }
            case QAudioFormat::Float:
            {
                float s = 0.0f;
                std::memcpy(&s, p, sizeof(s));
                return std::clamp(s, -1.0f, 1.0f);
            }
            default:
                return 0.0f;
            }
        }
    } // namespace

    VoiceNoteController::VoiceNoteController(QObject* parent)
        : QObject(parent)
    {
        m_audioOutput.setVolume(1.0f);
        m_player.setAudioOutput(&m_audioOutput);

        m_positionTimer.setInterval(33);
        connect(&m_positionTimer, &QTimer::timeout, this, [this]() {
            if (!m_isPlaying || m_pendingSeekFraction >= 0.0) return;
            const qint64 pos = m_player.position();
            if (pos != m_positionMs)
            {
                m_positionMs = pos;
                emit positionChanged();
            }
        });

        connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
            const bool nowPlaying = (state == QMediaPlayer::PlayingState);
            if (nowPlaying)
            {
                if (!m_positionTimer.isActive()) m_positionTimer.start();
            }
            else
            {
                m_positionTimer.stop();
            }

            if (m_isPlaying != nowPlaying)
            {
                m_isPlaying = nowPlaying;
                emit playbackStateChanged();
            }
        });

        connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
            if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia)
            {
                if (m_player.duration() > 0 && m_player.duration() != m_durationMs)
                {
                    m_durationMs = m_player.duration();
                    if (!m_activeFilePath.isEmpty())
                    {
                        m_metaCache[m_activeFilePath].durationMs = m_durationMs;
                    }
                    emit playbackStateChanged();
                }
                applyPendingSeek();
            }
            else if (status == QMediaPlayer::EndOfMedia)
            {
                m_positionTimer.stop();
                m_isPlaying = false;
                m_positionMs = 0;
                emit positionChanged();
                emit playbackStateChanged();
            }
            else if (status == QMediaPlayer::InvalidMedia)
            {
                m_pendingSeekFraction = -1.0;
                m_pendingAutoPlay = false;
                setLastError(QStringLiteral("Unable to play this audio file."));
            }
        });

        connect(&m_player, &QMediaPlayer::durationChanged, this, [this](const qint64 dur) {
            if (dur > 0)
            {
                m_durationMs = dur;
                if (!m_activeFilePath.isEmpty())
                {
                    auto& meta = m_metaCache[m_activeFilePath];
                    if (meta.durationMs <= 0)
                    {
                        meta.durationMs = dur;
                        ++m_waveformRevision;
                        emit waveformReady();
                    }
                }
                emit playbackStateChanged();
                applyPendingSeek();
            }
        });

        connect(&m_player, &QMediaPlayer::positionChanged, this, [this](const qint64 pos) {
            if (m_pendingSeekFraction >= 0.0) return;
            if (pos != m_positionMs)
            {
                m_positionMs = pos;
                emit positionChanged();
            }
        });

        connect(&m_player, &QMediaPlayer::errorOccurred, this,
                [this](QMediaPlayer::Error, const QString& errStr) {
                    m_pendingSeekFraction = -1.0;
                    m_pendingAutoPlay = false;
                    setLastError(errStr.isEmpty() ? QStringLiteral("Audio playback error.") : errStr);
                });

        m_recordUiTimer.setInterval(60);
        connect(&m_recordUiTimer, &QTimer::timeout, this, [this]() {
            if (!m_isRecording) return;
            m_recordingMs = m_recordElapsed.elapsed();

            // Push smoothed live level into rolling waveform bar buffer
            const float shaped = std::clamp(0.10f + 0.90f * std::pow(m_pendingPeak, 0.65f), 0.10f, 1.0f);
            m_pendingPeak *= 0.45f;
            m_recordedChunkPeaks.push_back(shaped);

            if (m_liveLevels.size() >= kLiveBarCount)
            {
                m_liveLevels.removeFirst();
            }
            m_liveLevels.append(static_cast<double>(shaped));
            emit recordingProgressChanged();
        });
    }

    VoiceNoteController::~VoiceNoteController()
    {
        if (m_isRecording) cancelRecording();
        m_positionTimer.stop();
        m_player.stop();
        if (m_decoder)
        {
            m_decoder->stop();
            m_decoder.reset();
        }
    }

    // --- Playback ---

    void VoiceNoteController::togglePlay(const QString& filePath)
    {
        if (filePath.trimmed().isEmpty() || !QFileInfo::exists(filePath)) return;

        if (m_isRecording) cancelRecording();

        if (m_activeFilePath == filePath)
        {
            if (m_player.playbackState() == QMediaPlayer::PlayingState)
            {
                m_player.pause();
            }
            else
            {
                if (m_durationMs > 0 && m_positionMs >= m_durationMs - 120)
                {
                    m_player.setPosition(0);
                    m_positionMs = 0;
                    emit positionChanged();
                }
                m_player.setPlaybackRate(m_playbackRate);
                m_player.play();
            }
            return;
        }

        ensureAnalyzed(filePath);
        m_pendingSeekFraction = -1.0;
        m_pendingAutoPlay = false;
        m_player.stop();
        m_activeFilePath = filePath;
        m_positionMs = 0;
        m_durationMs = m_metaCache.value(filePath).durationMs;
        emit positionChanged();
        emit playbackStateChanged();

        m_player.setSource(QUrl::fromLocalFile(filePath));
        m_player.setPlaybackRate(m_playbackRate);
        m_player.play();
    }

    void VoiceNoteController::seekAndPlay(const QString& filePath, const qreal fraction, const bool autoPlay)
    {
        if (filePath.trimmed().isEmpty() || !QFileInfo::exists(filePath)) return;

        if (m_isRecording) cancelRecording();

        const qreal clamped = std::clamp(fraction, 0.0, 1.0);
        ensureAnalyzed(filePath);

        if (m_activeFilePath == filePath && m_player.mediaStatus() != QMediaPlayer::NoMedia)
        {
            const qint64 effectiveDur = m_player.duration() > 0
                ? m_player.duration()
                : (m_durationMs > 0 ? m_durationMs : m_metaCache.value(filePath).durationMs);

            if (effectiveDur > 0 && m_player.mediaStatus() != QMediaPlayer::LoadingMedia)
            {
                const qint64 targetMs = std::clamp<qint64>(
                    static_cast<qint64>(std::llround(clamped * static_cast<double>(effectiveDur))),
                    0,
                    effectiveDur);
                m_pendingSeekFraction = -1.0;
                m_pendingAutoPlay = false;
                m_durationMs = effectiveDur;
                m_positionMs = targetMs;
                m_player.setPosition(targetMs);
                emit positionChanged();
                if (autoPlay && m_player.playbackState() != QMediaPlayer::PlayingState)
                {
                    m_player.setPlaybackRate(m_playbackRate);
                    m_player.play();
                }
                emit playbackStateChanged();
                return;
            }
        }

        // Load new file (or finish loading current file) then seek immediately on ready
        m_player.stop();
        m_activeFilePath = filePath;
        m_durationMs = m_metaCache.value(filePath).durationMs;
        m_positionMs = m_durationMs > 0
            ? static_cast<qint64>(std::llround(clamped * static_cast<double>(m_durationMs)))
            : 0;
        m_pendingSeekFraction = clamped;
        m_pendingAutoPlay = autoPlay;

        emit positionChanged();
        emit playbackStateChanged();

        m_player.setSource(QUrl::fromLocalFile(filePath));
        m_player.setPlaybackRate(m_playbackRate);
    }

    void VoiceNoteController::stopPlayback()
    {
        m_positionTimer.stop();
        m_pendingSeekFraction = -1.0;
        m_pendingAutoPlay = false;
        m_player.stop();
        m_player.setSource(QUrl());

        const bool hadActive = !m_activeFilePath.isEmpty() || m_isPlaying || m_positionMs != 0;
        m_activeFilePath.clear();
        m_isPlaying = false;
        m_positionMs = 0;
        m_durationMs = 0;
        if (hadActive)
        {
            emit positionChanged();
            emit playbackStateChanged();
        }
    }

    void VoiceNoteController::cyclePlaybackRate()
    {
        if (m_playbackRate < 1.25) m_playbackRate = 1.5;
        else if (m_playbackRate < 1.75) m_playbackRate = 2.0;
        else m_playbackRate = 1.0;

        m_player.setPlaybackRate(m_playbackRate);
        emit playbackRateChanged();
    }

    void VoiceNoteController::applyPendingSeek()
    {
        if (m_pendingSeekFraction < 0.0) return;

        const qint64 dur = m_player.duration() > 0 ? m_player.duration() : m_durationMs;
        if (dur <= 0) return;

        const qint64 targetMs = std::clamp<qint64>(
            static_cast<qint64>(std::llround(m_pendingSeekFraction * static_cast<double>(dur))),
            0,
            dur);
        const bool shouldPlay = m_pendingAutoPlay;
        m_pendingSeekFraction = -1.0;
        m_pendingAutoPlay = false;

        m_durationMs = dur;
        m_positionMs = targetMs;
        m_player.setPosition(targetMs);
        emit positionChanged();

        if (shouldPlay && m_player.playbackState() != QMediaPlayer::PlayingState)
        {
            m_player.setPlaybackRate(m_playbackRate);
            m_player.play();
        }
        emit playbackStateChanged();
    }

    // --- Recording ---

    bool VoiceNoteController::startRecording()
    {
        if (m_isRecording) return false;
        stopPlayback();

        const QAudioDevice inputDev = QMediaDevices::defaultAudioInput();
        if (inputDev.isNull())
        {
            setLastError(QStringLiteral("No microphone detected."));
            return false;
        }

        // Prefer compact 16-bit mono PCM; cleanly fall back to device preferred format and convert on the fly
        QAudioFormat fmt;
        fmt.setSampleRate(44100);
        fmt.setChannelCount(1);
        fmt.setSampleFormat(QAudioFormat::Int16);
        if (!inputDev.isFormatSupported(fmt))
        {
            fmt.setSampleRate(48000);
        }
        if (!inputDev.isFormatSupported(fmt))
        {
            fmt = inputDev.preferredFormat();
            if (fmt.sampleRate() <= 0) fmt.setSampleRate(44100);
            if (fmt.channelCount() <= 0) fmt.setChannelCount(1);
            if (fmt.sampleFormat() == QAudioFormat::Unknown) fmt.setSampleFormat(QAudioFormat::Int16);
        }

        const QString tempDir = QDir::tempPath();
        m_recordFilePath = tempDir + QStringLiteral("/beacon_voice_")
            + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".wav");
        m_recordFile.setFileName(m_recordFilePath);
        if (!m_recordFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            m_recordFilePath.clear();
            setLastError(QStringLiteral("Could not create temporary voice note file."));
            return false;
        }

        m_inputFormat = fmt;
        m_recordRemainder.clear();
        m_recordSampleRate = fmt.sampleRate();
        m_recordedDataBytes = 0;
        writeWavHeader(m_recordFile, static_cast<quint32>(m_recordSampleRate), 0u);

        m_audioSource = std::make_unique<QAudioSource>(inputDev, m_inputFormat);
        connect(m_audioSource.get(), &QAudioSource::stateChanged, this, [this](QAudio::State state) {
            if (m_isRecording && state == QAudio::StoppedState && m_audioSource
                && m_audioSource->error() != QAudio::NoError)
            {
                cancelRecording();
                setLastError(QStringLiteral("Microphone disconnected or failed while recording."));
            }
        });
        m_audioInputDevice = m_audioSource->start();
        if (!m_audioInputDevice)
        {
            m_audioSource.reset();
            m_recordFile.close();
            QFile::remove(m_recordFilePath);
            m_recordFilePath.clear();
            setLastError(QStringLiteral("Failed to open microphone input."));
            return false;
        }

        connect(m_audioInputDevice, &QIODevice::readyRead, this, &VoiceNoteController::onAudioInputReady);

        m_liveLevels.clear();
        m_liveLevels.reserve(kLiveBarCount);
        for (int i = 0; i < kLiveBarCount; ++i) m_liveLevels.append(0.12);
        m_recordedChunkPeaks.clear();
        m_pendingPeak = 0.0f;
        m_recordingMs = 0;
        m_isRecording = true;
        m_recordElapsed.start();
        m_recordUiTimer.start();

        emit recordingStateChanged();
        emit recordingProgressChanged();
        return true;
    }

    void VoiceNoteController::onAudioInputReady()
    {
        if (!m_isRecording || !m_audioInputDevice || !m_recordFile.isOpen()) return;

        const QByteArray incoming = m_audioInputDevice->readAll();
        if (incoming.isEmpty()) return;

        const int channels = std::max(1, m_inputFormat.channelCount());
        const int bytesPerFrame = m_inputFormat.bytesPerFrame();
        if (bytesPerFrame <= 0) return;

        QByteArray raw;
        if (m_recordRemainder.isEmpty())
        {
            raw = incoming;
        }
        else
        {
            raw = m_recordRemainder;
            raw.append(incoming);
            m_recordRemainder.clear();
        }

        const qsizetype frameCount = raw.size() / bytesPerFrame;
        const qsizetype remBytes = raw.size() % bytesPerFrame;
        if (remBytes > 0)
        {
            m_recordRemainder = raw.right(remBytes);
        }
        if (frameCount <= 0) return;

        std::vector<int16_t> monoSamples;
        monoSamples.reserve(static_cast<size_t>(frameCount));
        float chunkPeak = 0.0f;

        const char* data = raw.constData();
        for (qsizetype i = 0; i < frameCount; ++i)
        {
            const char* framePtr = data + i * bytesPerFrame;
            float sum = 0.0f;
            for (int c = 0; c < channels; ++c)
            {
                sum += readNormalizedSample(m_inputFormat, framePtr, c);
            }
            const float mono = std::clamp(sum / static_cast<float>(channels), -1.0f, 1.0f);
            chunkPeak = std::max(chunkPeak, std::abs(mono));
            const int scaled = static_cast<int>(std::lround(mono * 32767.0f));
            monoSamples.push_back(static_cast<int16_t>(std::clamp(scaled, -32768, 32767)));
        }

        const qint64 bytesToWrite = static_cast<qint64>(monoSamples.size() * sizeof(int16_t));
        const qint64 written = m_recordFile.write(reinterpret_cast<const char*>(monoSamples.data()), bytesToWrite);
        if (written != bytesToWrite)
        {
            cancelRecording();
            setLastError(QStringLiteral("Failed writing audio data to disk."));
            return;
        }
        m_recordedDataBytes += written;
        m_pendingPeak = std::max(m_pendingPeak, chunkPeak);
    }

    QString VoiceNoteController::stopRecording()
    {
        if (!m_isRecording) return {};

        m_recordUiTimer.stop();
        if (m_audioInputDevice)
        {
            onAudioInputReady();
            disconnect(m_audioInputDevice, nullptr, this, nullptr);
            m_audioInputDevice = nullptr;
        }
        if (m_audioSource)
        {
            m_audioSource->stop();
            m_audioSource.reset();
        }

        const qint64 elapsedMs = m_recordElapsed.elapsed();
        const QString savedPath = m_recordFilePath;

        if (m_recordFile.isOpen())
        {
            const quint32 clampedDataBytes = static_cast<quint32>(
                std::min<qint64>(m_recordedDataBytes, static_cast<qint64>(0x7FFFFFFFu)));
            writeWavHeader(m_recordFile, static_cast<quint32>(m_recordSampleRate), clampedDataBytes);
            m_recordFile.flush();
            m_recordFile.close();
        }

        m_isRecording = false;
        m_recordingMs = 0;
        m_recordRemainder.clear();
        m_recordFilePath.clear();
        emit recordingStateChanged();
        emit recordingProgressChanged();

        // Discard accidental ultra-short taps (< 150ms or empty)
        if (m_recordedDataBytes < 1024 || elapsedMs < 150)
        {
            QFile::remove(savedPath);
            setLastError(QStringLiteral("Voice note was too short."));
            return {};
        }

        m_recordedChunkPeaks.clear();
        return savedPath;
    }

    void VoiceNoteController::cancelRecording()
    {
        if (!m_isRecording) return;

        m_recordUiTimer.stop();
        if (m_audioInputDevice)
        {
            disconnect(m_audioInputDevice, nullptr, this, nullptr);
            m_audioInputDevice = nullptr;
        }
        if (m_audioSource)
        {
            m_audioSource->stop();
            m_audioSource.reset();
        }
        if (m_recordFile.isOpen())
        {
            m_recordFile.close();
        }
        if (!m_recordFilePath.isEmpty())
        {
            QFile::remove(m_recordFilePath);
            m_recordFilePath.clear();
        }

        m_recordedChunkPeaks.clear();
        m_recordRemainder.clear();
        m_isRecording = false;
        m_recordingMs = 0;
        m_recordedDataBytes = 0;
        emit recordingStateChanged();
        emit recordingProgressChanged();
    }

    // --- Waveform & Duration ---

    std::vector<float> VoiceNoteController::extractWavPeaks(const QString& filePath,
                                                            const int barCount,
                                                            qint64* outDurationMs)
    {
        if (barCount <= 0) return {};
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) return {};

        const WavInfo wav = parseWavHeader(file);
        if (!wav.valid || wav.dataSize <= 0) return {};

        const int bytesPerSample = wav.bitsPerSample / 8;
        const int frameBytes = bytesPerSample * wav.numChannels;
        if (frameBytes <= 0) return {};

        const qint64 totalFrames = wav.dataSize / frameBytes;
        if (totalFrames <= 0) return {};

        if (outDurationMs)
        {
            *outDurationMs = (totalFrames * 1000) / static_cast<qint64>(wav.sampleRate);
        }

        // Sample up to ~200 frames per bar directly from disk (fast O(barCount) seeking even on huge WAVs)
        std::vector<float> rawPeaks(static_cast<size_t>(barCount), 0.0f);
        constexpr qint64 kMaxSamplesPerBar = 256;

        for (int b = 0; b < barCount; ++b)
        {
            const qint64 fStart = (totalFrames * b) / barCount;
            const qint64 fEnd = std::max(fStart + 1, (totalFrames * (b + 1)) / barCount);
            const qint64 span = fEnd - fStart;
            const qint64 stride = std::max<qint64>(1, span / kMaxSamplesPerBar);
            const qint64 readFrames = std::min<qint64>(span, kMaxSamplesPerBar);

            float peak = 0.0f;
            if (stride == 1)
            {
                if (!file.seek(wav.dataOffset + fStart * frameBytes)) continue;
                const QByteArray buf = file.read(readFrames * frameBytes);
                const char* ptr = buf.constData();
                const qint64 actual = buf.size() / frameBytes;
                for (qint64 f = 0; f < actual; ++f)
                {
                    const char* fp = ptr + f * frameBytes;
                    float amp = 0.0f;
                    if (wav.bitsPerSample == 16 && wav.audioFormat == 1)
                    {
                        int16_t s = 0;
                        std::memcpy(&s, fp, 2);
                        amp = std::abs(static_cast<float>(s) / 32768.0f);
                    }
                    else if (wav.bitsPerSample == 32 && wav.audioFormat == 3)
                    {
                        float s = 0.0f;
                        std::memcpy(&s, fp, 4);
                        amp = std::min(1.0f, std::abs(s));
                    }
                    else if (wav.bitsPerSample == 8)
                    {
                        amp = std::abs((static_cast<int>(*reinterpret_cast<const uint8_t*>(fp)) - 128) / 128.0f);
                    }
                    else if (wav.bitsPerSample == 24 && wav.audioFormat == 1)
                    {
                        const auto* u = reinterpret_cast<const uint8_t*>(fp);
                        int32_t s = static_cast<int32_t>(u[0]) | (static_cast<int32_t>(u[1]) << 8)
                            | (static_cast<int32_t>(u[2]) << 16);
                        if (s & 0x800000) s |= static_cast<int32_t>(0xFF000000u);
                        amp = std::abs(static_cast<float>(s) / 8388608.0f);
                    }
                    else if (wav.bitsPerSample == 32 && wav.audioFormat == 1)
                    {
                        int32_t s = 0;
                        std::memcpy(&s, fp, 4);
                        amp = std::abs(static_cast<float>(s) / 2147483648.0f);
                    }
                    peak = std::max(peak, amp);
                }
            }
            else
            {
                // Strided sampling across long audio tracks
                for (qint64 sIdx = 0; sIdx < readFrames; ++sIdx)
                {
                    const qint64 fPos = fStart + sIdx * stride;
                    if (!file.seek(wav.dataOffset + fPos * frameBytes)) break;
                    char fp[16];
                    if (file.read(fp, std::min(frameBytes, 16)) < bytesPerSample) break;
                    float amp = 0.0f;
                    if (wav.bitsPerSample == 16 && wav.audioFormat == 1)
                    {
                        int16_t s = 0;
                        std::memcpy(&s, fp, 2);
                        amp = std::abs(static_cast<float>(s) / 32768.0f);
                    }
                    else if (wav.bitsPerSample == 24 && wav.audioFormat == 1)
                    {
                        const auto* u = reinterpret_cast<const uint8_t*>(fp);
                        int32_t s = static_cast<int32_t>(u[0]) | (static_cast<int32_t>(u[1]) << 8)
                            | (static_cast<int32_t>(u[2]) << 16);
                        if (s & 0x800000) s |= static_cast<int32_t>(0xFF000000u);
                        amp = std::abs(static_cast<float>(s) / 8388608.0f);
                    }
                    else if (wav.bitsPerSample == 32 && wav.audioFormat == 1)
                    {
                        int32_t s = 0;
                        std::memcpy(&s, fp, 4);
                        amp = std::abs(static_cast<float>(s) / 2147483648.0f);
                    }
                    else if (wav.bitsPerSample == 32 && wav.audioFormat == 3)
                    {
                        float s = 0.0f;
                        std::memcpy(&s, fp, 4);
                        amp = std::min(1.0f, std::abs(s));
                    }
                    else if (wav.bitsPerSample == 8)
                    {
                        amp = std::abs((static_cast<int>(*reinterpret_cast<const uint8_t*>(fp)) - 128) / 128.0f);
                    }
                    peak = std::max(peak, amp);
                }
            }
            rawPeaks[static_cast<size_t>(b)] = peak;
        }

        return rawPeaks;
    }

    std::vector<float> VoiceNoteController::fallbackWaveform(const QString& key, const int barCount)
    {
        std::vector<float> out(static_cast<size_t>(std::max(0, barCount)), 0.35f);
        uint32_t seed = 2166136261u;
        for (const QChar ch : key)
        {
            seed ^= static_cast<uint32_t>(ch.unicode());
            seed *= 16777619u;
        }
        for (int i = 0; i < barCount; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float r = static_cast<float>((seed >> 16) & 0xFFFFu) / 65535.0f;
            const float env = 0.65f + 0.35f * std::sin(static_cast<float>(i) * 0.35f);
            out[static_cast<size_t>(i)] = std::clamp(0.18f + 0.72f * r * env, 0.16f, 0.96f);
        }
        return out;
    }

    void VoiceNoteController::ensureAnalyzed(const QString& filePath)
    {
        if (filePath.trimmed().isEmpty() || m_metaCache.contains(filePath)) return;

        // Try instant native WAV PCM scan first
        qint64 wavDurMs = 0;
        const std::vector<float> wavPeaks = extractWavPeaks(filePath, kWaveformBarCount, &wavDurMs);
        if (!wavPeaks.empty())
        {
            AudioMetadata meta;
            meta.bars = normalizePeaksToBars(wavPeaks, kWaveformBarCount);
            meta.durationMs = wavDurMs;
            meta.decoded = true;
            m_metaCache.insert(filePath, std::move(meta));
            return;
        }

        // Compressed format (.mp3/.ogg/.opus/.m4a/.flac): seed with organic fallback and decode asynchronously
        AudioMetadata meta;
        const std::vector<float> fallback = fallbackWaveform(filePath, kWaveformBarCount);
        meta.bars.reserve(kWaveformBarCount);
        for (const float v : fallback) meta.bars.append(static_cast<double>(v));
        meta.durationMs = 0;
        meta.decoded = false;
        m_metaCache.insert(filePath, std::move(meta));

        if (!m_decodeQueuedSet.contains(filePath) && QFileInfo::exists(filePath))
        {
            m_decodeQueuedSet.insert(filePath);
            m_decodeQueue.enqueue(filePath);
            if (!m_decoder)
            {
                startNextDecode();
            }
        }
    }

    void VoiceNoteController::startNextDecode()
    {
        if (m_decoder || m_decodeQueue.isEmpty()) return;

        m_decodingPath = m_decodeQueue.dequeue();
        m_decodeChunkPeaks.clear();
        m_decodeReportedDurationMs = 0;
        m_decodeAccumulatedUs = 0;

        m_decoder = std::make_unique<QAudioDecoder>(this);
        m_decoder->setSource(QUrl::fromLocalFile(m_decodingPath));

        connect(m_decoder.get(), &QAudioDecoder::bufferReady, this, [this]() {
            if (!m_decoder) return;
            const QAudioBuffer buf = m_decoder->read();
            if (!buf.isValid() || buf.frameCount() <= 0) return;

            const QAudioFormat fmt = buf.format();
            const int ch = std::max(1, fmt.channelCount());
            const int bpf = fmt.bytesPerFrame();
            if (bpf <= 0) return;

            const char* raw = buf.constData<char>();
            const int frames = buf.frameCount();
            const int step = std::max(1, frames / 64);
            float peak = 0.0f;
            for (int f = 0; f < frames; f += step)
            {
                const char* fp = raw + static_cast<ptrdiff_t>(f) * bpf;
                float sum = 0.0f;
                for (int c = 0; c < ch; ++c) sum += std::abs(readNormalizedSample(fmt, fp, c));
                peak = std::max(peak, sum / static_cast<float>(ch));
            }
            m_decodeChunkPeaks.push_back(peak);
            if (buf.duration() > 0)
            {
                m_decodeAccumulatedUs += buf.duration();
            }
        });

        connect(m_decoder.get(), &QAudioDecoder::durationChanged, this, [this](const qint64 dur) {
            if (dur > 0) m_decodeReportedDurationMs = dur;
        });

        connect(m_decoder.get(), &QAudioDecoder::finished, this, [this]() {
            finalizeDecode(true);
        });

        connect(m_decoder.get(), QOverload<QAudioDecoder::Error>::of(&QAudioDecoder::error), this,
                [this](QAudioDecoder::Error) {
                    finalizeDecode(false);
                });

        m_decoder->start();
    }

    void VoiceNoteController::finalizeDecode(const bool success)
    {
        const QString path = m_decodingPath;
        m_decodeQueuedSet.remove(path);

        const qint64 resolvedDurationMs = m_decodeReportedDurationMs > 0
            ? m_decodeReportedDurationMs
            : (m_decodeAccumulatedUs / 1000);

        const qint64 existingDur = m_metaCache.value(path).durationMs;
        const qint64 finalDurationMs = std::max(resolvedDurationMs, existingDur);

        if (success && !m_decodeChunkPeaks.empty())
        {
            AudioMetadata meta;
            meta.bars = normalizePeaksToBars(m_decodeChunkPeaks, kWaveformBarCount);
            meta.durationMs = finalDurationMs;
            meta.decoded = true;
            m_metaCache.insert(path, std::move(meta));
            ++m_waveformRevision;
            emit waveformReady();
        }
        else if (finalDurationMs > 0)
        {
            m_metaCache[path].durationMs = finalDurationMs;
            m_metaCache[path].decoded = true;
            ++m_waveformRevision;
            emit waveformReady();
        }

        m_decodingPath.clear();
        m_decodeChunkPeaks.clear();
        m_decodeReportedDurationMs = 0;
        m_decodeAccumulatedUs = 0;
        if (m_decoder)
        {
            m_decoder->disconnect(this);
            m_decoder->stop();
            m_decoder.release()->deleteLater();
        }
        startNextDecode();
    }

    QVariantList VoiceNoteController::waveformForFile(const QString& filePath)
    {
        ensureAnalyzed(filePath);
        if (const auto it = m_metaCache.constFind(filePath); it != m_metaCache.constEnd())
        {
            return it->bars;
        }
        return normalizePeaksToBars(fallbackWaveform(filePath, kWaveformBarCount), kWaveformBarCount);
    }

    qint64 VoiceNoteController::durationForFile(const QString& filePath)
    {
        ensureAnalyzed(filePath);
        if (const auto it = m_metaCache.constFind(filePath); it != m_metaCache.constEnd())
        {
            return it->durationMs;
        }
        return 0;
    }

    void VoiceNoteController::setLastError(const QString& message)
    {
        m_lastError = message;
        emit errorOccurred(message);
    }
} // namespace Beacon::Notes
