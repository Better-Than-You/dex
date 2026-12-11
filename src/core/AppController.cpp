#include "core/AppController.hpp"

#include "engine/TextNormalizer.hpp"
#include "engine/LlamaMathTranslator.hpp"
#include "provider/ModelLayout.hpp"
#include "provider/ProviderFactory.hpp"
#include "provider/StubTranscriptProvider.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QJSEngine>
#include <QQmlEngine>

#include <utility>

namespace dex {
namespace {
AppController *g_instance = nullptr;

RuleRouter &fallbackRouter()
{
    static RuleRouter router;
    return router;
}
} // namespace

AppController::AppController(Config config, RuleRouter *router, bool forceStub, QObject *parent)
    : QObject(parent)
    , m_config(std::move(config))
    , m_router(router ? *router : fallbackRouter())
    , m_engine(m_router, m_config.general.confirmByDefault)
{
    m_mathTranslator = std::make_unique<LlamaMathTranslator>(m_config.mathSlm, this);
    m_engine.setMathTranslator(m_mathTranslator.get());

    m_previewTimer.setSingleShot(true);
    connect(&m_previewTimer, &QTimer::timeout, this, [this] {
        // Anything that happened meanwhile (hide, cancel, a new press or
        // utterance) clears m_pending, which cancels the run.
        if (m_state != Previewing || !m_pending)
            return;
        const RouteResult route = *m_pending;
        m_pending.reset();
        dispatch(route);
    });

    m_pttWatchdog.setSingleShot(true);
    m_pttWatchdog.setInterval(20000);
    connect(&m_pttWatchdog, &QTimer::timeout, this, [this] {
        if (m_state == Processing && !m_pttHeld)
            hideOverlay();
    });

    m_autoHideTimer.setSingleShot(true);
    m_autoHideTimer.setInterval(m_config.general.autoHideMs);
    connect(&m_autoHideTimer, &QTimer::timeout, this, [this] {
        if (m_state == Confirming)
            return;
        setOverlayVisible(false);
        setState(Hidden);
        if (!m_config.general.daemon)
            QCoreApplication::quit();
    });

    const ProviderSelection selection = ProviderFactory::resolve(m_config.asr, forceStub);
    m_modelProfile =
        selection.kind == ProviderKind::Stub ? QStringLiteral("stub") : QStringLiteral("nemotron");
    m_providerName =
        selection.kind == ProviderKind::Stub ? QStringLiteral("stub") : QStringLiteral("sherpa");

    QString providerError;
    m_provider = ProviderFactory::create(m_config.asr, forceStub, nullptr, &providerError);
    if (!m_provider) {
        qWarning().noquote() << QStringLiteral("ASR unavailable: %1 — falling back to stub.")
                                    .arg(providerError);
        m_providerError = providerError;
        m_provider = std::make_unique<StubTranscriptProvider>();
        m_providerName = QStringLiteral("stub");
        m_modelProfile = QStringLiteral("stub");
    }

    connectProvider();
    m_provider->start();

    if (!m_config.general.daemon) {
        setOverlayVisible(true);
        setState(Listening);
    }
}

void AppController::connectProvider()
{
    connect(m_provider.get(), &ITranscriptProvider::partialTextChanged,
            this, &AppController::handlePartial);
    connect(m_provider.get(), &ITranscriptProvider::utteranceFinalized,
            this, &AppController::handleFinal);
    connect(m_provider.get(), &ITranscriptProvider::utteranceEmpty,
            this, &AppController::handleUtteranceEmpty);
    connect(m_provider.get(), &ITranscriptProvider::dictationEnded,
            this, &AppController::handleDictationEnded);
    connect(m_provider.get(), &ITranscriptProvider::levelChanged, this, [this](qreal level) {
        if (qFuzzyCompare(m_audioLevel + 1.0, level + 1.0))
            return;
        m_audioLevel = level;
        emit audioLevelChanged();
    });
    connect(m_provider.get(), &ITranscriptProvider::errorTextChanged,
            this, &AppController::handleProviderError);
    m_provider->setPushToTalkOnly(pushToTalk());
}

AppController::~AppController()
{
    if (m_provider)
        m_provider->stop();
}

AppController *AppController::create(QQmlEngine *, QJSEngine *)
{
    if (!g_instance)
        return nullptr;
    QQmlEngine::setObjectOwnership(g_instance, QQmlEngine::CppOwnership);
    return g_instance;
}

void AppController::installInstance(AppController *controller)
{
    g_instance = controller;
}

void AppController::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void AppController::setOverlayVisible(bool visible)
{
    if (m_overlayVisible == visible)
        return;
    m_overlayVisible = visible;
    emit overlayVisibleChanged();
}

void AppController::scheduleAutoHide()
{
    if (m_config.general.autoHideMs <= 0)
        return;
    m_autoHideTimer.start(m_config.general.autoHideMs);
}

void AppController::clearAutoHide()
{
    m_autoHideTimer.stop();
}

void AppController::resetTransientState()
{
    m_expressionText.clear();
    emit expressionTextChanged();
    m_resultText.clear();
    emit resultTextChanged();
    if (m_resultCopied) {
        m_resultCopied = false;
        emit resultCopiedChanged();
    }
    m_errorText.clear();
    m_statusTitle.clear();
    m_statusDetail.clear();
    m_confirmLabel.clear();
    emit statusChanged();
}

void AppController::handleProviderError(const QString &error)
{
    qWarning().noquote() << QStringLiteral("ASR: %1").arg(error);
    m_providerError = error;
    m_errorText = error;

    if (m_state == Confirming) {
        emit statusChanged();
        return;
    }

    if (m_overlayVisible) {
        m_statusTitle = QStringLiteral("ASR unavailable");
        m_statusDetail.clear();
        emit statusChanged();
        setState(Error);
        scheduleAutoHide();
    } else {
        emit statusChanged();
    }
}

void AppController::handleShow()
{
    showOverlay();
}

void AppController::handleHide()
{
    hideOverlay();
}

void AppController::handleToggle()
{
    toggleOverlay();
}

void AppController::handlePartial(const QString &text)
{
    if (m_state == Confirming)
        return;
    setOverlayVisible(true);
    if (m_state == Hidden || m_state == Error)
        setState(Listening);
    m_partialText = text;
    emit partialTextChanged();
}

void AppController::handleFinal(const QString &text)
{
    if (m_dictating)
        typeDictation(text);
    else
        processUtterance(text);
}

void AppController::handleDictateToggle()
{
    if (m_dictating) {
        setState(Processing);
        if (m_provider)
            m_provider->endDictation(); // types the last phrase, then dictationEnded
        return;
    }
    if (m_pttHeld || m_state == Confirming)
        return;
    clearAutoHide();
    m_pending.reset();
    resetTransientState();
    m_partialText.clear();
    emit partialTextChanged();
    m_dictating = true;
    emit dictatingChanged();
    setOverlayVisible(true);
    setState(Listening);
    if (m_provider)
        m_provider->beginDictation();
}

void AppController::typeDictation(const QString &text)
{
    m_partialText.clear();
    emit partialTextChanged();
    // Phrases are typed whole once final, so nothing typed is ever revised.
    QString error;
    if (ActionDispatcher::typeText(text + QLatin1Char(' '), &error))
        return;
    m_errorText = error;
    m_statusTitle = QStringLiteral("Cannot type");
    m_statusDetail.clear();
    emit statusChanged();
    setState(Error);
    if (m_provider)
        m_provider->endDictation();
}

void AppController::handleDictationEnded()
{
    if (!m_dictating)
        return;
    m_dictating = false;
    emit dictatingChanged();
    if (m_state == Error)
        scheduleAutoHide();
    else
        hideOverlay();
}

void AppController::setPushToTalkHeld(bool held)
{
    if (m_pttHeld == held)
        return;
    m_pttHeld = held;
    emit pushToTalkHeldChanged();
}

void AppController::handlePushToTalkDown()
{
    if (m_pttHeld || m_dictating)
        return; // key auto-repeat, or dictation owns the microphone
    clearAutoHide();
    m_pending.reset();
    resetTransientState();
    m_partialText.clear();
    emit partialTextChanged();
    setPushToTalkHeld(true);
    setOverlayVisible(true);
    setState(Listening);
    if (m_provider)
        m_provider->beginPushToTalk();
}

void AppController::handlePushToTalkUp()
{
    if (!m_pttHeld)
        return;
    setPushToTalkHeld(false);
    setState(Processing);
    if (m_provider)
        m_provider->endPushToTalk(true);

    // Never leave the pill stuck on "working" if no transcript comes back
    // (stub provider, or the microphone failed).
    m_pttWatchdog.start();
}

void AppController::handlePushToTalkToggle()
{
    if (m_pttHeld)
        handlePushToTalkUp();
    else if (m_state == Confirming)
        cancelAction();
    else
        handlePushToTalkDown();
}

void AppController::handleUtteranceEmpty()
{
    m_pttWatchdog.stop();
    if (m_state == Processing || m_state == Listening)
        hideOverlay();
}

void AppController::handleConfirm()
{
    confirmAction();
}

void AppController::handleCancel()
{
    cancelAction();
}

void AppController::handleQuit()
{
    quit();
}

void AppController::handleSetModel(const QString &profile)
{
    const QString canonical = ModelLayout::canonicalProfile(profile);
    if (canonical.isEmpty()) {
        m_errorText =
            QStringLiteral("Unknown ASR profile \"%1\" (Dex only supports nemotron or stub).")
                .arg(profile.trimmed());
        emit statusChanged();
        return;
    }

    if (canonical == QStringLiteral("stub") && !dynamic_cast<StubTranscriptProvider *>(m_provider.get())) {
        if (m_provider)
            m_provider->stop();
        m_provider = std::make_unique<StubTranscriptProvider>();
        m_providerName = QStringLiteral("stub");
        connectProvider();
        m_provider->start();
    } else if (canonical == QStringLiteral("nemotron") && dynamic_cast<StubTranscriptProvider *>(m_provider.get())) {
        QString error;
        auto newProvider = ProviderFactory::create(m_config.asr, false, nullptr, &error);
        if (!newProvider) {
            m_errorText = QStringLiteral("Cannot switch to Nemotron: %1").arg(error);
            emit statusChanged();
            return;
        }
        m_provider->stop();
        m_provider = std::move(newProvider);
        m_providerName = QStringLiteral("sherpa");
        connectProvider();
        m_provider->start();
    } else if (m_provider && !m_provider->setModelProfile(canonical)) {
        if (m_errorText.isEmpty()) {
            m_errorText =
                QStringLiteral("Cannot switch to the \"%1\" ASR model.").arg(canonical);
        }
        emit statusChanged();
        return;
    }

    if (m_modelProfile != canonical) {
        m_modelProfile = canonical;
        emit modelProfileChanged();
    }
    m_errorText.clear();
    m_statusTitle = QStringLiteral("Model: %1").arg(canonical);
    m_statusDetail = QStringLiteral("Active recognizer: %1").arg(canonical);
    emit statusChanged();
}

void AppController::showOverlay()
{
    setOverlayVisible(true);
    if (m_state == Hidden)
        setState(Listening);
}

void AppController::hideOverlay()
{
    if (m_dictating && m_provider)
        m_provider->endDictation(); // the provider stops; the flag clears on dictationEnded
    if (m_pttHeld) {
        setPushToTalkHeld(false);
        if (m_provider)
            m_provider->endPushToTalk(false);
    }
    clearAutoHide();
    m_pending.reset();
    m_partialText.clear();
    emit partialTextChanged();
    setOverlayVisible(false);
    setState(Hidden);
    if (!m_config.general.daemon)
        QCoreApplication::quit();
}

void AppController::toggleOverlay()
{
    if (pushToTalk()) {
        // Tap to start, tap again to finish: push-to-talk for compositors
        // that cannot bind key releases.
        handlePushToTalkToggle();
        return;
    }
    if (m_overlayVisible)
        hideOverlay();
    else
        showOverlay();
}

void AppController::submitUtterance(const QString &text)
{
    handleFinal(text);
}

void AppController::processUtterance(const QString &text)
{
    m_pttWatchdog.stop();
    clearAutoHide();
    resetTransientState();
    m_pending.reset();

    m_finalText = text;
    emit finalTextChanged();
    m_partialText.clear();
    emit partialTextChanged();

    setOverlayVisible(true);

    const CommandEngine::Outcome outcome = m_engine.process(text);
    switch (outcome.kind) {
    case CommandEngine::OutcomeKind::Math: {
        m_expressionText = outcome.expression;
        emit expressionTextChanged();
        m_resultText = outcome.result;
        emit resultTextChanged();

        QString clipboardError;
        m_resultCopied = ActionDispatcher::copyToClipboard(outcome.result, &clipboardError);
        emit resultCopiedChanged();
        if (!m_resultCopied)
            m_errorText = clipboardError;

        m_statusTitle = QStringLiteral("Result");
        m_statusDetail = outcome.expression;
        emit statusChanged();
        setState(MathResult);
        scheduleAutoHide();
        break;
    }
    case CommandEngine::OutcomeKind::Action:
        previewThenDispatch(outcome.route);
        break;
    case CommandEngine::OutcomeKind::Confirmation: {
        m_pending = outcome.route;
        m_statusTitle = outcome.route.label;
        m_statusDetail = outcome.route.detail;
        m_confirmLabel = QStringLiteral("Run %1").arg(outcome.route.label);
        emit statusChanged();
        setState(Confirming);
        // Never auto-hide while waiting for the confirmation gate.
        break;
    }
    case CommandEngine::OutcomeKind::None:
        m_errorText = QStringLiteral("No matching command for “%1”.").arg(outcome.normalized);
        m_statusTitle = QStringLiteral("Not understood");
        m_statusDetail.clear();
        emit statusChanged();
        setState(Error);
        scheduleAutoHide();
        break;
    }
}

void AppController::previewThenDispatch(const RouteResult &route)
{
    if (m_config.general.previewMs <= 0) {
        dispatch(route);
        return;
    }
    m_pending = route;
    m_statusTitle = route.label;
    m_statusDetail = route.detail.isEmpty() ? route.program : route.detail;
    m_errorText.clear();
    emit statusChanged();
    setState(Previewing);
    m_previewTimer.start(m_config.general.previewMs);
}

void AppController::dispatch(const RouteResult &route)
{
    m_statusTitle = route.label;
    m_statusDetail = route.detail.isEmpty() ? route.program : route.detail;
    m_confirmLabel = QStringLiteral("Run %1").arg(route.label);
    emit statusChanged();

    QString error;
    if (ActionDispatcher::launch(route.program, route.args, &error)) {
        m_errorText.clear();
        setState(CommandExecuted);
    } else {
        m_errorText = error;
        setState(Error);
    }
    scheduleAutoHide();
}

void AppController::confirmAction()
{
    if (m_state != Confirming || !m_pending)
        return;
    const RouteResult route = *m_pending;
    m_pending.reset();
    dispatch(route);
}

void AppController::cancelAction()
{
    m_pending.reset();
    clearAutoHide();
    setOverlayVisible(false);
    setState(Hidden);
    if (!m_config.general.daemon)
        QCoreApplication::quit();
}

void AppController::copyResult()
{
    if (m_resultText.isEmpty())
        return;

    QString error;
    const bool copied = ActionDispatcher::copyToClipboard(m_resultText, &error);
    if (m_resultCopied != copied) {
        m_resultCopied = copied;
        emit resultCopiedChanged();
    }

    const QString nextError = copied ? QString() : error;
    if (m_errorText != nextError) {
        m_errorText = nextError;
        emit statusChanged();
    }
}

void AppController::quit()
{
    clearAutoHide();
    if (m_provider)
        m_provider->stop();
    QCoreApplication::quit();
}

} // namespace dex
