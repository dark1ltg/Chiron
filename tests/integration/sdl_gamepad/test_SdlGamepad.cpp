// Pegasus Frontend
// Copyright (C) 2017-2019  Mátyás Mustoha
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

#include "CliArgs.h"
#include "Paths.h"
#include "model/internal/GamepadAxisNavigation.h"
#include "model/internal/GamepadButtonNavigation.h"
#include "model/internal/GamepadManagerSDL2.h"

#include <SDL.h>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QWindow>


class test_SdlGamepad : public QObject {
    Q_OBJECT

private slots:
    void inits();
    void update_mapping_preserves_axis_modifiers();
    void update_mapping_replaces_split_axis_and_inverted_conflict();
    void user_config_overrides_system_config();
    void stop_all_releases_held_buttons();
    void dual_stick_axis_navigation_independent_sources();
};

void test_SdlGamepad::inits()
{
    QCOMPARE(SDL_Init(SDL_INIT_GAMECONTROLLER), 0);
    SDL_Quit();
}

void test_SdlGamepad::update_mapping_preserves_axis_modifiers()
{
    const std::string guid = "030000005e0400008e02000010010000";
    const std::string utf8_name = "8BitDo Pro 2 \xE2\x80\x94 Caf\xC3\xA9";
    const std::string current =
        guid + "," + utf8_name + ","
        "a:b0,b:b1,dpdown:+a7,dpup:-a7,lefttrigger:+a2,leftx:a0,lefty:a1~,"
        "righttrigger:-a5~,x:b2,y:b3,platform:Linux,";

    const std::string updated = model::GamepadManagerSDL2::update_sdl_mapping_string(
        current, guid, utf8_name, "a", "b2", "Linux");

    QVERIFY(updated.find(guid + "," + utf8_name + ",") == 0);
    QVERIFY(updated.find(",a:b2,") != std::string::npos);
    QVERIFY(updated.find(",b:b1,") != std::string::npos);
    QVERIFY(updated.find(",dpdown:+a7,") != std::string::npos);
    QVERIFY(updated.find(",dpup:-a7,") != std::string::npos);
    QVERIFY(updated.find(",lefttrigger:+a2,") != std::string::npos);
    QVERIFY(updated.find(",lefty:a1~,") != std::string::npos);
    QVERIFY(updated.find(",righttrigger:-a5~,") != std::string::npos);
    QVERIFY(updated.find(",y:b3,") != std::string::npos);
    QVERIFY(updated.find(",x:b2,") == std::string::npos);
    QVERIFY(updated.find(",a:b0,") == std::string::npos);
    QVERIFY(updated.find(",platform:Linux,") != std::string::npos);

    QCOMPARE(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER), 0);
    QVERIFY(SDL_GameControllerAddMapping(updated.c_str()) >= 0);
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

void test_SdlGamepad::update_mapping_replaces_split_axis_and_inverted_conflict()
{
    const std::string guid = "030000005e0400008e02000010010001";
    const std::string name = "Split Axis Pad";

    // Remapping leftx should remove both +leftx and -leftx split entries
    const std::string split_current =
        guid + "," + name + ",+leftx:b10,-leftx:b11,lefty:a1~,a:b0,platform:Linux,";
    const std::string split_updated = model::GamepadManagerSDL2::update_sdl_mapping_string(
        split_current, guid, name, "leftx", "a0", "Linux");

    QVERIFY(split_updated.find(",leftx:a0,") != std::string::npos);
    QVERIFY(split_updated.find("+leftx:") == std::string::npos);
    QVERIFY(split_updated.find("-leftx:") == std::string::npos);
    QVERIFY(split_updated.find(",lefty:a1~,") != std::string::npos);

    // Remapping lefty to a1 should clear a conflicting righty:a1~
    const std::string inv_current =
        guid + "," + name + ",leftx:a0,righty:a1~,lefttrigger:+a2,platform:Linux,";
    const std::string inv_updated = model::GamepadManagerSDL2::update_sdl_mapping_string(
        inv_current, guid, name, "lefty", "a1", "Linux");

    QVERIFY(inv_updated.find(",lefty:a1,") != std::string::npos);
    QVERIFY(inv_updated.find("righty:a1~") == std::string::npos);
    QVERIFY(inv_updated.find(",lefttrigger:+a2,") != std::string::npos);
}

void test_SdlGamepad::user_config_overrides_system_config()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());

    const QString user_cfg_root = QDir(sandbox.path()).filePath(QStringLiteral("user_cfg"));
    const QString sys_cfg_root = QDir(sandbox.path()).filePath(QStringLiteral("sys_cfg"));
    QVERIFY(QDir().mkpath(user_cfg_root + QStringLiteral("/chiron")));
    QVERIFY(QDir().mkpath(sys_cfg_root + QStringLiteral("/chiron")));

    qputenv("XDG_CONFIG_HOME", user_cfg_root.toUtf8());
    qputenv("XDG_CONFIG_DIRS", sys_cfg_root.toUtf8());
    QCoreApplication::setApplicationName(QStringLiteral("chiron"));

    const char* test_guid_str = "03000000deadbeef0000000012345678";
    const QString user_cfg_dir = paths::writableConfigDir();
    QVERIFY(QDir().mkpath(user_cfg_dir));

    {
        QFile sys_file(sys_cfg_root + QStringLiteral("/chiron/sdl_controllers.txt"));
        QVERIFY(sys_file.open(QIODevice::WriteOnly | QIODevice::Text));
        sys_file.write(QByteArray(test_guid_str) + ",System Pad,a:b0,b:b1,platform:Linux,\n");
    }
    {
        QFile user_file(user_cfg_dir + QStringLiteral("/sdl_controllers.txt"));
        QVERIFY(user_file.open(QIODevice::WriteOnly | QIODevice::Text));
        user_file.write(QByteArray(test_guid_str) + ",User Pad,a:b3,b:b2,lefty:a1~,platform:Linux,\n");
    }

    backend::CliArgs args;
    args.enable_gamepad_autoconfig = false;
    model::GamepadManagerSDL2 manager(nullptr);
    manager.start(args);

    const SDL_JoystickGUID guid = SDL_JoystickGetGUIDFromString(test_guid_str);
    char* const active_raw = SDL_GameControllerMappingForGUID(guid);
    QVERIFY(active_raw != nullptr);
    const std::string active(active_raw);
    SDL_free(active_raw);

    manager.stop();

    QVERIFY2(active.find("User Pad") != std::string::npos, active.c_str());
    QVERIFY2(active.find("a:b3") != std::string::npos, active.c_str());
    QVERIFY2(active.find("lefty:a1~") != std::string::npos, active.c_str());
    QVERIFY2(active.find("System Pad") == std::string::npos, active.c_str());
}

void test_SdlGamepad::stop_all_releases_held_buttons()
{
    struct KeyRecorder : public QObject {
        QList<QPair<QEvent::Type, int>> events;
        bool eventFilter(QObject*, QEvent* event) override {
            if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
                auto* const key_ev = static_cast<QKeyEvent*>(event);
                events.append({ event->type(), key_ev->key() });
            }
            return false;
        }
    };

    QWindow win;
    win.resize(100, 100);
    win.show();
    win.requestActivate();
    if (!QTest::qWaitForWindowActive(&win, 1000) || !QGuiApplication::focusWindow())
        QSKIP("No focus window available in this QPA environment");

    KeyRecorder recorder;
    QGuiApplication::focusWindow()->installEventFilter(&recorder);

    GamepadButtonNavigation nav;
    nav.onButtonChanged(1, GamepadButton::SOUTH, true);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 1);
    QCOMPARE(recorder.events.at(0).first, QEvent::KeyPress);

    nav.stopAll();
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 2);
    QCOMPARE(recorder.events.at(1).first, QEvent::KeyRelease);
    QCOMPARE(recorder.events.at(1).second, recorder.events.at(0).second);

    // Calling stopAll() again when nothing is held must not emit duplicate releases.
    nav.stopAll();
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 2);
}

void test_SdlGamepad::dual_stick_axis_navigation_independent_sources()
{
    struct KeyRecorder : public QObject {
        QList<QPair<QEvent::Type, int>> events;
        bool eventFilter(QObject*, QEvent* event) override {
            if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
                auto* const key_ev = static_cast<QKeyEvent*>(event);
                events.append({ event->type(), key_ev->key() });
            }
            return false;
        }
    };

    QWindow win;
    win.resize(100, 100);
    win.show();
    win.requestActivate();
    if (!QTest::qWaitForWindowActive(&win, 1000) || !QGuiApplication::focusWindow())
        QSKIP("No focus window available in this QPA environment");

    KeyRecorder recorder;
    QGuiApplication::focusWindow()->installEventFilter(&recorder);

    GamepadAxisNavigation axis_nav;
    GamepadButtonNavigation btn_nav;
    QObject::connect(&axis_nav, &GamepadAxisNavigation::buttonChanged,
                     &btn_nav, &GamepadButtonNavigation::onAxisButtonChanged);

    // Push both left and right sticks to LEFT (-1.0)
    axis_nav.onAxisEvent(1, GamepadAxis::LEFTX, -1.0);
    axis_nav.onAxisEvent(1, GamepadAxis::RIGHTX, -1.0);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 1);
    QCOMPARE(recorder.events.at(0).first, QEvent::KeyPress);
    QCOMPARE(recorder.events.at(0).second, static_cast<int>(Qt::Key_Left));

    // Releasing left stick must NOT release Key_Left while right stick is still held left
    axis_nav.onAxisEvent(1, GamepadAxis::LEFTX, 0.0);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 1);

    // Releasing right stick now releases Key_Left
    axis_nav.onAxisEvent(1, GamepadAxis::RIGHTX, 0.0);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 2);
    QCOMPARE(recorder.events.at(1).first, QEvent::KeyRelease);
    QCOMPARE(recorder.events.at(1).second, static_cast<int>(Qt::Key_Left));

    // Disconnecting a device while right stick is held must release Key_Right cleanly
    axis_nav.onAxisEvent(2, GamepadAxis::RIGHTX, 1.0);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 3);
    QCOMPARE(recorder.events.at(2).first, QEvent::KeyPress);
    QCOMPARE(recorder.events.at(2).second, static_cast<int>(Qt::Key_Right));

    btn_nav.onDeviceDisconnected(2);
    QCoreApplication::processEvents();
    QCOMPARE(recorder.events.size(), 4);
    QCOMPARE(recorder.events.at(3).first, QEvent::KeyRelease);
    QCOMPARE(recorder.events.at(3).second, static_cast<int>(Qt::Key_Right));
}


QTEST_MAIN(test_SdlGamepad)
#include "test_SdlGamepad.moc"
