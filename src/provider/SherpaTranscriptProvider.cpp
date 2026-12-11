#include "provider/SherpaTranscriptProvider.hpp"

#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QTimer>

#include <sherpa-onnx/c-api/c-api.h>

#include <algorithm>
#include <vector>

namespace dex {
Q_LOGGING_CATEGORY(dexAsr, "dex.asr", QtInfoMsg)

namespace {
constexpr int SampleRate = 16000;
constexpr int VadWindowSize = 512;
constexpr int TickIntervalMs = 30;
constexpr float MaxSpeechSeconds = 30.0f;
constexpr float MinSpeechSeconds = 0.25f;
constexpr int PreRollSamples = SampleRate * 3 / 5; // 600 ms before VAD detection
/// Longest push-to-talk press before it is finalised on its own.
constexpr std::size_t MaxPushToTalkSamples = SampleRate * 30;
/// Audio kept after the key is released so the last phoneme is not clipped.
constexpr int PushToTalkTailMs = 160;
/// Silence fed after the last sample so the final 560 ms chunk is decoded.
constexpr int FlushPaddingSamples = SampleRate * 3 / 10;
} // namespace

/// All sherpa-onnx objects and the decode clock live here, on a worker thread.
///
/// One streaming recognizer (Nemotron, 560 ms chunks) and one stream per
/// utterance. Samples are fed as they arrive and every ready chunk is decoded
/// in the tick, so partials follow the speaker; the final is read after the
/// stream is flushed. Utterances end on key release (push-to-talk) or on Silero
/// VAD speech end (hands-free and dictation; each phrase gets a fresh stream
/// with pre-roll, so no word is lost between phrases).
class SherpaWorker : public QObject
{
    Q_OBJECT

public:
    explicit SherpaWorker(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    ~SherpaWorker() override
    {
        releaseModels();
    }

    void initialize(AsrConfig config, ModelLayout layout, AudioCapture::Buffer *buffer)
    {
        releaseModels();
        m_config = std::move(config);
        m_layout = std::move(layout);
        m_buffer = buffer;
        m_reportedDrops = 0;

        if (!m_buffer) {
            emit stateChanged(ITranscriptProvider::State::Error);
            return;
        }

        if (!ensureTimer())
            return;

        if (!loadModels()) {
            m_buffer = nullptr;
            return;
        }

        m_timer->start(TickIntervalMs);
        emit stateChanged(ITranscriptProvider::State::Listening);
    }

    void setPushToTalkOnly(bool only)
    {
        m_pttOnly = only;
        if (only && !m_pttRecording && !m_dictating) {
            resetRecognition();
            if (m_vad)
                SherpaOnnxVoiceActivityDetectorReset(m_vad);
        }
    }

    void beginPushToTalk()
    {
        if (m_pttRecording || m_dictating)
            return;
        ++m_pttGeneration;
        startStreamFromPreRoll();
        m_pttRecording = true;
        emit stateChanged(ITranscriptProvider::State::Listening);
    }

    void endPushToTalk(bool decode)
    {
        if (!m_pttRecording)
            return;
        if (!decode) {
            finishPushToTalk(false);
            return;
        }
        // Let the capture buffer catch up with the tail of the last word.
        const quint64 generation = m_pttGeneration;
        QTimer::singleShot(PushToTalkTailMs, this, [this, generation] {
            if (m_pttRecording && generation == m_pttGeneration)
                finishPushToTalk(true);
        });
    }

    void beginDictation()
    {
        if (m_dictating || m_pttRecording || !m_recognizer)
            return;
        // The pre-roll stays: VAD seeds the first phrase with it.
        if (m_vad)
            SherpaOnnxVoiceActivityDetectorReset(m_vad);
        m_dictating = true;
        emit stateChanged(ITranscriptProvider::State::Listening);
    }

    void endDictation()
    {
        if (m_dictating) {
            m_dictating = false;
            if (m_inSpeech) {
                // Stopped mid-phrase: finalise it without waiting for silence.
                drainIntoStream();
                const QString text = finishStream();
                if (!text.isEmpty()) {
                    qInfo().noquote() << QStringLiteral("Dex ASR: final \"%1\"").arg(text);
                    emit utteranceFinalized(text);
                }
            }
            resetRecognition();
            if (m_vad)
                SherpaOnnxVoiceActivityDetectorReset(m_vad);
            emit stateChanged(ITranscriptProvider::State::Listening);
        }
        emit dictationEnded();
    }

    void shutdown()
    {
        if (m_timer)
            m_timer->stop();
        resetRecognition();
        releaseModels();
        m_buffer = nullptr;
        m_dictating = false;
        m_pttRecording = false;
        emit stateChanged(ITranscriptProvider::State::Idle);
    }

signals:
    void partialTextChanged(const QString &text);
    void utteranceFinalized(const QString &text);
    void stateChanged(dex::ITranscriptProvider::State state);
    void errorTextChanged(const QString &error);
    void modelLoaded(const QString &profile);
    void utteranceEmpty();
    void dictationEnded();

private:
    void startStreamFromPreRoll()
    {
        std::vector<float> seed = std::move(m_preRoll);
        resetRecognition();
        if (m_vad)
            SherpaOnnxVoiceActivityDetectorReset(m_vad);
        m_stream = SherpaOnnxCreateOnlineStream(m_recognizer);
        if (!seed.empty())
            feed(seed.data(), seed.size());
    }

    /// Accepts samples, decodes every ready chunk and emits a changed partial.
    void feed(const float *samples, std::size_t count)
    {
        if (!m_stream || count == 0)
            return;
        SherpaOnnxOnlineStreamAcceptWaveform(m_stream, SampleRate, samples,
                                             static_cast<int32_t>(count));
        m_streamSamples += count;
        while (SherpaOnnxIsOnlineStreamReady(m_recognizer, m_stream))
            SherpaOnnxDecodeOnlineStream(m_recognizer, m_stream);

        const QString text = currentText();
        if (text != m_lastPartial) {
            m_lastPartial = text;
            qCDebug(dexAsr).noquote() << "partial" << text;
            emit partialTextChanged(text);
        }
    }

    void drainIntoStream()
    {
        if (!m_buffer)
            return;
        float chunk[2048];
        std::size_t count = 0;
        while ((count = m_buffer->pop(chunk, 2048)) > 0)
            feed(chunk, count);
    }

    QString currentText() const
    {
        const SherpaOnnxOnlineRecognizerResult *result =
            SherpaOnnxGetOnlineStreamResult(m_recognizer, m_stream);
        QString text;
        if (result && result->text)
            text = QString::fromUtf8(result->text).trimmed();
        if (result)
            SherpaOnnxDestroyOnlineRecognizerResult(result);
        return text;
    }

    /// Flushes the stream, returns the final text and destroys the stream.
    QString finishStream()
    {
        if (!m_stream)
            return {};
        const std::vector<float> padding(FlushPaddingSamples, 0.0f);
        SherpaOnnxOnlineStreamAcceptWaveform(m_stream, SampleRate, padding.data(),
                                             FlushPaddingSamples);
        SherpaOnnxOnlineStreamInputFinished(m_stream);
        while (SherpaOnnxIsOnlineStreamReady(m_recognizer, m_stream))
            SherpaOnnxDecodeOnlineStream(m_recognizer, m_stream);
        const QString text = currentText();
        SherpaOnnxDestroyOnlineStream(m_stream);
        m_stream = nullptr;
        return text;
    }

    void finishPushToTalk(bool decodeIt)
    {
        // Whatever is still queued belongs to this press.
        drainIntoStream();
        m_pttRecording = false;
        ++m_pttGeneration;
        const std::size_t recorded = m_streamSamples;

        QString text;
        if (decodeIt
            && recorded >= static_cast<std::size_t>(MinSpeechSeconds * SampleRate)
                    + PreRollSamples / 2) {
            emit stateChanged(ITranscriptProvider::State::Finalizing);
            text = finishStream();
        }
        resetRecognition();

        if (!decodeIt)
            return;
        if (text.isEmpty()) {
            qInfo("Dex ASR: push-to-talk ended with no speech");
            emit utteranceEmpty();
        } else {
            qInfo().noquote() << QStringLiteral("Dex ASR: final \"%1\" (push-to-talk)").arg(text);
            emit utteranceFinalized(text);
        }
        emit stateChanged(ITranscriptProvider::State::Listening);
    }

    void keepPreRoll(const float *samples, std::size_t count)
    {
        m_preRoll.insert(m_preRoll.end(), samples, samples + count);
        if (m_preRoll.size() > static_cast<std::size_t>(PreRollSamples)) {
            const std::size_t excess = m_preRoll.size() - PreRollSamples;
            m_preRoll.erase(m_preRoll.begin(), m_preRoll.begin() + excess);
        }
    }

    bool ensureTimer()
    {
        if (m_timer)
            return true;
        m_timer = new QTimer(this);
        m_timer->setTimerType(Qt::CoarseTimer);
        connect(m_timer, &QTimer::timeout, this, &SherpaWorker::tick);
        return true;
    }

    bool loadModels()
    {
        const QByteArray encoder = m_layout.encoder.toUtf8();
        const QByteArray decoder = m_layout.decoder.toUtf8();
        const QByteArray joiner = m_layout.joiner.toUtf8();
        const QByteArray tokens = m_layout.tokens.toUtf8();
        const QByteArray vad = m_layout.vadModel.toUtf8();

        SherpaOnnxOnlineRecognizerConfig recognizerConfig{};
        recognizerConfig.feat_config.sample_rate = SampleRate;
        recognizerConfig.feat_config.feature_dim = 80;
        recognizerConfig.model_config.tokens = tokens.constData();
        recognizerConfig.model_config.num_threads = std::max(1, m_config.threads);
        recognizerConfig.model_config.provider = "cpu";
        recognizerConfig.model_config.debug = 0;
        recognizerConfig.model_config.transducer.encoder = encoder.constData();
        recognizerConfig.model_config.transducer.decoder = decoder.constData();
        recognizerConfig.model_config.transducer.joiner = joiner.constData();
        recognizerConfig.decoding_method = "greedy_search";

        m_recognizer = SherpaOnnxCreateOnlineRecognizer(&recognizerConfig);
        if (!m_recognizer) {
            emit errorTextChanged(
                QStringLiteral("Failed to load the Nemotron ASR model from %1.")
                    .arg(m_layout.directory));
            emit stateChanged(ITranscriptProvider::State::Error);
            return false;
        }
        emit modelLoaded(m_layout.profile);

        SherpaOnnxVadModelConfig vadConfig{};
        vadConfig.silero_vad.model = vad.constData();
        vadConfig.silero_vad.threshold = static_cast<float>(m_config.vadThreshold);
        vadConfig.silero_vad.min_silence_duration =
            static_cast<float>(m_config.silenceTimeoutMs) / 1000.0f;
        vadConfig.silero_vad.min_speech_duration = MinSpeechSeconds;
        vadConfig.silero_vad.max_speech_duration = MaxSpeechSeconds;
        vadConfig.silero_vad.window_size = VadWindowSize;
        vadConfig.sample_rate = SampleRate;
        vadConfig.num_threads = 1;
        vadConfig.provider = "cpu";
        vadConfig.debug = 0;

        m_vad = SherpaOnnxCreateVoiceActivityDetector(&vadConfig, 60.0f);
        if (!m_vad) {
            releaseModels();
            emit errorTextChanged(
                QStringLiteral("Failed to load the Silero VAD model from %1.")
                    .arg(m_layout.vadModel));
            emit stateChanged(ITranscriptProvider::State::Error);
            return false;
        }

        qInfo().noquote() << QStringLiteral("Dex ASR: loaded nemotron from %1 "
                                            "(%2 threads, streaming)")
                                 .arg(m_layout.directory)
                                 .arg(m_config.threads);
        return true;
    }

    void releaseModels()
    {
        if (m_stream) {
            SherpaOnnxDestroyOnlineStream(m_stream);
            m_stream = nullptr;
        }
        if (m_vad) {
            SherpaOnnxDestroyVoiceActivityDetector(m_vad);
            m_vad = nullptr;
        }
        if (m_recognizer) {
            SherpaOnnxDestroyOnlineRecognizer(m_recognizer);
            m_recognizer = nullptr;
        }
    }

    /// Drops the current stream (if any) and the pre-roll.
    void resetRecognition()
    {
        if (m_stream) {
            SherpaOnnxDestroyOnlineStream(m_stream);
            m_stream = nullptr;
        }
        m_preRoll.clear();
        m_lastPartial.clear();
        m_streamSamples = 0;
        m_inSpeech = false;
    }

    void tick()
    {
        if (!m_buffer || !m_vad || !m_recognizer)
            return;

        const std::size_t dropped = m_buffer->dropped();
        if (dropped != m_reportedDrops) {
            m_reportedDrops = dropped;
            qWarning("Dex ASR: dropped %zu audio samples (inference fell behind).",
                     dropped);
        }

        float chunk[2048];
        std::size_t count = 0;
        if (m_pttRecording) {
            drainIntoStream();
            if (m_streamSamples >= MaxPushToTalkSamples)
                finishPushToTalk(true); // held too long: finalise what we have
            return;
        }
        if (m_pttOnly && !m_dictating) {
            // Not pressed: keep only the pre-roll for the next press.
            while ((count = m_buffer->pop(chunk, 2048)) > 0)
                keepPreRoll(chunk, count);
            return;
        }
        while ((count = m_buffer->pop(chunk, 2048)) > 0) {
            SherpaOnnxVoiceActivityDetectorAcceptWaveform(
                m_vad, chunk, static_cast<int>(count));

            const bool detected = SherpaOnnxVoiceActivityDetectorDetected(m_vad) != 0;
            if (detected && !m_inSpeech) {
                // Seed with recent non-speech audio so the first phoneme is
                // not clipped.
                std::vector<float> seed = std::move(m_preRoll);
                resetRecognition();
                m_stream = SherpaOnnxCreateOnlineStream(m_recognizer);
                m_inSpeech = true;
                feed(seed.data(), seed.size());
            }
            if (m_inSpeech)
                feed(chunk, count); // includes the trailing silence
            else
                keepPreRoll(chunk, count);
        }

        bool producedFinal = false;
        while (!SherpaOnnxVoiceActivityDetectorEmpty(m_vad)) {
            const SherpaOnnxSpeechSegment *segment =
                SherpaOnnxVoiceActivityDetectorFront(m_vad);
            if (!producedFinal && m_stream) {
                emit stateChanged(ITranscriptProvider::State::Finalizing);
                const QString text = finishStream();
                if (!text.isEmpty()) {
                    qInfo().noquote() << QStringLiteral("Dex ASR: final \"%1\"").arg(text);
                    emit utteranceFinalized(text);
                }
                producedFinal = true;
            }
            if (segment)
                SherpaOnnxDestroySpeechSegment(segment);
            SherpaOnnxVoiceActivityDetectorPop(m_vad);
        }

        if (producedFinal) {
            resetRecognition();
            emit stateChanged(ITranscriptProvider::State::Listening);
        }
    }

    AsrConfig m_config;
    ModelLayout m_layout;
    AudioCapture::Buffer *m_buffer = nullptr;
    const SherpaOnnxOnlineRecognizer *m_recognizer = nullptr;
    const SherpaOnnxOnlineStream *m_stream = nullptr;
    const SherpaOnnxVoiceActivityDetector *m_vad = nullptr;
    QTimer *m_timer = nullptr;
    std::vector<float> m_preRoll;
    QString m_lastPartial;
    std::size_t m_streamSamples = 0;
    std::size_t m_reportedDrops = 0;
    quint64 m_pttGeneration = 0;
    bool m_inSpeech = false;
    bool m_pttOnly = false;
    bool m_pttRecording = false;
    bool m_dictating = false;
};
// ---------------------------------------------------------------------------

SherpaTranscriptProvider::SherpaTranscriptProvider(AsrConfig config, QObject *parent)
    : ITranscriptProvider(parent)
    , m_config(std::move(config))
{
    if (m_config.modelDir.isEmpty())
        m_config.modelDir = defaultModelDir();
    if (m_config.vadModel.isEmpty()) {
        m_config.vadModel =
            QDir(m_config.modelDir).filePath(QStringLiteral("silero_vad.onnx"));
    }

    m_worker = new SherpaWorker;
    m_worker->moveToThread(&m_thread);
    m_thread.setObjectName(QStringLiteral("dex-asr"));

    connect(m_worker, &SherpaWorker::partialTextChanged,
            this, &ITranscriptProvider::partialTextChanged);
    connect(m_worker, &SherpaWorker::utteranceFinalized,
            this, &ITranscriptProvider::utteranceFinalized);
    connect(m_worker, &SherpaWorker::stateChanged,
            this, &ITranscriptProvider::stateChanged);
    connect(m_worker, &SherpaWorker::errorTextChanged,
            this, &ITranscriptProvider::errorTextChanged);
    connect(m_worker, &SherpaWorker::modelLoaded,
            this, &SherpaTranscriptProvider::modelLoaded);
    connect(m_worker, &SherpaWorker::utteranceEmpty,
            this, &ITranscriptProvider::utteranceEmpty);
    connect(m_worker, &SherpaWorker::dictationEnded,
            this, &ITranscriptProvider::dictationEnded);

    m_thread.start();
}

SherpaTranscriptProvider::~SherpaTranscriptProvider()
{
    stop();
    delete m_worker;
    m_worker = nullptr;
}

bool SherpaTranscriptProvider::prepare(QString *error)
{
    m_layout = ModelLayout::resolve(m_config.modelDir,
                                    m_config.vadModel,
                                    error)
                   .value_or(ModelLayout{});
    m_prepared = m_layout.profile.isEmpty() ? false : true;
    return m_prepared;
}

void SherpaTranscriptProvider::start()
{
    if (m_started)
        return;

    if (!m_prepared) {
        QString error;
        if (!prepare(&error)) {
            emit errorTextChanged(error);
            emit stateChanged(State::Error);
            return;
        }
    }

    if (!m_thread.isRunning())
        m_thread.start();

    m_audio = std::make_unique<AudioCapture>();
    connect(m_audio.get(), &AudioCapture::levelChanged,
            this, &ITranscriptProvider::levelChanged);
    connect(m_audio.get(), &AudioCapture::errorTextChanged,
            this, &ITranscriptProvider::errorTextChanged);

    QString audioError;
    if (!m_audio->start(&audioError)) {
        m_audio.reset();
        emit errorTextChanged(audioError);
        emit stateChanged(State::Error);
        return;
    }

    qInfo().noquote() << QStringLiteral("Dex ASR: capturing 16 kHz mono from %1")
                             .arg(m_audio->deviceName());

    const AsrConfig config = m_config;
    const ModelLayout layout = m_layout;
    AudioCapture::Buffer *buffer = &m_audio->buffer();
    SherpaWorker *worker = m_worker;

    const bool pttOnly = m_pushToTalkOnly;
    QMetaObject::invokeMethod(
        worker,
        [worker, config, layout, buffer, pttOnly] {
            worker->initialize(config, layout, buffer);
            worker->setPushToTalkOnly(pttOnly);
        },
        Qt::QueuedConnection);

    m_started = true;
}

void SherpaTranscriptProvider::stop()
{
    if (m_audio) {
        m_audio->stop();
        m_audio.reset();
    }

    if (m_thread.isRunning()) {
        SherpaWorker *worker = m_worker;
        QMetaObject::invokeMethod(worker, &SherpaWorker::shutdown,
                                  Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
    }
    m_started = false;
}

void SherpaTranscriptProvider::beginPushToTalk()
{
    if (!m_started)
        return;
    QMetaObject::invokeMethod(m_worker, &SherpaWorker::beginPushToTalk, Qt::QueuedConnection);
}

void SherpaTranscriptProvider::endPushToTalk(bool decode)
{
    if (!m_started)
        return;
    SherpaWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker, [worker, decode] { worker->endPushToTalk(decode); }, Qt::QueuedConnection);
}

void SherpaTranscriptProvider::beginDictation()
{
    if (!m_started)
        return;
    QMetaObject::invokeMethod(m_worker, &SherpaWorker::beginDictation, Qt::QueuedConnection);
}

void SherpaTranscriptProvider::endDictation()
{
    if (!m_started) {
        emit dictationEnded();
        return;
    }
    QMetaObject::invokeMethod(m_worker, &SherpaWorker::endDictation, Qt::QueuedConnection);
}

void SherpaTranscriptProvider::setPushToTalkOnly(bool only)
{
    m_pushToTalkOnly = only;
    if (!m_started)
        return;
    SherpaWorker *worker = m_worker;
    QMetaObject::invokeMethod(
        worker, [worker, only] { worker->setPushToTalkOnly(only); }, Qt::QueuedConnection);
}

bool SherpaTranscriptProvider::setModelProfile(const QString &profile)
{
    // There is a single live model. Anything but "nemotron" (which the stub
    // override handles elsewhere) is rejected instead of pretending to switch.
    const QString canonical = ModelLayout::canonicalProfile(profile);
    if (canonical != QStringLiteral("nemotron")) {
        emit errorTextChanged(
            QStringLiteral("ASR profile '%1' is not available; Dex only "
                           "runs Nemotron.").arg(profile.trimmed()));
        return false;
    }

    return true;
}

} // namespace dex

#include "SherpaTranscriptProvider.moc"
