// Pegasus Frontend
// Copyright (C) 2017-2020  Mátyás Mustoha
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

#include "PlayniteLaunchHelper.h"

#include "PlayniteComponents.h"
#include "providers/ProviderUtils.h"
#include "utils/CommandTokenizer.h"

#include <QDir>
#include <QFileInfo>

namespace providers {
namespace playnite {

namespace {
QString build_launch_cmd(const QString& exec_cmd, const QString& args)
{
    return args.isEmpty()
        ? exec_cmd
        : QStringLiteral("%1 %2").arg(exec_cmd, args);
}

bool is_absolute_or_drive_path(const QString& path)
{
    if (QFileInfo(path).isAbsolute())
        return true;
    // Handle Windows drive paths (e.g. C:\...) even when running tests on POSIX
    return path.size() >= 3
        && path[0].isLetter()
        && path[1] == QLatin1Char(':')
        && (path[2] == QLatin1Char('/') || path[2] == QLatin1Char('\\'));
}
} // namespace

PlayniteLaunchHelper::PlayniteLaunchHelper()
    : m_steam_call(providers::find_steam_call())
{}

PlayniteGameLaunchInfo::LaunchType PlayniteLaunchHelper::get_launch_type_enum(const int type)
{
    switch(type) {
        case 0:
            return PlayniteGameLaunchInfo::LaunchType::INSTALLED;
        case 1:
            return PlayniteGameLaunchInfo::LaunchType::STEAM;
        case 2:
            return PlayniteGameLaunchInfo::LaunchType::EMULATOR;
        default:
            return PlayniteGameLaunchInfo::LaunchType::UNKNOWN;
    }
}

PlayniteGameLaunchInfo PlayniteLaunchHelper::get_game_launch_info(
    const PlayniteGame& game_info,
    const PlayniteComponents& components) const
{
    const PlayniteGame::PlayAction& play_action = game_info.play_action;
    const PlayniteGameLaunchInfo::LaunchType& launch_type = get_launch_type_enum(play_action.type);
    QString path;
    QString working_dir;
    QString launch_cmd;

    if (launch_type == PlayniteGameLaunchInfo::LaunchType::INSTALLED) {
        QString action_path = play_action.path;
        action_path.replace(QStringLiteral("{InstallDir}"), game_info.install_directory);
        path = is_absolute_or_drive_path(action_path)
            ? QDir::cleanPath(action_path)
            : QDir::cleanPath(QStringLiteral("%1/%2").arg(game_info.install_directory, action_path));
        working_dir = play_action.working_dir;
        working_dir.replace(QStringLiteral("{InstallDir}"), game_info.install_directory);
        launch_cmd = build_launch_cmd(utils::escape_command(path), play_action.arguments);
    }
    else if (launch_type == PlayniteGameLaunchInfo::LaunchType::STEAM) {
        const QString args = QStringLiteral("%1 %2").arg(play_action.path, play_action.arguments);
        launch_cmd = build_launch_cmd(m_steam_call, args);
    }
    else if (launch_type == PlayniteGameLaunchInfo::LaunchType::EMULATOR) {
        const auto emu_it = components.emulators.find(play_action.emulator_id);
        if (emu_it != components.emulators.cend()) {
            const PlayniteEmulator& emulator = emu_it->second;
            const auto profile_it = emulator.profiles.find(play_action.emulator_profile_id);
            if (profile_it != emulator.profiles.cend()) {
                const PlayniteEmulator::EmulatorProfile& emu_profile = profile_it->second;
                QString args = emu_profile.arguments;
                args.replace(QStringLiteral("\"{ImagePath}\""), QStringLiteral("{file.path}"));
                args.replace(QStringLiteral("{ImagePath}"), QStringLiteral("{file.path}"));
                const QString exec_path = QDir::cleanPath(emu_profile.executable);
                path = game_info.game_image_path;
                working_dir = emu_profile.working_dir;
                launch_cmd = build_launch_cmd(utils::escape_command(exec_path), args);
            }
        }
    }

    PlayniteGameLaunchInfo launch_info;
    launch_info.type = launch_type;
    launch_info.path = QDir::cleanPath(path);
    launch_info.working_dir = QDir::cleanPath(working_dir);
    launch_info.launch_cmd = launch_cmd;
    return launch_info;
}

} // namespace playnite
} // namespace providers
