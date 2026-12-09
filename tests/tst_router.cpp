#include "engine/RuleRouter.hpp"

#include <QDir>
#include <QtTest>

using dex::RuleRouter;

class TestRouter : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void webSearch();
    void openBrowser();
    void openFiles();
    void launchApp();
    void youtubeSearch();
    void workspacePerCompositor();
    void workspaceNeedsCompositor();
    void confirmationDefault();
    void unknownCommand();
    void browserResolution();
    void percentEncoding();

private:
    RuleRouter m_router;  ///< shipped commands.toml (generic rules only)
    RuleRouter m_example; ///< commands.example.toml (opt-in extras)
};

void TestRouter::initTestCase()
{
    QString error;
    QVERIFY2(m_router.load(QStringLiteral(DEX_COMMANDS_TOML), &error), qPrintable(error));
    QCOMPARE(m_router.rules().size(), 4);
    QVERIFY2(m_example.load(QStringLiteral(DEX_COMMANDS_EXAMPLE_TOML), &error), qPrintable(error));
}

void TestRouter::webSearch()
{
    const auto route = m_router.route(QStringLiteral("search C++20 concepts"), false);
    QVERIFY(route.has_value());
    QCOMPARE(route->ruleName, QStringLiteral("web_search"));
    QCOMPARE(route->type, QStringLiteral("url"));
    QCOMPARE(route->args.value(0),
             QStringLiteral("https://google.com/search?q=C%2B%2B20%20concepts"));
    QCOMPARE(route->label, QStringLiteral("Search"));
    QCOMPARE(route->detail, QStringLiteral("C++20 concepts"));
    QVERIFY(!route->confirm);
}

void TestRouter::openBrowser()
{
    const QByteArray previous = qgetenv("BROWSER");
    qunsetenv("BROWSER");
    const auto route = m_router.route(QStringLiteral("open my browser"), false);
    QVERIFY(route.has_value());
    // Must win over the generic launch_app rule.
    QCOMPARE(route->ruleName, QStringLiteral("open_browser"));
    QCOMPARE(route->program, QStringLiteral("xdg-open"));
    if (!previous.isEmpty())
        qputenv("BROWSER", previous);
}

void TestRouter::openFiles()
{
    for (const char *phrase : {"open file explorer", "open the file manager", "launch files"}) {
        const auto route = m_router.route(QString::fromLatin1(phrase), false);
        QVERIFY2(route.has_value(), phrase);
        QCOMPARE(route->ruleName, QStringLiteral("open_files"));
        QCOMPARE(route->program, QStringLiteral("xdg-open"));
        // `$HOME` is expanded without involving a shell.
        QCOMPARE(route->args, QStringList{QDir::homePath()});
    }
}

void TestRouter::launchApp()
{
    const auto route = m_router.route(QStringLiteral("launch kitty"), false);
    QVERIFY(route.has_value());
    QCOMPARE(route->ruleName, QStringLiteral("launch_app"));
    QCOMPARE(route->program, QStringLiteral("kitty"));
    QVERIFY(route->args.isEmpty());
}

namespace {
/// Sets or clears an environment variable for one scope, then restores it.
struct EnvGuard {
    QByteArray name;
    QByteArray previous;
    bool hadValue;
    EnvGuard(const char *n, const char *value) : name(n), previous(qgetenv(n)), hadValue(qEnvironmentVariableIsSet(n))
    {
        if (value)
            qputenv(n, value);
        else
            qunsetenv(n);
    }
    ~EnvGuard()
    {
        if (hadValue)
            qputenv(name.constData(), previous);
        else
            qunsetenv(name.constData());
    }
};
} // namespace

void TestRouter::youtubeSearch()
{
    // Not in the shipped commands.toml...
    QVERIFY(!m_router.route(QStringLiteral("youtube lofi beats"), false).has_value());

    // ...but available from the example file.
    const auto route = m_example.route(QStringLiteral("youtube lofi beats"), false);
    QVERIFY(route.has_value());
    QCOMPARE(route->ruleName, QStringLiteral("youtube_search"));
    QCOMPARE(route->type, QStringLiteral("url"));
    QCOMPARE(route->args.value(0),
             QStringLiteral("https://www.youtube.com/results?search_query=lofi%20beats"));

    const auto alternate = m_example.route(QStringLiteral("play lofi beats on youtube"), false);
    QVERIFY(alternate.has_value());
    QCOMPARE(alternate->ruleName, QStringLiteral("youtube_search"));
}

void TestRouter::workspacePerCompositor()
{
    // Only one compositor is "running" at a time.
    EnvGuard noHypr("HYPRLAND_INSTANCE_SIGNATURE", nullptr);
    EnvGuard noNiri("NIRI_SOCKET", nullptr);
    EnvGuard noSway("SWAYSOCK", nullptr);

    {
        EnvGuard hypr("HYPRLAND_INSTANCE_SIGNATURE", "test");
        const auto route = m_example.route(QStringLiteral("workspace 4"), true);
        QVERIFY(route.has_value());
        QCOMPARE(route->ruleName, QStringLiteral("workspace_hyprland"));
        QCOMPARE(route->program, QStringLiteral("hyprctl"));
        QCOMPARE(route->args, (QStringList{QStringLiteral("dispatch"),
                                           QStringLiteral("workspace"),
                                           QStringLiteral("4")}));
        QCOMPARE(route->label, QStringLiteral("Workspace"));
        // Explicit `confirm = false` wins over confirm_by_default = true.
        QVERIFY(!route->confirm);

        const auto switchTo = m_example.route(QStringLiteral("switch to workspace 10"), false);
        QVERIFY(switchTo.has_value());
        QCOMPARE(switchTo->args.value(2), QStringLiteral("10"));
    }
    {
        EnvGuard niri("NIRI_SOCKET", "/tmp/niri.sock");
        const auto route = m_example.route(QStringLiteral("workspace 2"), false);
        QVERIFY(route.has_value());
        QCOMPARE(route->ruleName, QStringLiteral("workspace_niri"));
        QCOMPARE(route->program, QStringLiteral("niri"));
        QCOMPARE(route->args, (QStringList{QStringLiteral("msg"),
                                           QStringLiteral("action"),
                                           QStringLiteral("focus-workspace"),
                                           QStringLiteral("2")}));
    }
    {
        EnvGuard sway("SWAYSOCK", "/tmp/sway.sock");
        const auto route = m_example.route(QStringLiteral("go to workspace 3"), false);
        QVERIFY(route.has_value());
        QCOMPARE(route->ruleName, QStringLiteral("workspace_sway"));
        QCOMPARE(route->program, QStringLiteral("swaymsg"));
        QCOMPARE(route->args, (QStringList{QStringLiteral("workspace"),
                                           QStringLiteral("number"),
                                           QStringLiteral("3")}));
    }
}

void TestRouter::workspaceNeedsCompositor()
{
    EnvGuard noHypr("HYPRLAND_INSTANCE_SIGNATURE", nullptr);
    EnvGuard noNiri("NIRI_SOCKET", nullptr);
    EnvGuard noSway("SWAYSOCK", nullptr);
    // No known compositor: the workspace rules stay inactive.
    QVERIFY(!m_example.route(QStringLiteral("workspace 4"), false).has_value());
    // And the shipped default has no workspace rule at all.
    QVERIFY(!m_router.route(QStringLiteral("workspace 4"), false).has_value());
}

void TestRouter::confirmationDefault()
{
    const auto route = m_router.route(QStringLiteral("search rust"), true);
    QVERIFY(route.has_value());
    QVERIFY(route->confirm);

    const auto noConfirm = m_router.route(QStringLiteral("search rust"), false);
    QVERIFY(noConfirm.has_value());
    QVERIFY(!noConfirm->confirm);
}

void TestRouter::unknownCommand()
{
    QVERIFY(!m_router.route(QStringLiteral("dance for me"), false).has_value());
    QVERIFY(!m_router.route(QString(), false).has_value());
}

void TestRouter::browserResolution()
{
    const QByteArray previous = qgetenv("BROWSER");
    qputenv("BROWSER", "firefox --new-window");

    const auto route = m_router.route(QStringLiteral("search hyprland"), false);
    QVERIFY(route.has_value());
    QCOMPARE(route->program, QStringLiteral("firefox"));
    QCOMPARE(route->args.value(0), QStringLiteral("--new-window"));
    QCOMPARE(route->args.value(1),
             QStringLiteral("https://google.com/search?q=hyprland"));

    if (previous.isEmpty())
        qunsetenv("BROWSER");
    else
        qputenv("BROWSER", previous);
}

void TestRouter::percentEncoding()
{
    QCOMPARE(RuleRouter::substitute(QStringLiteral("https://x/?q=%{query}"),
                                    {{QStringLiteral("query"), QStringLiteral("a b&c=d")}},
                                    true),
             QStringLiteral("https://x/?q=a%20b%26c%3Dd"));
    QCOMPARE(RuleRouter::substitute(QStringLiteral("%{app}"),
                                    {{QStringLiteral("app"), QStringLiteral("kitty")}},
                                    false),
             QStringLiteral("kitty"));
}

QTEST_APPLESS_MAIN(TestRouter)
#include "tst_router.moc"
