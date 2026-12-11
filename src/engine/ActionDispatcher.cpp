#include "engine/ActionDispatcher.hpp"

#include <QProcess>
#include <QStandardPaths>

namespace dex {

bool ActionDispatcher::copyToClipboard(const QString &text, QString *error)
{
    QProcess process;
    process.setProgram(QStringLiteral("wl-copy"));
    process.start();

    if (!process.waitForStarted(1500)) {
        if (error)
            *error = QStringLiteral("wl-copy is not available: %1").arg(process.errorString());
        return false;
    }

    process.write(text.toUtf8());
    process.closeWriteChannel();

    if (!process.waitForFinished(2000)) {
        process.kill();
        process.waitForFinished(200);
        if (error)
            *error = QStringLiteral("wl-copy timed out.");
        return false;
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = stderrText.isEmpty()
                ? QStringLiteral("wl-copy exited with code %1.").arg(process.exitCode())
                : stderrText;
        }
        return false;
    }

    return true;
}

bool ActionDispatcher::typeText(const QString &text, QString *error)
{
    QString program = QStandardPaths::findExecutable(QStringLiteral("wtype"));
    QStringList args = {QStringLiteral("--"), text};
    if (program.isEmpty()) {
        program = QStandardPaths::findExecutable(QStringLiteral("ydotool"));
        args.prepend(QStringLiteral("type"));
    }
    if (program.isEmpty()) {
        if (error)
            *error = QStringLiteral("Install wtype to type dictated text.");
        return false;
    }

    QProcess process;
    process.start(program, args);
    if (!process.waitForFinished(5000) || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0) {
        process.kill();
        if (error) {
            const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = stderrText.isEmpty()
                ? QStringLiteral("%1 failed to type the text.").arg(program)
                : stderrText;
        }
        return false;
    }
    return true;
}

bool ActionDispatcher::launch(const QString &program, const QStringList &args, QString *error)
{
    if (program.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("Refusing to launch an empty program.");
        return false;
    }

    QProcess process;
    process.setProgram(program);
    process.setArguments(args);
    // Launched apps must not write into the terminal Dex runs in.
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());

    // Dex turns FFmpeg hardware probing off for itself (see main.cpp); do not
    // pass that on to the apps it opens.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &name : {QStringLiteral("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"),
                                QStringLiteral("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES")}) {
        if (environment.value(name) == QStringLiteral(","))
            environment.remove(name);
    }
    process.setProcessEnvironment(environment);

    if (!process.startDetached()) {
        if (error)
            *error = QStringLiteral("Failed to launch `%1`.").arg(program);
        return false;
    }

    return true;
}

} // namespace dex
