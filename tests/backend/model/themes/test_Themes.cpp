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

#include "AppSettings.h"
#include "Log.h"
#include "Paths.h"
#include "model/internal/settings/Themes.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>


namespace {
void write_minimal_theme(const QString& theme_dir, const QString& display_name)
{
    QVERIFY(QDir().mkpath(theme_dir));

    QFile cfg(theme_dir + QStringLiteral("/theme.cfg"));
    QVERIFY(cfg.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream(&cfg) << "name: " << display_name << "\n"
                      << "author: test\n"
                      << "version: 1.0\n";
    cfg.close();

    QFile qml(theme_dir + QStringLiteral("/theme.qml"));
    QVERIFY(qml.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream(&qml) << "import QtQuick 2.0\nItem {}\n";
    qml.close();
}
} // namespace


class test_Themes : public QObject {
    Q_OBJECT

private:
    int initial_index { -1 };

private slots:
    void initTestCase();

    void indexChange();
    void indexChange_data();
    void remountPath_selectsThemeByFolderName();
    void bundledSettingsKey_selectsThemeByFolderName();
    void userTheme_winsOverBundledSameFolderName();
    void appDataTheme_winsOverInstallShareSameFolderName();
};

void test_Themes::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    Q_INIT_RESOURCE(themes);
    Log::init_qttest();

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));

    model::Themes themes;
    themes.postInit();
    initial_index = themes.currentIndex();

    QVERIFY(initial_index >= 0);
}

void test_Themes::indexChange()
{
    QFETCH(int, testval);

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));
    if (testval != initial_index)
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Invalid theme index .*"));

    model::Themes themes;
    themes.postInit();
    QSignalSpy triggered(&themes, &model::Themes::themeChanged);
    QVERIFY(triggered.isValid());

    const auto before = themes.currentQmlPath();
    themes.setProperty("currentIndex", testval);

    QCOMPARE(themes.property("currentIndex").toInt(), initial_index);
    QCOMPARE(themes.property("currentQmlPath").toString(), before);
    QCOMPARE(triggered.count(), 0);
}

void test_Themes::indexChange_data()
{
    QTest::addColumn<int>("testval");

    QTest::newRow("same") << initial_index;
    QTest::newRow("undefined (-1)") << -1; // there's always at least one theme
    QTest::newRow("out of range (pos)") << 999;
    QTest::newRow("out of range (neg)") << -999;
}

void test_Themes::remountPath_selectsThemeByFolderName()
{
    const QString theme_dir = paths::writableConfigDir() + QStringLiteral("/themes/PersistTheme");
    write_minimal_theme(theme_dir, QStringLiteral("Persist Theme"));

    AppSettings::general.theme =
        QStringLiteral("/tmp/.mount_ChirXXXX/usr/share/chiron/themes/PersistTheme/");

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));

    model::Themes themes;
    themes.postInit();

    QCOMPARE(themes.currentName(), QStringLiteral("Persist Theme"));
    QVERIFY(themes.currentQmlDir().contains(QStringLiteral("PersistTheme")));
}

void test_Themes::bundledSettingsKey_selectsThemeByFolderName()
{
    const QString theme_dir = paths::writableConfigDir() + QStringLiteral("/themes/StableKeyTheme");
    write_minimal_theme(theme_dir, QStringLiteral("Stable Key Theme"));

    AppSettings::general.theme = QStringLiteral("share/chiron/themes/StableKeyTheme/");

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));

    model::Themes themes;
    themes.postInit();

    QCOMPARE(themes.currentName(), QStringLiteral("Stable Key Theme"));
}

void test_Themes::userTheme_winsOverBundledSameFolderName()
{
    // Lower-priority path next to the test binary, then a writable-config override.
    const QString bundled_dir = QCoreApplication::applicationDirPath()
        + QStringLiteral("/themes/DedupeTheme");
    const QString user_dir = paths::writableConfigDir() + QStringLiteral("/themes/DedupeTheme");
    write_minimal_theme(bundled_dir, QStringLiteral("Bundled Dedupe Theme"));
    write_minimal_theme(user_dir, QStringLiteral("User Dedupe Theme"));

    AppSettings::general.theme = QStringLiteral("share/chiron/themes/DedupeTheme/");

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Replacing theme folder `DedupeTheme` .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));

    model::Themes themes;
    themes.postInit();

    QCOMPARE(themes.currentName(), QStringLiteral("User Dedupe Theme"));
    QCOMPARE(QFileInfo(themes.currentQmlDir()).absoluteFilePath(),
             QFileInfo(user_dir + QLatin1Char('/')).absoluteFilePath());
}

void test_Themes::appDataTheme_winsOverInstallShareSameFolderName()
{
    // Install/AppImage-style share (walk-up from the test binary) vs XDG AppData override.
    QDir walk(QCoreApplication::applicationDirPath());
    QString share_root;
    for (int i = 0; i < 6; ++i) {
        const QString candidate = walk.absoluteFilePath(QStringLiteral("share/chiron"));
        if (QFileInfo::exists(candidate + QStringLiteral("/themes")) || i == 5) {
            share_root = candidate;
            break;
        }
        if (!walk.cdUp())
            break;
    }
    QVERIFY(!share_root.isEmpty());

    const QStringList app_data_roots = QStandardPaths::standardLocations(QStandardPaths::AppDataLocation);
    QVERIFY(!app_data_roots.isEmpty());
    QString app_data = app_data_roots.first();
    app_data.replace(QRegularExpression(QStringLiteral("(/chiron){2}$")), QStringLiteral("/chiron"));

    const QString install_theme = share_root + QStringLiteral("/themes/AppDataDedupe");
    const QString appdata_theme = app_data + QStringLiteral("/themes/AppDataDedupe");
    write_minimal_theme(install_theme, QStringLiteral("Install Share Theme"));
    write_minimal_theme(appdata_theme, QStringLiteral("AppData Override Theme"));

    AppSettings::general.theme = QStringLiteral("share/chiron/themes/AppDataDedupe/");

    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Found theme .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Replacing theme folder `AppDataDedupe` .*"));
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("Theme set to .*"));

    model::Themes themes;
    themes.postInit();

    QCOMPARE(themes.currentName(), QStringLiteral("AppData Override Theme"));
}


QTEST_MAIN(test_Themes)
#include "test_Themes.moc"
