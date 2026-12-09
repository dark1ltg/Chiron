// Pegasus Frontend
// Copyright (C) 2017  Mátyás Mustoha
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#include <QtTest/QtTest>
#ifdef Q_OS_LINUX
#include <QProcess>
#include <QSysInfo>
#include <QTemporaryDir>
#include <csignal>
#include <unistd.h>
#endif

#include "ProcessLauncher.h"
#include "model/gaming/Game.h"
#include "model/gaming/GameFile.h"
#ifdef Q_OS_LINUX
#include "platform/LinuxChildEnv.h"
#endif


namespace {
QString fallback_workdir() {
#ifdef Q_OS_WIN
    return QStringLiteral("c:\\fallback\\path");
#else
    return QStringLiteral("/fallback/path");
#endif
}
} // namespace


class test_ProcessLauncher : public QObject {
    Q_OBJECT

private slots:
    void exe_path();
    void exe_path_data();

    void workdir_path();
    void workdir_path_data();

#ifdef Q_OS_UNIX
    void child_crash_recovers();
    void duplicate_launch_emits_error();
#endif
#ifdef Q_OS_LINUX
    void heroic_launch_info();
    void flatpak_ps_output_parsing();
    void singleton_lock_target();
    void heroic_process_matching();
    void heroic_transfer_argv_classification();
    void heroic_game_like_descendant_classification();
    void heroic_fatal_error_detection();
    void heroic_closes_lingering_singleton_instance();
    void heroic_waits_for_save_sync_before_closing();
    void heroic_does_not_kill_active_download();
    void heroic_keeps_unrelated_profile_running();
    void flatpak_heroic_launch_skips_native_lock_close();
    void heroic_closes_post_exit_singleton_instance();
    void heroic_aborts_stuck_headless_on_fatal_error();
    void linux_child_env_sanitization();
#endif
};

void test_ProcessLauncher::exe_path()
{
    QFETCH(QString, cmd);
    QFETCH(QString, basedir);
    QFETCH(QString, expected);

    QCOMPARE(helpers::abs_launchcmd(cmd, basedir), expected);
}

void test_ProcessLauncher::exe_path_data()
{
    const QString app_path = QDir::currentPath();

    QTest::addColumn<QString>("cmd");
    QTest::addColumn<QString>("basedir");
    QTest::addColumn<QString>("expected");

    QTest::newRow("global") << "myapp" << "dummy" << "myapp";
#ifdef Q_OS_WIN
    QTest::newRow("relative A") << ".\\subdir\\app" << "c:\\some\\path" << "C:/some/path/subdir/app";
    QTest::newRow("relative B") << "./subdir/app" << "c:\\some\\path" << "C:/some/path/subdir/app";
    QTest::newRow("relative, no basedir A") << ".\\subdir\\app" << QString() << (app_path + "/subdir/app");
    QTest::newRow("relative, no basedir B") << "./subdir/app" << QString() << (app_path + "/subdir/app");
    QTest::newRow("absolute A ") << "c:\\subdir\\app" << "dummy" << "C:/subdir/app";
    QTest::newRow("absolute B") << "c:/subdir/app" << "dummy" << "C:/subdir/app";
#else
    QTest::newRow("relative") << "./subdir/app" << "/some/path" << "/some/path/subdir/app";
    QTest::newRow("relative, no basedir") << "./subdir/app" << QString() << (app_path + "/subdir/app");
    QTest::newRow("absolute") << "/subdir/app" << "dummy" << "/subdir/app";
#endif
}

void test_ProcessLauncher::workdir_path()
{
    QFETCH(QString, workdir);
    QFETCH(QString, basedir);
    QFETCH(QString, expected);

    QCOMPARE(helpers::abs_workdir(workdir, basedir, fallback_workdir()), expected);
}

void test_ProcessLauncher::workdir_path_data()
{
    const QString app_path = QDir::currentPath();

    QTest::addColumn<QString>("workdir");
    QTest::addColumn<QString>("basedir");
    QTest::addColumn<QString>("expected");

    QTest::newRow("null") << QString() << "dummy" << fallback_workdir();
#ifdef Q_OS_WIN
    QTest::newRow("relative A") << ".\\subdir" << "c:\\some\\path" << "C:/some/path/subdir";
    QTest::newRow("relative B") << "./subdir" << "c:\\some\\path" << "C:/some/path/subdir";
    QTest::newRow("relative, no basedir A") << ".\\subdir" << QString() << (app_path + "/subdir");
    QTest::newRow("relative, no basedir B") << "./subdir" << QString() << (app_path + "/subdir");
    QTest::newRow("absolute A") << "c:\\subdir" << "dummy" << "C:/subdir";
    QTest::newRow("absolute B") << "c:/subdir" << "dummy" << "C:/subdir";
#else
    QTest::newRow("relative") << "./subdir" << "/some/path" << "/some/path/subdir";
    QTest::newRow("relative, no basedir") << "./subdir" << QString() << (app_path + "/subdir");
    QTest::newRow("absolute") << "/subdir" << "dummy" << "/subdir";
#endif
}


#ifdef Q_OS_UNIX
void test_ProcessLauncher::child_crash_recovers()
{
    model::Game game(QStringLiteral("CrashTest"));
    game.setLaunchCmd(QStringLiteral("/bin/sh -c \"kill -9 $$\""));
    model::GameFile gamefile(QStringLiteral("/tmp/crashtest"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);
    QSignalSpy spy_launch_err(&launcher, &ProcessLauncher::processLaunchError);
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(5000));
    QCOMPARE(spy_ok.count(), 1);
    QCOMPARE(spy_launch_err.count(), 0);
    QCOMPARE(spy_finished.count(), 1);
}

void test_ProcessLauncher::duplicate_launch_emits_error()
{
    model::Game game(QStringLiteral("LongRunningTest"));
    game.setLaunchCmd(QStringLiteral("/bin/sh -c \"sleep 0.4\""));
    model::GameFile gamefile(QStringLiteral("/tmp/longrunningtest"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);
    QSignalSpy spy_launch_err(&launcher, &ProcessLauncher::processLaunchError);
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QCOMPARE(spy_ok.count(), 1);

    // Calling onLaunchRequested while a process is still running must emit
    // processLaunchError so ApiObject::m_game_running is not deadlocked.
    launcher.onLaunchRequested(&gamefile);
    QCOMPARE(spy_launch_err.count(), 1);

    QVERIFY(spy_finished.count() || spy_finished.wait(5000));
    QCOMPARE(spy_finished.count(), 1);
}
#endif

#ifdef Q_OS_LINUX
void test_ProcessLauncher::heroic_launch_info()
{
    const auto appimage_info = helpers::extract_heroic_launch_info(
        QStringLiteral("/opt/Dark1HGL.AppImage"),
        {
            QStringLiteral("--appimage-extract-and-run"),
            QStringLiteral("--user-data-dir=/home/matt/.config/heroic"),
            QStringLiteral("--no-gui"),
            QStringLiteral("heroic://launch/gog/1207658695?gui=false"),
        });
    QVERIFY(appimage_info.is_heroic_launch);
    QVERIFY(!appimage_info.is_flatpak);
    QVERIFY(appimage_info.is_no_gui);
    QCOMPARE(appimage_info.user_data_dir, QStringLiteral("/home/matt/.config/heroic"));

    const auto query_info = helpers::extract_heroic_launch_info(
        QStringLiteral("/usr/bin/heroic"),
        {
            QStringLiteral("--no-gui"),
            QStringLiteral("heroic://launch?appName=1207658695&runner=gog"),
        });
    QVERIFY(query_info.is_heroic_launch);
    QVERIFY(query_info.is_no_gui);
    QVERIFY(!query_info.is_flatpak);

    const auto ping_info = helpers::extract_heroic_launch_info(
        QStringLiteral("/usr/bin/heroic"),
        { QStringLiteral("heroic://ping") });
    QVERIFY(!ping_info.is_heroic_launch);

    const auto flatpak_info = helpers::extract_heroic_launch_info(
        QStringLiteral("flatpak"),
        {
            QStringLiteral("run"),
            QStringLiteral("com.heroicgameslauncher.hgl"),
            QStringLiteral("--no-gui"),
            QStringLiteral("heroic://launch/gog/1207658695?gui=false"),
        });
    QVERIFY(flatpak_info.is_heroic_launch);
    QVERIFY(flatpak_info.is_flatpak);
    QVERIFY(flatpak_info.is_no_gui);
    QVERIFY(flatpak_info.user_data_dir.isEmpty());

    const auto non_heroic = helpers::extract_heroic_launch_info(
        QStringLiteral("/usr/bin/retroarch"),
        { QStringLiteral("-L"), QStringLiteral("snes9x.so"), QStringLiteral("game.sfc") });
    QVERIFY(!non_heroic.is_heroic_launch);
    QVERIFY(!non_heroic.is_flatpak);
}

void test_ProcessLauncher::flatpak_ps_output_parsing()
{
    const QString app_id = QStringLiteral("com.heroicgameslauncher.hgl");

    const auto running = helpers::parse_flatpak_ps_output(
        QStringLiteral(
            "com.valvesoftware.Steam\t1234\n"
            "com.heroicgameslauncher.hgl\t4242\n"
            "com.heroicgameslauncher.hgl   9001\n"
            "com.heroicgameslauncher.hgl.extra\t7777\n"),
        app_id);
    QVERIFY(running.running);
    QCOMPARE(running.pids, (std::vector<qint64> { 4242, 9001 }));

    const auto invalid_pid = helpers::parse_flatpak_ps_output(
        QStringLiteral("com.heroicgameslauncher.hgl\t1\ncom.heroicgameslauncher.hgl\tnotapid\n"),
        app_id);
    QVERIFY(invalid_pid.running);
    QVERIFY(invalid_pid.pids.empty());

    const auto not_running = helpers::parse_flatpak_ps_output(
        QStringLiteral("com.valvesoftware.Steam\t1234\n"),
        app_id);
    QVERIFY(!not_running.running);
    QVERIFY(not_running.pids.empty());
}

void test_ProcessLauncher::singleton_lock_target()
{
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("desktop-4242"), QStringLiteral("desktop")), 4242);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("my-gaming-rig-98765"), QStringLiteral("my-gaming-rig")), 98765);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("my-gaming-rig-98765"), QStringLiteral("my-gaming-rig.lan")), 98765);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("other-box-98765"), QStringLiteral("my-gaming-rig")), 0);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("bad-target"), QStringLiteral("desktop")), 0);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("init-1"), QStringLiteral("init")), 0);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("nohyphen"), QStringLiteral("nohyphen")), 0);
    // Empty hostname must not trust any lock (NFS/foreign SingletonLock risk).
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("desktop-4242")), 0);
    QCOMPARE(helpers::parse_singleton_lock_target(QStringLiteral("desktop-4242"), QString()), 0);
}

void test_ProcessLauncher::heroic_process_matching()
{
    const QString cfg = QStringLiteral("/home/matt/.config/heroic");

    QVERIFY(helpers::matches_heroic_process(
        QStringLiteral("/tmp/.mount_Dark1HGL/dark1hgl"),
        QStringLiteral("dark1hgl"),
        { QStringLiteral("/tmp/.mount_Dark1HGL/dark1hgl"), QStringLiteral("--no-gui") },
        cfg));
    QVERIFY(helpers::matches_heroic_process(
        QStringLiteral("/opt/Heroic/heroic"),
        QStringLiteral("heroic"),
        { QStringLiteral("/opt/Heroic/heroic") },
        cfg));
    QVERIFY(helpers::matches_heroic_process(
        QStringLiteral("/usr/bin/electron"),
        QStringLiteral("electron"),
        { QStringLiteral("electron"), QStringLiteral("--user-data-dir=/home/matt/.config/heroic") },
        cfg));

    // Recycled PID false-positive checks: tools referencing heroic paths as arguments must NOT match
    QVERIFY(!helpers::matches_heroic_process(
        QStringLiteral("/usr/bin/vim"),
        QStringLiteral("vim"),
        { QStringLiteral("vim"), QStringLiteral("/home/matt/.config/heroic/config.json") },
        cfg));
    QVERIFY(!helpers::matches_heroic_process(
        QStringLiteral("/usr/bin/tail"),
        QStringLiteral("tail"),
        { QStringLiteral("tail"), QStringLiteral("-f"), QStringLiteral("/home/matt/.config/heroic/heroic.log") },
        cfg));
    QVERIFY(!helpers::matches_heroic_process(
        QStringLiteral("/opt/Chiron/pegasus-fe"),
        QStringLiteral("pegasus-fe"),
        { QStringLiteral("pegasus-fe"), QStringLiteral("--user-data-dir=/home/matt/.config/heroic") },
        cfg));
}

void test_ProcessLauncher::heroic_transfer_argv_classification()
{
    using helpers::HeroicTransferKind;
    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/opt/heroic/resources/app.asar.unpacked/build/bin/linux/gogdl"),
        QStringLiteral("--auth-config-path"), QStringLiteral("/home/matt/.config/heroic/gog_store/auth.json"),
        QStringLiteral("save-sync"), QStringLiteral("/home/matt/saves"), QStringLiteral("1207664643"),
    }), HeroicTransferKind::SaveSync);

    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/opt/gogdl"),
        QStringLiteral("download"), QStringLiteral("1207664643"),
    }), HeroicTransferKind::Download);

    // Legendary uses sync-saves (not gogdl's save-sync).
    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/opt/heroic/resources/app.asar.unpacked/build/bin/linux/legendary"),
        QStringLiteral("sync-saves"), QStringLiteral("SomeGame"),
    }), HeroicTransferKind::SaveSync);

    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/usr/bin/aria2c"),
        QStringLiteral("https://example.invalid/game.bin"),
    }), HeroicTransferKind::Download);

    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/opt/gogdl"),
        QStringLiteral("launch"), QStringLiteral("/home/matt/Downloads/My Game"),
    }), HeroicTransferKind::None);

    // Wrappers push the real tool past the first argv slots.
    QCOMPARE(helpers::classify_heroic_transfer_argv({
        QStringLiteral("/usr/bin/env"),
        QStringLiteral("FOO=1"),
        QStringLiteral("nice"),
        QStringLiteral("-n"), QStringLiteral("5"),
        QStringLiteral("/opt/heroic/resources/app.asar.unpacked/build/bin/linux/gogdl"),
        QStringLiteral("save-sync"), QStringLiteral("/tmp/saves"), QStringLiteral("1"),
    }), HeroicTransferKind::SaveSync);
}

void test_ProcessLauncher::heroic_game_like_descendant_classification()
{
    // Wine/Proton/native game binary
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("Witcher3.exe"),
        QStringLiteral("Witcher3.exe"),
        { QStringLiteral("/home/matt/Games/witcher3/Witcher3.exe") }));

    // Game titled Legendary.exe must NOT be treated as the Legendary store CLI
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("Legendary.exe"),
        QStringLiteral("Legendary.exe"),
        { QStringLiteral("/home/matt/Games/Legendary/Legendary.exe") }));
    QVERIFY(!helpers::is_heroic_store_helper_process(
        QStringLiteral("/home/matt/Games/Legendary/Legendary.exe"),
        QStringLiteral("Legendary.exe"),
        QStringLiteral("Legendary.exe"),
        { QStringLiteral("/home/matt/Games/Legendary/Legendary.exe") }));

    // Electron/CEF game (must NOT be dismissed just because the name is electron)
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("electron"),
        QStringLiteral("electron"),
        { QStringLiteral("/home/matt/Games/SomeGame/game"), QStringLiteral("--type=renderer") }));

    // Electron game installed under the default ~/Games/Heroic/ tree must still count
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("electron"),
        QStringLiteral("electron"),
        { QStringLiteral("/home/matt/Games/Heroic/SomeGame/game"), QStringLiteral("--type=renderer") }));

    // Heroic's own Electron helper (argv0 basename is heroic)
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("electron"),
        QStringLiteral("electron"),
        { QStringLiteral("/tmp/.mount_Heroic/heroic"), QStringLiteral("--no-sandbox") }));

    // Heroic helper with argv0=electron but profile dir in argv
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("electron"),
        QStringLiteral("electron"),
        { QStringLiteral("electron"), QStringLiteral("--user-data-dir=/home/matt/.config/heroic") },
        QStringLiteral("/usr/lib/electron/electron")));

    // Ren'Py / Python game must count as the running game
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("python3"),
        QStringLiteral("python3"),
        { QStringLiteral("python3"), QStringLiteral("/home/matt/Games/RenPyGame/game.py") }));

    // Store runners / transfer tools
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("gogdl"), QStringLiteral("gogdl"),
        { QStringLiteral("gogdl"), QStringLiteral("save-sync") }));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("aria2c"), QStringLiteral("aria2c"),
        { QStringLiteral("/usr/bin/aria2c") }));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("python3"), QStringLiteral("python3"),
        { QStringLiteral("python3"), QStringLiteral("/opt/legendary"), QStringLiteral("sync-saves") }));
    QVERIFY(helpers::is_heroic_store_helper_process(
        QStringLiteral("/opt/heroic/resources/app.asar.unpacked/build/bin/linux/legendary"),
        QStringLiteral("legendary"),
        QStringLiteral("legendary"),
        { QStringLiteral("/opt/heroic/resources/app.asar.unpacked/build/bin/linux/legendary"),
          QStringLiteral("launch"), QStringLiteral("app") }));

    // Transient Proton/Wine launch noise / idle helpers
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("bash"), QStringLiteral("bash"),
        { QStringLiteral("/bin/bash"), QStringLiteral("/tmp/run.sh") }));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("sleep"), QStringLiteral("sleep"),
        { QStringLiteral("sleep"), QStringLiteral("0.1") }));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("wineboot"), QStringLiteral("wineboot"), {}));

    // Chromium runtime noise
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("chrome-sandbox"), QStringLiteral("chrome-sandbox"), {}));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("zygote"), QStringLiteral("zygote"), {}));
    QVERIFY(!helpers::heroic_descendant_is_game_like(
        QStringLiteral("broker"), QStringLiteral("broker"), {}));
    // Substring "broker" alone must not hide a game named e.g. stockbroker
    QVERIFY(helpers::heroic_descendant_is_game_like(
        QStringLiteral("stockbroker"), QStringLiteral("stockbroker"),
        { QStringLiteral("/games/stockbroker") }));
}

void test_ProcessLauncher::heroic_fatal_error_detection()
{
    QVERIFY(!helpers::detect_heroic_fatal_launch_error(
        QStringLiteral("ERROR: [ProtocolHandler]: Could not receive game data for 12345!")).isEmpty());
    QVERIFY(!helpers::detect_heroic_fatal_launch_error(
        QStringLiteral("ERROR: [Backend]: Was not possible to launch using Proton-GE")).isEmpty());
    QVERIFY(!helpers::detect_heroic_fatal_launch_error(
        QStringLiteral("INFO: [ProtocolHandler]: \"Witcher 3\" not installed.")).isEmpty());
    QVERIFY(helpers::detect_heroic_fatal_launch_error(
        QStringLiteral("INFO: [Backend]: Launching Witcher 3 (1207658695)")).isEmpty());
}

void test_ProcessLauncher::heroic_closes_lingering_singleton_instance()
{
    QTemporaryDir tmpdir;
    QVERIFY(tmpdir.isValid());

    QProcess lingering_heroic;
    lingering_heroic.start(QStringLiteral("/bin/sh"), {
        QStringLiteral("-c"),
        QStringLiteral("trap 'exit 0' TERM; while true; do sleep 0.1; done"),
        QStringLiteral("dark1hgl"),
        QStringLiteral("--user-data-dir=%1").arg(tmpdir.path()),
    });
    QVERIFY(lingering_heroic.waitForStarted(3000));
    const qint64 lingering_pid = lingering_heroic.processId();
    QVERIFY(lingering_pid > 1);

    const QString lock_path = QDir(tmpdir.path()).filePath(QStringLiteral("SingletonLock"));
    const QByteArray lock_target = QStringLiteral("%1-%2").arg(QSysInfo::machineHostName()).arg(lingering_pid).toLocal8Bit();
    QCOMPARE(::symlink(lock_target.constData(), QFile::encodeName(lock_path).constData()), 0);

    model::Game game(QStringLiteral("HeroicCleanupTest"));
    game.setLaunchCmd(QStringLiteral("/bin/true --user-data-dir=%1 --no-gui heroic://launch/gog/123?gui=false")
                          .arg(tmpdir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-cleanup-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);
    QSignalSpy spy_err(&launcher, &ProcessLauncher::processLaunchError);
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(5000));
    QCOMPARE(spy_ok.count(), 1);
    QCOMPARE(spy_err.count(), 0);
    QCOMPARE(spy_finished.count(), 1);

    QVERIFY(lingering_heroic.state() == QProcess::NotRunning || lingering_heroic.waitForFinished(1000));
}

void test_ProcessLauncher::heroic_waits_for_save_sync_before_closing()
{
    QTemporaryDir tmpdir;
    QVERIFY(tmpdir.isValid());

    const QString marker_file = QDir(tmpdir.path()).filePath(QStringLiteral("sync_done"));
    const QString fake_gogdl = QDir(tmpdir.path()).filePath(QStringLiteral("gogdl"));
    {
        QFile f(fake_gogdl);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray script =
            "#!/bin/sh\n"
            "sleep 0.4\n"
            "echo done > \"" + QFile::encodeName(marker_file) + "\"\n";
        QCOMPARE(f.write(script), static_cast<qint64>(script.size()));
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }

    QProcess heroic_with_sync;
    heroic_with_sync.start(QStringLiteral("/bin/sh"), {
        QStringLiteral("-c"),
        QStringLiteral("trap 'exit 0' TERM; \"%1\" save-sync /tmp/saves 123 & while true; do sleep 0.05; done").arg(fake_gogdl),
        QStringLiteral("dark1hgl"),
        QStringLiteral("--user-data-dir=%1").arg(tmpdir.path()),
    });
    QVERIFY(heroic_with_sync.waitForStarted(3000));
    const qint64 heroic_pid = heroic_with_sync.processId();
    QVERIFY(heroic_pid > 1);
    // Give the shell a moment to spawn the fake gogdl save-sync child.
    QTest::qWait(100);

    const QString lock_path = QDir(tmpdir.path()).filePath(QStringLiteral("SingletonLock"));
    const QByteArray lock_target = QStringLiteral("%1-%2").arg(QSysInfo::machineHostName()).arg(heroic_pid).toLocal8Bit();
    QCOMPARE(::symlink(lock_target.constData(), QFile::encodeName(lock_path).constData()), 0);

    model::Game game(QStringLiteral("HeroicSaveSyncWaitTest"));
    game.setLaunchCmd(QStringLiteral("/bin/true --user-data-dir=%1 --no-gui heroic://launch/gog/123?gui=false")
                          .arg(tmpdir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-sync-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(6000));

    // The gogdl save-sync child must have finished writing its marker before Heroic was closed.
    QVERIFY2(QFileInfo::exists(marker_file), "gogdl save-sync was interrupted before completing");
    QVERIFY(heroic_with_sync.state() == QProcess::NotRunning || heroic_with_sync.waitForFinished(1500));
}

void test_ProcessLauncher::heroic_does_not_kill_active_download()
{
    QTemporaryDir tmpdir;
    QVERIFY(tmpdir.isValid());

    const QString fake_gogdl = QDir(tmpdir.path()).filePath(QStringLiteral("gogdl"));
    {
        QFile f(fake_gogdl);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray script =
            "#!/bin/sh\n"
            "trap 'exit 0' TERM\n"
            "while true; do sleep 0.1; done\n";
        QCOMPARE(f.write(script), static_cast<qint64>(script.size()));
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }

    QProcess heroic_downloading;
    heroic_downloading.start(QStringLiteral("/bin/sh"), {
        QStringLiteral("-c"),
        QStringLiteral("trap 'kill $child 2>/dev/null; exit 0' TERM; \"%1\" download 123 & child=$!; while true; do sleep 0.1; done").arg(fake_gogdl),
        QStringLiteral("dark1hgl"),
        QStringLiteral("--user-data-dir=%1").arg(tmpdir.path()),
    });
    QVERIFY(heroic_downloading.waitForStarted(3000));
    const qint64 heroic_pid = heroic_downloading.processId();
    QVERIFY(heroic_pid > 1);
    QTest::qWait(100);

    const QString lock_path = QDir(tmpdir.path()).filePath(QStringLiteral("SingletonLock"));
    const QByteArray lock_target = QStringLiteral("%1-%2").arg(QSysInfo::machineHostName()).arg(heroic_pid).toLocal8Bit();
    QCOMPARE(::symlink(lock_target.constData(), QFile::encodeName(lock_path).constData()), 0);

    model::Game game(QStringLiteral("HeroicDownloadProtectTest"));
    game.setLaunchCmd(QStringLiteral("/bin/true --user-data-dir=%1 --no-gui heroic://launch/gog/123?gui=false")
                          .arg(tmpdir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-download-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_err(&launcher, &ProcessLauncher::processLaunchError);
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_err.count() || spy_err.wait(5000));
    QCOMPARE(spy_ok.count(), 0);

    // Heroic must remain running so the active download is not interrupted,
    // and Chiron must refuse to start a second instance against a held lock.
    QCOMPARE(heroic_downloading.state(), QProcess::Running);

    heroic_downloading.terminate();
    QVERIFY(heroic_downloading.waitForFinished(2000));
}

void test_ProcessLauncher::heroic_keeps_unrelated_profile_running()
{
    QTemporaryDir target_dir;
    QTemporaryDir unrelated_dir;
    QVERIFY(target_dir.isValid());
    QVERIFY(unrelated_dir.isValid());

    QProcess unrelated_heroic;
    unrelated_heroic.start(QStringLiteral("/bin/sh"), {
        QStringLiteral("-c"),
        QStringLiteral("trap 'exit 0' TERM; while true; do sleep 0.1; done"),
        QStringLiteral("heroic"),
        QStringLiteral("--user-data-dir=%1").arg(unrelated_dir.path()),
    });
    QVERIFY(unrelated_heroic.waitForStarted(3000));
    const qint64 unrelated_pid = unrelated_heroic.processId();
    QVERIFY(unrelated_pid > 1);

    const QString unrelated_lock = QDir(unrelated_dir.path()).filePath(QStringLiteral("SingletonLock"));
    const QByteArray lock_target = QStringLiteral("%1-%2").arg(QSysInfo::machineHostName()).arg(unrelated_pid).toLocal8Bit();
    QCOMPARE(::symlink(lock_target.constData(), QFile::encodeName(unrelated_lock).constData()), 0);

    model::Game game(QStringLiteral("HeroicIsolatedProfileTest"));
    game.setLaunchCmd(QStringLiteral("/bin/true --user-data-dir=%1 --no-gui heroic://launch/gog/123?gui=false")
                          .arg(target_dir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-isolated-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(5000));

    // Unrelated Heroic instance using a different user-data-dir must still be running.
    QCOMPARE(unrelated_heroic.state(), QProcess::Running);

    unrelated_heroic.terminate();
    QVERIFY(unrelated_heroic.waitForFinished(2000));
}

void test_ProcessLauncher::flatpak_heroic_launch_skips_native_lock_close()
{
    // Flatpak launches leave user_data_dir empty. Previously that made
    // close_heroic_instances scan every native ~/.config/{heroic,Dark1HGL}
    // SingletonLock and SIGTERM those sessions. Launching a Flatpak GOG game
    // must leave a native Dark1HGL/Heroic AppImage alone.
    QTemporaryDir native_dir;
    QVERIFY(native_dir.isValid());

    QProcess native_heroic;
    native_heroic.start(QStringLiteral("/bin/sh"), {
        QStringLiteral("-c"),
        QStringLiteral("trap 'exit 0' TERM; while true; do sleep 0.1; done"),
        QStringLiteral("dark1hgl"),
        QStringLiteral("--user-data-dir=%1").arg(native_dir.path()),
    });
    QVERIFY(native_heroic.waitForStarted(3000));
    const qint64 native_pid = native_heroic.processId();
    QVERIFY(native_pid > 1);

    // Plant the native lock where close_heroic_instances looks when user_data_dir
    // is empty (XDG config roots). Prefer a writable temp via $XDG_CONFIG_HOME.
    const QByteArray old_xdg = qgetenv("XDG_CONFIG_HOME");
    QTemporaryDir xdg_home;
    QVERIFY(xdg_home.isValid());
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(xdg_home.path()));

    const QString native_cfg = QDir(xdg_home.path()).filePath(QStringLiteral("Dark1HGL"));
    QVERIFY(QDir().mkpath(native_cfg));
    const QString native_lock = QDir(native_cfg).filePath(QStringLiteral("SingletonLock"));
    const QByteArray lock_target = QStringLiteral("%1-%2").arg(QSysInfo::machineHostName()).arg(native_pid).toLocal8Bit();
    QCOMPARE(::symlink(lock_target.constData(), QFile::encodeName(native_lock).constData()), 0);

    model::Game game(QStringLiteral("FlatpakHeroicIsolationTest"));
    // Package id in argv marks the launch as Flatpak even when the binary is /bin/true.
    game.setLaunchCmd(QStringLiteral(
        "/bin/true run com.heroicgameslauncher.hgl --no-gui heroic://launch/gog/123?gui=false"));
    model::GameFile gamefile(QStringLiteral("/tmp/flatpak-heroic-isolation-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);
    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(5000));

    QCOMPARE(native_heroic.state(), QProcess::Running);

    native_heroic.terminate();
    QVERIFY(native_heroic.waitForFinished(2000));
    if (old_xdg.isNull())
        qunsetenv("XDG_CONFIG_HOME");
    else
        qputenv("XDG_CONFIG_HOME", old_xdg);
}

void test_ProcessLauncher::heroic_closes_post_exit_singleton_instance()
{
    QTemporaryDir tmpdir;
    QVERIFY(tmpdir.isValid());

    const QString pid_file = QDir(tmpdir.path()).filePath(QStringLiteral("spawned.pid"));
    const QString script_path = QDir(tmpdir.path()).filePath(QStringLiteral("fake-heroic.sh"));
    {
        QFile f(script_path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        // Simulate a launcher that leaves a detached Heroic/Dark1HGL process holding SingletonLock
        const QByteArray script =
            "#!/bin/sh\n"
            "/bin/sh -c \"trap 'exit 0' TERM; while true; do sleep 0.1; done\" dark1hgl --user-data-dir="
            + QFile::encodeName(tmpdir.path()) + " >/dev/null 2>&1 &\n"
            "child_pid=$!\n"
            "echo \"$child_pid\" > " + QFile::encodeName(pid_file) + "\n"
            "ln -sfn \"" + QSysInfo::machineHostName().toLocal8Bit() + "-${child_pid}\" " + QFile::encodeName(QDir(tmpdir.path()).filePath(QStringLiteral("SingletonLock"))) + "\n"
            "exit 0\n";
        QCOMPARE(f.write(script), static_cast<qint64>(script.size()));
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }

    model::Game game(QStringLiteral("HeroicPostExitTest"));
    game.setLaunchCmd(QStringLiteral("%1 --user-data-dir=%2 --no-gui heroic://launch/gog/123?gui=false")
                          .arg(script_path, tmpdir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-post-exit-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);
    QSignalSpy spy_err(&launcher, &ProcessLauncher::processLaunchError);
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(5000));
    QCOMPARE(spy_ok.count(), 1);
    QCOMPARE(spy_err.count(), 0);
    QCOMPARE(spy_finished.count(), 1);

    QFile pf(pid_file);
    QVERIFY(pf.open(QIODevice::ReadOnly | QIODevice::Text));
    const qint64 spawned_pid = QString::fromLocal8Bit(pf.readAll()).trimmed().toLongLong();
    QVERIFY(spawned_pid > 1);
    // ProcessLauncher's post-exit cleanup must have terminated the detached Heroic process
    // (wait briefly for init to reap if it just exited into zombie state).
    bool exited = false;
    for (int i = 0; i < 40; ++i) {
        if (::kill(static_cast<pid_t>(spawned_pid), 0) == -1) {
            exited = true;
            break;
        }
        QFile sf(QStringLiteral("/proc/%1/status").arg(spawned_pid));
        if (!sf.open(QIODevice::ReadOnly) || sf.readAll().contains("State:\tZ")) {
            exited = true;
            break;
        }
        QTest::qWait(25);
    }
    QVERIFY2(exited, "Detached Heroic/Dark1HGL process was still alive after game exit");
}

void test_ProcessLauncher::heroic_aborts_stuck_headless_on_fatal_error()
{
    QTemporaryDir tmpdir;
    QVERIFY(tmpdir.isValid());

    const QString script_path = QDir(tmpdir.path()).filePath(QStringLiteral("stuck-heroic.sh"));
    {
        QFile f(script_path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray script =
            "#!/bin/sh\n"
            "echo 'ERROR: [ProtocolHandler]: Could not receive game data for 99999!'\n"
            "trap 'exit 0' TERM\n"
            "while true; do sleep 0.1; done\n";
        QCOMPARE(f.write(script), static_cast<qint64>(script.size()));
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    }

    model::Game game(QStringLiteral("HeroicStuckTest"));
    game.setLaunchCmd(QStringLiteral("%1 --user-data-dir=%2 --no-gui heroic://launch/gog/99999?gui=false")
                          .arg(script_path, tmpdir.path()));
    model::GameFile gamefile(QStringLiteral("/tmp/heroic-stuck-test"), game);

    ProcessLauncher launcher;
    QSignalSpy spy_ok(&launcher, &ProcessLauncher::processLaunchOk);
    QSignalSpy spy_runtime_err(&launcher, &ProcessLauncher::processRuntimeError);
    QSignalSpy spy_finished(&launcher, &ProcessLauncher::processFinished);

    launcher.onLaunchRequested(&gamefile);
    QVERIFY(spy_finished.count() || spy_finished.wait(6000));
    QCOMPARE(spy_ok.count(), 1);
    QCOMPARE(spy_runtime_err.count(), 1);
    QCOMPARE(spy_finished.count(), 1);
}

void test_ProcessLauncher::linux_child_env_sanitization()
{
    // Non-AppImage: preserve all user-configured variables intact
    {
        QProcessEnvironment src;
        src.insert(QStringLiteral("LD_LIBRARY_PATH"), QStringLiteral("/opt/custom/lib"));
        src.insert(QStringLiteral("LD_PRELOAD"), QStringLiteral("/usr/lib/libMangoHud.so"));
        src.insert(QStringLiteral("PYTHONPATH"), QStringLiteral("/opt/custom/py"));
        src.insert(QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral("/usr/lib/qt/plugins"));
        src.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QStringLiteral("kde"));

        const QProcessEnvironment out = platform::sanitized_linux_child_environment(
            src, QStringLiteral("/usr/bin/retroarch"), {});
        QCOMPARE(out.value(QStringLiteral("LD_LIBRARY_PATH")), QStringLiteral("/opt/custom/lib"));
        QCOMPARE(out.value(QStringLiteral("LD_PRELOAD")), QStringLiteral("/usr/lib/libMangoHud.so"));
        QCOMPARE(out.value(QStringLiteral("PYTHONPATH")), QStringLiteral("/opt/custom/py"));
        QCOMPARE(out.value(QStringLiteral("QT_PLUGIN_PATH")), QStringLiteral("/usr/lib/qt/plugins"));
        QCOMPARE(out.value(QStringLiteral("QT_QPA_PLATFORMTHEME")), QStringLiteral("kde"));
        QVERIFY(!out.contains(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN")));

        const QProcessEnvironment appimage_child = platform::sanitized_linux_child_environment(
            src, QStringLiteral("/opt/Dark1HGL.AppImage"), {});
        QCOMPARE(appimage_child.value(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN")), QStringLiteral("1"));
    }

    // Inside AppImage: strip APPDIR-prefixed entries while preserving user entries
    {
        QProcessEnvironment src;
        src.insert(QStringLiteral("APPDIR"), QStringLiteral("/tmp/.mount_Chiron123"));
        src.insert(QStringLiteral("APPIMAGE"), QStringLiteral("/opt/Chiron.AppImage"));
        src.insert(QStringLiteral("ARGV0"), QStringLiteral("/opt/Chiron.AppImage"));
        src.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QStringLiteral("gtk3"));
        src.insert(QStringLiteral("PATH"),
                   QStringLiteral("/tmp/.mount_Chiron123/usr/bin:/usr/bin:/bin"));
        src.insert(QStringLiteral("LD_LIBRARY_PATH"),
                   QStringLiteral("/tmp/.mount_Chiron123/usr/lib:/opt/user/lib:/tmp/.mount_Chiron123/lib"));
        src.insert(QStringLiteral("LD_PRELOAD"),
                   QStringLiteral("/tmp/.mount_Chiron123/usr/lib/liboverride.so /usr/lib/libMangoHud.so"));
        src.insert(QStringLiteral("PYTHONPATH"),
                   QStringLiteral("/tmp/.mount_Chiron123/usr/lib/python3:/opt/user/py"));
        src.insert(QStringLiteral("PYTHONHOME"), QStringLiteral("/tmp/.mount_Chiron123/usr"));
        src.insert(QStringLiteral("QT_PLUGIN_PATH"),
                   QStringLiteral("/tmp/.mount_Chiron123/usr/plugins"));

        const QProcessEnvironment out = platform::sanitized_linux_child_environment(
            src, QStringLiteral("/usr/bin/game"), {});
        QVERIFY(!out.contains(QStringLiteral("APPDIR")));
        QVERIFY(!out.contains(QStringLiteral("APPIMAGE")));
        QVERIFY(!out.contains(QStringLiteral("ARGV0")));
        QVERIFY(!out.contains(QStringLiteral("QT_QPA_PLATFORMTHEME")));
        QCOMPARE(out.value(QStringLiteral("PATH")), QStringLiteral("/usr/bin:/bin"));
        QCOMPARE(out.value(QStringLiteral("LD_LIBRARY_PATH")), QStringLiteral("/opt/user/lib"));
        QCOMPARE(out.value(QStringLiteral("LD_PRELOAD")), QStringLiteral("/usr/lib/libMangoHud.so"));
        QCOMPARE(out.value(QStringLiteral("PYTHONPATH")), QStringLiteral("/opt/user/py"));
        QVERIFY(!out.contains(QStringLiteral("PYTHONHOME")));
        QVERIFY(!out.contains(QStringLiteral("QT_PLUGIN_PATH")));
        QCOMPARE(out.value(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN")), QStringLiteral("1"));
    }

    // APPIMAGE without APPDIR: drop markers, but do not wipe user LD_*/PYTHON* entries
    {
        QProcessEnvironment src;
        src.insert(QStringLiteral("APPIMAGE"), QStringLiteral("/opt/Chiron.AppImage"));
        src.insert(QStringLiteral("LD_PRELOAD"), QStringLiteral("/usr/lib/libMangoHud.so"));
        src.insert(QStringLiteral("LD_LIBRARY_PATH"), QStringLiteral("/opt/user/lib"));
        src.insert(QStringLiteral("PYTHONPATH"), QStringLiteral("/opt/user/py"));

        const QProcessEnvironment out = platform::sanitized_linux_child_environment(
            src, QStringLiteral("/usr/bin/game"), {});
        QVERIFY(!out.contains(QStringLiteral("APPIMAGE")));
        QCOMPARE(out.value(QStringLiteral("LD_PRELOAD")), QStringLiteral("/usr/lib/libMangoHud.so"));
        QCOMPARE(out.value(QStringLiteral("LD_LIBRARY_PATH")), QStringLiteral("/opt/user/lib"));
        QCOMPARE(out.value(QStringLiteral("PYTHONPATH")), QStringLiteral("/opt/user/py"));
        QCOMPARE(out.value(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN")), QStringLiteral("1"));
    }
}
#endif


QTEST_MAIN(test_ProcessLauncher)
#include "test_ProcessLauncher.moc"
