#pragma once

#include <QObject>
#include <QString>

namespace dex {

/// Abstract ASR contract. `StubTranscriptProvider` (text injection) and
/// `SherpaTranscriptProvider` (live audio) both implement it, so everything
/// downstream (IPC, command engine, QML) is independent of the audio backend.
class ITranscriptProvider : public QObject
{
    Q_OBJECT

public:
    enum class State { Idle, Listening, Finalizing, Error };
    Q_ENUM(State)

    explicit ITranscriptProvider(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    ~ITranscriptProvider() override = default;

    virtual void start() = 0;
    virtual void stop() = 0;

    /// Hot-switches the ASR model profile. Returns false when the backend
    /// cannot change models while running.
    virtual bool setModelProfile(const QString &profile)
    {
        Q_UNUSED(profile)
        return false;
    }

    /// Push-to-talk. While a press is held every captured sample is kept;
    /// releasing decodes the whole recording at once, without waiting for
    /// trailing silence. `decode = false` throws the recording away.
    /// Providers without a microphone ignore these.
    virtual void beginPushToTalk() {}
    virtual void endPushToTalk(bool decode) { Q_UNUSED(decode) }

    /// When true, speech outside a push-to-talk press is ignored.
    virtual void setPushToTalkOnly(bool only) { Q_UNUSED(only) }

    /// Dictation: stream every sample, emit partials, and finalise a phrase at
    /// each pause. `endDictation` flushes the last phrase, then emits
    /// `dictationEnded`. Providers without a microphone just end at once.
    virtual void beginDictation() {}
    virtual void endDictation() { emit dictationEnded(); }

signals:
    void dictationEnded();
    void partialTextChanged(const QString &text);
    void utteranceFinalized(const QString &text);
    /// A push-to-talk press ended without recognisable speech.
    void utteranceEmpty();
    void stateChanged(dex::ITranscriptProvider::State state);
    void levelChanged(qreal level);
    void errorTextChanged(const QString &error);
};

} // namespace dex
