#include "core/AppController.hpp"
#include "core/Config.hpp"
#include "core/IpcServer.hpp"
#include "engine/RuleRouter.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QLocalSocket>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSocketNotifier>

#include <LayerShellQt/Window>

#include <csignal>
#include <cstdio>

#ifdef __GLIBC__
#    include <malloc.h>
#endif

#include <fcntl.h>
#include <unistd.h>

using namespace dex;

namespace {

int g_signalPipe[2] = {-1, -1};

void onSigusr1(int)
{
    const char byte = 1;
    [[maybe_unused]] const ssize_t written = ::write(g_signalPipe[1], &byte, 1);
}

/// SIGUSR1 -> TOGGLE without doing non-async-signal-safe work in the handler.
bool installSignalWatcher(AppController *controller)
{
    if (::pipe(g_signalPipe) != 0)
        return false;

    for (const int fd : g_signalPipe) {
        const int flags = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }

    auto *notifier = new QSocketNotifier(g_signalPipe[0], QSocketNotifier::Read, controller);
    QObject::connect(notifier, &QSocketNotifier::activated, controller, [controller] {
        char buffer = 0;
        while (::read(g_signalPipe[0], &buffer, sizeof(buffer)) > 0) {
        }
        controller->toggleOverlay();
    });

    std::signal(SIGUSR1, onSigusr1);
    return true;
}

QString resolveFile(const QString &explicitPath, const QString &defaultPath, const QString &fileName)
{
    if (!explicitPath.isEmpty())
        return explicitPath;
    if (QFileInfo::exists(defaultPath))
        return defaultPath;
#ifdef DEX_SOURCE_CONFIG_DIR
    // Development convenience: run straight from the source tree.
    const QString bundled = QStringLiteral(DEX_SOURCE_CONFIG_DIR "/") + fileName;
    if (QFileInfo::exists(bundled))
        return bundled;
#else
    Q_UNUSED(fileName)
#endif
    return defaultPath;
}

void configureLayerShell(QQuickWindow *window, AppController *controller, const Config &config)
{
    if (!window)
        return;
    if (!QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        qInfo("Not running on Wayland; layer-shell configuration skipped.");
        return;
    }

    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    const bool bottom = config.ui.anchor != QLatin1String("top");
    layer->setAnchors(LayerShellQt::Window::Anchors(bottom ? LayerShellQt::Window::AnchorBottom
                                                           : LayerShellQt::Window::AnchorTop));
    layer->setExclusiveZone(-1);
    layer->setMargins(bottom ? QMargins(0, 0, 0, config.ui.margin)
                             : QMargins(0, config.ui.margin, 0, 0));
    layer->setScope(QStringLiteral("dex"));
    layer->setWantsToBeOnActiveScreen(true);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);

    QObject::connect(controller, &AppController::stateChanged, layer, [controller, layer, window] {
        const bool wantsKeyboard = controller->state() == AppController::Confirming;
        layer->setKeyboardInteractivity(wantsKeyboard
                                            ? LayerShellQt::Window::KeyboardInteractivityOnDemand
                                            : LayerShellQt::Window::KeyboardInteractivityNone);
        if (wantsKeyboard)
            window->requestActivate();
    });
}

/// Dex only captures audio, yet Qt's FFmpeg backend announces itself and probes
/// for video acceleration, which prints errors on machines without VDPAU.
/// Variables the user has already set are left alone.
/// `dex --send <COMMAND> [--socket <path>]`: write one control-socket command
/// and exit, without starting the GUI. Meant for compositor key bindings,
/// e.g. PTT_DOWN on key press and PTT_UP on release.
int sendCommand(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QString command;
    QString socketPath = IpcServer::defaultSocketPath();
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QLatin1String("--send") && i + 1 < args.size())
            command = args[++i];
        else if (args[i].startsWith(QLatin1String("--send=")))
            command = args[i].mid(7);
        else if (args[i] == QLatin1String("--socket") && i + 1 < args.size())
            socketPath = args[++i];
        else if (args[i].startsWith(QLatin1String("--socket=")))
            socketPath = args[i].mid(9);
    }
    if (command.trimmed().isEmpty()) {
        fprintf(stderr, "dex: --send needs a command, e.g. --send PTT_DOWN\n");
        return 2;
    }

    QLocalSocket socket;
    socket.connectToServer(socketPath);
    if (!socket.waitForConnected(1000)) {
        fprintf(stderr, "dex: cannot reach %s (is dex running?)\n", qPrintable(socketPath));
        return 1;
    }
    socket.write(command.trimmed().toUtf8() + '\n');
    socket.waitForBytesWritten(1000);
    socket.disconnectFromServer();
    return 0;
}

void quietMultimediaStartup()
{
    for (const char *name :
         {"QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "QT_FFMPEG_ENCODING_HW_DEVICE_TYPES"}) {
        if (!qEnvironmentVariableIsSet(name))
            qputenv(name, ",");
    }
    QLoggingCategory::setFilterRules(QStringLiteral("qt.multimedia.ffmpeg.info=false"));
}

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--send") == 0 || qstrncmp(argv[i], "--send=", 7) == 0)
            return sendCommand(argc, argv);
    }

    quietMultimediaStartup();

    // sherpa-onnx and llama.cpp allocate multi-megabyte scratch buffers from
    // several threads. Two arenas plus a 32 KiB mmap threshold make glibc hand
    // freed buffers back to the OS instead of letting RSS creep up.
#ifdef __GLIBC__
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_MMAP_THRESHOLD, 32 * 1024);
#endif

    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Dex"));
    QCoreApplication::setApplicationName(QStringLiteral("dex"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DEX_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Offline, deterministic voice command launcher for Wayland compositors."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption configOption(
        {QStringLiteral("c"), QStringLiteral("config")},
        QStringLiteral("Path to config.toml."), QStringLiteral("path"));
    const QCommandLineOption commandsOption(
        QStringLiteral("commands"),
        QStringLiteral("Path to commands.toml."), QStringLiteral("path"));
    const QCommandLineOption socketOption(
        QStringLiteral("socket"),
        QStringLiteral("Unix socket path (default: $XDG_RUNTIME_DIR/dex.sock)."),
        QStringLiteral("path"));
    const QCommandLineOption oneShotOption(
        {QStringLiteral("1"), QStringLiteral("one-shot")},
        QStringLiteral("Show immediately, handle one utterance, then exit."));
    const QCommandLineOption noIpcOption(
        QStringLiteral("no-ipc"), QStringLiteral("Do not start the control socket."));
    const QCommandLineOption stubOption(
        QStringLiteral("stub"),
        QStringLiteral("Use the text-injection stub instead of live audio/ASR."));
    const QCommandLineOption sendOption(
        QStringLiteral("send"),
        QStringLiteral("Send one command to a running dex (e.g. PTT_DOWN, PTT_UP, TOGGLE) and exit."),
        QStringLiteral("command"));

    parser.addOptions(
        {configOption, commandsOption, socketOption, oneShotOption, noIpcOption, stubOption,
         sendOption});
    parser.process(app);

    const QString configPath = resolveFile(parser.value(configOption),
                                          defaultConfigPath(),
                                          QStringLiteral("config.toml"));
    const QString commandsPath = resolveFile(parser.value(commandsOption),
                                            defaultCommandsPath(),
                                            QStringLiteral("commands.toml"));

    Config config;
    QString configError;
    if (const auto loaded = Config::load(configPath, &configError)) {
        config = *loaded;
        qInfo().noquote() << QStringLiteral("Loaded config from %1").arg(configPath);
    } else {
        qWarning().noquote() << configError << QStringLiteral("— using built-in defaults.");
    }

    if (parser.isSet(oneShotOption))
        config.general.daemon = false;

    RuleRouter router;
    QString commandsError;
    if (router.load(commandsPath, &commandsError))
        qInfo().noquote() << QStringLiteral("Loaded %1 command rules from %2")
                                 .arg(router.rules().size())
                                 .arg(commandsPath);
    else
        qWarning().noquote() << commandsError;

    AppController controller(config, &router, parser.isSet(stubOption));
    AppController::installInstance(&controller);
    installSignalWatcher(&controller);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, [](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings)
            fprintf(stderr, "[qml] %s\n", qPrintable(warning.toString()));
    });
    engine.loadFromModule("Dex", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    configureLayerShell(window, &controller, config);

    IpcServer ipc;
    if (!parser.isSet(noIpcOption)) {
        const QString socketPath = parser.isSet(socketOption)
            ? parser.value(socketOption)
            : IpcServer::defaultSocketPath();

        QString ipcError;
        if (ipc.listen(socketPath, &ipcError)) {
            qInfo().noquote() << QStringLiteral("Listening on %1").arg(socketPath);
        } else {
            qWarning().noquote() << ipcError;
        }

        QObject::connect(&ipc, &IpcServer::showRequested, &controller, &AppController::handleShow);
        QObject::connect(&ipc, &IpcServer::hideRequested, &controller, &AppController::handleHide);
        QObject::connect(&ipc, &IpcServer::toggleRequested, &controller, &AppController::handleToggle);
        QObject::connect(&ipc, &IpcServer::partialReceived, &controller, &AppController::handlePartial);
        QObject::connect(&ipc, &IpcServer::finalReceived, &controller, &AppController::handleFinal);
        QObject::connect(&ipc, &IpcServer::setModelRequested,
                         &controller, &AppController::handleSetModel);
        QObject::connect(&ipc, &IpcServer::confirmRequested, &controller, &AppController::handleConfirm);
        QObject::connect(&ipc, &IpcServer::cancelRequested, &controller, &AppController::handleCancel);
        QObject::connect(&ipc, &IpcServer::quitRequested, &controller, &AppController::handleQuit);
        QObject::connect(&ipc, &IpcServer::pushToTalkDownRequested,
                         &controller, &AppController::handlePushToTalkDown);
        QObject::connect(&ipc, &IpcServer::pushToTalkUpRequested,
                         &controller, &AppController::handlePushToTalkUp);
        QObject::connect(&ipc, &IpcServer::pushToTalkToggleRequested,
                         &controller, &AppController::handlePushToTalkToggle);
        QObject::connect(&ipc, &IpcServer::dictateToggleRequested,
                         &controller, &AppController::handleDictateToggle);
    }

    return app.exec();
}
