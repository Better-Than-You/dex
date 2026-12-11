#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace dex {

/// Resolved on-disk layout for Dex's one and only ASR bundle: NVIDIA Nemotron
/// Speech Streaming EN 0.6B (INT8, 560 ms chunks), a cache-aware streaming
/// transducer.
///
/// Dex stores every model file below a single base directory
/// (`~/.local/share/dex/models`). There is no profile switching: the bundle
/// directory name, the four transducer files and `silero_vad.onnx` are all
/// that `resolve()` looks for.
struct ModelLayout {
    QString profile;    ///< Always `"nemotron"`.
    QString directory;  ///< Directory that contains the model files.
    QString encoder;
    QString decoder;
    QString joiner;
    QString tokens;
    QString vadModel;

    /// The canonical bundle directory name.
    static QString bundleName();

    /// Canonicalises a profile name. Returns an empty string for anything but
    /// `"nemotron"` (and its aliases) or `"stub"`; anything else is rejected.
    static QString canonicalProfile(const QString &raw);

    /// Canonical profile names in preference order: just `nemotron`.
    static QStringList supportedProfiles();

    /// Locates and validates the Nemotron files below `modelDir`.
    /// `modelDir` may be the base directory or the bundle directory itself.
    static std::optional<ModelLayout> resolve(const QString &modelDir,
                                              const QString &vadModel,
                                              QString *error = nullptr);
};

} // namespace dex
