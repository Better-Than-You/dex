#pragma once

#include "core/Config.hpp"
#include "provider/AudioCapture.hpp"
#include "provider/ITranscriptProvider.hpp"
#include "provider/ModelLayout.hpp"

#include <QString>
#include <QThread>

#include <memory>

namespace dex {

class SherpaWorker;

/// Live ASR provider: 16 kHz capture -> NVIDIA Nemotron Speech Streaming EN
/// 0.6B (INT8, 560 ms chunks). `partialTextChanged` follows the speaker and
/// `utteranceFinalized` fires once per utterance: on push-to-talk release, on
/// Silero VAD speech end (hands-free), or at each pause while dictating.
///
/// `StubTranscriptProvider` remains the alternative backend for headless
/// testing (`--stub`, `asr.provider = "stub"`).
class SherpaTranscriptProvider : public ITranscriptProvider
{
    Q_OBJECT

public:
    explicit SherpaTranscriptProvider(AsrConfig config, QObject *parent = nullptr);
    ~SherpaTranscriptProvider() override;

    void start() override;
    void stop() override;
    bool setModelProfile(const QString &profile) override;
    void beginPushToTalk() override;
    void endPushToTalk(bool decode) override;
    void setPushToTalkOnly(bool only) override;
    void beginDictation() override;
    void endDictation() override;

    /// Resolves and validates the model files without loading them. Called
    /// by ProviderFactory before the provider is handed to the controller.
    bool prepare(QString *error = nullptr);

    ModelLayout layout() const { return m_layout; }
    const AsrConfig &config() const { return m_config; }

signals:
    void modelLoaded(const QString &profile);

private:
    AsrConfig m_config;
    ModelLayout m_layout;
    std::unique_ptr<AudioCapture> m_audio;
    SherpaWorker *m_worker = nullptr;
    QThread m_thread;
    bool m_prepared = false;
    bool m_started = false;
    bool m_pushToTalkOnly = false;
};

} // namespace dex
