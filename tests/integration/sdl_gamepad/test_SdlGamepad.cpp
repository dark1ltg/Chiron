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
#include "model/internal/GamepadManagerSDL2.h"

#include <SDL.h>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>


class test_SdlGamepad : public QObject {
    Q_OBJECT

private slots:
    void inits();
    void update_mapping_preserves_axis_modifiers();
    void update_mapping_replaces_split_axis_and_inverted_conflict();
    void user_config_overrides_system_config();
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


QTEST_MAIN(test_SdlGamepad)
#include "test_SdlGamepad.moc"
