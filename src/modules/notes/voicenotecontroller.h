#ifndef BEACONMODULES_VOICENOTECONTROLLER_H
#define BEACONMODULES_VOICENOTECONTROLLER_H

#include <QAudioDecoder>
#include <QAudioFormat>
#include <QAudioOutput>
#include <QAudioSource>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QMediaPlayer>
#include <QObject>
#include <QQmlEngine>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <memory>
#include <vector>

namespace Beacon::Notes
{
    // QML singleton managing WhatsApp-style voice note recording, playback, scrubbing, and real waveform peaks.
    class VoiceNoteController : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        // Playback state
        Q_PROPERTY(QString activeFilePath READ activeFilePath NOTIFY playbackStateChanged)
        Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
        Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
        Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY playbackStateChanged)
        Q_PROPERTY(qreal playbackRate READ playbackRate NOTIFY playbackRateChanged)

        // Recording state
        Q_PROPERTY(bool isRecording READ isRecording NOTIFY recordingStateChanged)
        Q_PROPERTY(qint64 recordingMs READ recordingMs NOTIFY recordingProgressChanged)
        Q_PROPERTY(QVariantList liveLevels READ liveLevels NOTIFY recordingProgressChanged)
        Q_PROPERTY(QString lastError READ lastError NOTIFY errorOccurred)

        // Increments when async waveform/duration decoding completes
        Q_PROPERTY(int waveformRevision READ waveformRevision NOTIFY waveformReady)

    public:
        static constexpr int kWaveformBarCount = 40;
        static constexpr int kLiveBarCount = 32;

        explicit VoiceNoteController(QObject* parent = nullptr);
        ~VoiceNoteController() override;

        // Playback getters
        QString activeFilePath() const { return m_activeFilePath; }
        bool isPlaying() const { return m_isPlaying; }
        qint64 positionMs() const { return m_positionMs; }
        qint64 durationMs() const { return m_durationMs; }
        qreal playbackRate() const { return m_playbackRate; }

        // Recording getters
        bool isRecording() const { return m_isRecording; }
        qint64 recordingMs() const { return m_recordingMs; }
        QVariantList liveLevels() const { return m_liveLevels; }
        QString lastError() const { return m_lastError; }
        int waveformRevision() const { return m_waveformRevision; }

        // Playback actions
        Q_INVOKABLE void togglePlay(const QString& filePath);
        Q_INVOKABLE void seekAndPlay(const QString& filePath, qreal fraction, bool autoPlay = true);
        Q_INVOKABLE void stopPlayback();
        Q_INVOKABLE void cyclePlaybackRate();

        // Recording actions
        Q_INVOKABLE bool startRecording();
        Q_INVOKABLE QString stopRecording();
        Q_INVOKABLE void cancelRecording();

        // Waveform & duration inspection
        Q_INVOKABLE QVariantList waveformForFile(const QString& filePath);
        Q_INVOKABLE qint64 durationForFile(const QString& filePath);

        // Static utility so ThumbnailGenerator / PDF export can also read cached/fast waveforms
        static std::vector<float> extractWavPeaks(const QString& filePath, int barCount, qint64* outDurationMs = nullptr);
        static std::vector<float> fallbackWaveform(const QString& key, int barCount);

    signals:
        void playbackStateChanged();
        void positionChanged();
        void playbackRateChanged();
        void recordingStateChanged();
        void recordingProgressChanged();
        void waveformReady();
        void errorOccurred(const QString& message);

    private:
        struct AudioMetadata
        {
            QVariantList bars;
            qint64 durationMs{0};
            bool decoded{false};
        };

        void ensureAnalyzed(const QString& filePath);
        void startNextDecode();
        void finalizeDecode(bool success);
        void onAudioInputReady();
        void applyPendingSeek();
        void setLastError(const QString& message);

        // Playback members
        QAudioOutput m_audioOutput;
        QMediaPlayer m_player;
        QTimer m_positionTimer;
        QString m_activeFilePath;
        bool m_isPlaying{false};
        qint64 m_positionMs{0};
        qint64 m_durationMs{0};
        qreal m_playbackRate{1.0};
        qreal m_pendingSeekFraction{-1.0};
        bool m_pendingAutoPlay{false};

        // Recording members
        std::unique_ptr<QAudioSource> m_audioSource;
        QIODevice* m_audioInputDevice{nullptr};
        QAudioFormat m_inputFormat;
        QByteArray m_recordRemainder;
        QFile m_recordFile;
        QString m_recordFilePath;
        qint64 m_recordedDataBytes{0};
        int m_recordSampleRate{44100};
        bool m_isRecording{false};
        qint64 m_recordingMs{0};
        QElapsedTimer m_recordElapsed;
        QTimer m_recordUiTimer;
        QVariantList m_liveLevels;
        float m_pendingPeak{0.0f};
        std::vector<float> m_recordedChunkPeaks;
        QString m_lastError;

        // Waveform & duration cache + async decoder for compressed audio
        QHash<QString, AudioMetadata> m_metaCache;
        QQueue<QString> m_decodeQueue;
        QSet<QString> m_decodeQueuedSet;
        std::unique_ptr<QAudioDecoder> m_decoder;
        QString m_decodingPath;
        std::vector<float> m_decodeChunkPeaks;
        qint64 m_decodeReportedDurationMs{0};
        qint64 m_decodeAccumulatedUs{0};
        int m_waveformRevision{0};
    };
} // namespace Beacon::Notes

#endif // BEACONMODULES_VOICENOTECONTROLLER_H
