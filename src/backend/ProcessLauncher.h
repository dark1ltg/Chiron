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


#pragma once

#include <QObject>
#include <QProcess>
#include <vector>

namespace model { class GameFile; }


namespace helpers {
QString abs_launchcmd(const QString& cmd, const QString& base_dir);
QString abs_workdir(const QString& workdir, const QString& base_dir, const QString& fallback_workdir);
#ifdef Q_OS_LINUX
struct HeroicLaunchInfo {
    bool is_heroic_launch = false;
    bool is_flatpak = false;
    bool is_no_gui = false;
    bool sideload_browser = false;
    bool sideload_launch_url = false;
    QString user_data_dir;
};
enum class HeroicTransferKind {
    None,
    SaveSync,
    Download,
};
struct FlatpakPsState {
    bool running = false;
    std::vector<qint64> pids;
};
HeroicLaunchInfo extract_heroic_launch_info(const QString& command, const QStringList& args);
qint64 parse_singleton_lock_target(const QString& target, const QString& local_hostname = QString());
bool matches_heroic_process(const QString& exe_path, const QString& comm, const QStringList& argv, const QString& expected_user_data_dir);
HeroicTransferKind classify_heroic_transfer_argv(const QStringList& argv);
bool is_heroic_store_helper_process(
    const QString& exe_path,
    const QString& exe_name,
    const QString& comm,
    const QStringList& argv);
bool heroic_descendant_is_game_like(
    const QString& exe_name,
    const QString& comm,
    const QStringList& argv,
    const QString& exe_path = QString());
FlatpakPsState parse_flatpak_ps_output(const QString& output, const QString& app_id);
QString detect_heroic_fatal_launch_error(const QString& line);
#endif
} // namespace helpers


/// Launches and manages external processes
///
/// Launches external processes and detects their success or failure.
class ProcessLauncher : public QObject {
    Q_OBJECT

public:
    explicit ProcessLauncher(QObject* parent = nullptr);

signals:
    void processLaunchOk();
    void processLaunchError(QString);
    void processRuntimeError(QString);
    void processFinished();

public slots:
    void onLaunchRequested(const model::GameFile*);
    void onTeardownComplete();

private slots:
    void onProcessStarted();
    void onProcessError(QProcess::ProcessError);
    void onProcessFinished(int, QProcess::ExitStatus);
#ifdef Q_OS_LINUX
    void onHeroicOutputReady();
    void onHeroicFatalGraceTimeout();
#endif

private:
    QProcess* m_process;
    bool m_waiting_after_teardown;
#ifdef Q_OS_LINUX
    helpers::HeroicLaunchInfo m_heroic_launch;
    QString m_heroic_stdout_buf;
    QString m_heroic_fatal_error;
    bool m_heroic_abort_triggered = false;
    bool m_launch_preparing = false;
    std::vector<qint64> m_launch_baseline_pids;
    bool m_launch_url_subreaper = false;
    int m_launch_url_subreaper_prev = 0;

    void drainHeroicOutput(bool flush_remaining = false);
    void abortStuckHeroicProcess();
#endif

    void runProcess(const QString&, const QStringList&, const QString&, const QString& game_path);

    void beforeRun(const QString&);
    void afterRun();
};
