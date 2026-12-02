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

#include "providers/ProviderUtils.h"
#include "utils/CommandTokenizer.h"
#include "utils/PathTools.h"
#include "utils/StringHelpers.h"


class test_Utils : public QObject
{
    Q_OBJECT

private slots:
    void tokenize_command();
    void tokenize_command_data();

    void escape_command();
    void escape_command_data();

    void html_to_plain_text();

    void trimmed_str();
    void trimmed_str_data();
    void trimmed_nullptr();

    void abspath();
    void abspath_data();
};

void test_Utils::tokenize_command()
{
    QFETCH(QString, str);
    QFETCH(QStringList, expected);

    QCOMPARE(utils::tokenize_command(str), expected);
}

void test_Utils::tokenize_command_data()
{
    QTest::addColumn<QString>("str");
    QTest::addColumn<QStringList>("expected");

    QTest::newRow("null") << QString() << QStringList();
    QTest::newRow("empty") << QString("  \t  ") << QStringList();
    QTest::newRow("simple") << QString("test a b c") << QStringList({"test","a","b","c"});
    QTest::newRow("quoted 1") << QString("'test cmd' a 'b c' d") << QStringList({"test cmd","a","b c","d"});
    QTest::newRow("quoted 2") << QString("\"test cmd\" a \"b c\" d") << QStringList({"test cmd","a","b c","d"});
    QTest::newRow("quoted 3") << QString("\"test cmd\"\"a b\"'c'") << QStringList({"test cmd","a b", "c"});
    QTest::newRow("missing quote pair 1") << QString("test 'cmd") << QStringList({"test", "cmd"});
    QTest::newRow("missing quote pair 2") << QString("test \"cmd") << QStringList({"test", "cmd"});
    QTest::newRow("missing quote pair with spaces") << QString("test 'cmd arg") << QStringList({"test", "cmd arg"});
    QTest::newRow("in-string quotes") << QString("test'cmd\" a'b  c' d") << QStringList({"test'cmd\"","a'b","c'","d"});
    QTest::newRow("whitespaces") << QString("  ' test cmd\t'  a\t \"b  c \"  d ") << QStringList({"test cmd","a","b  c","d"});
    QTest::newRow("issue962") << QString("cmd \"param='something with spaces'\"") << QStringList({"cmd", "param='something with spaces'"});
}

void test_Utils::escape_command()
{
    QFETCH(QString, str);
    QFETCH(QString, expected);

    QCOMPARE(utils::escape_command(str), expected);
}

void test_Utils::escape_command_data()
{
    QTest::addColumn<QString>("str");
    QTest::addColumn<QString>("expected");

    QTest::newRow("null") << QString() << QString();
    QTest::newRow("simple") << "testcmd" << "testcmd";
    QTest::newRow("spaces") << "test a b" << "'test a b'";
    QTest::newRow("tab") << "test\ta" << "'test\ta'";
    QTest::newRow("single quote") << "test's cmd" << "\"test's cmd\"";
    QTest::newRow("double quote") << "test \"my\" cmd" << "'test \"my\" cmd'";
    QTest::newRow("mixed") << "test's \"my\" cmd" << "test's \"my\" cmd"; // no change
}

void test_Utils::html_to_plain_text()
{
    QCOMPARE(providers::html_to_plain_text(QString()), QString());
    QCOMPARE(
        providers::html_to_plain_text(QStringLiteral("<p>Hello <strong>World</strong>!</p><br/>Line 2 &amp; &quot;Quotes&quot; &#39;ok&#39;")),
        QStringLiteral("Hello World!\n\nLine 2 & \"Quotes\" 'ok'"));
    QCOMPARE(
        providers::html_to_plain_text(QStringLiteral("<ul><li>One</li><li>Two&nbsp;&mdash;&nbsp;&#x2026;</li></ul>")),
        QStringLiteral("- One\n- Two \u2014 \u2026"));
}

void test_Utils::trimmed_str()
{
    QFETCH(QString, str);
    QFETCH(QString, expected);

    QCOMPARE(QString::fromStdString(utils::trimmed(str.toLocal8Bit().data())), expected);
}

void test_Utils::trimmed_str_data()
{
    QTest::addColumn<QString>("str");
    QTest::addColumn<QString>("expected");

    QTest::newRow("null") << QString() << QString();
    QTest::newRow("empty") << "    " << QString();
    QTest::newRow("left") << "   test" << "test";
    QTest::newRow("right") << "test   " << "test";
    QTest::newRow("both") << "   test   " << "test";
    QTest::newRow("none") << "test" << "test";
    QTest::newRow("non-ascii") << QString::fromUtf8("  \xC3\xA9t\xC3\xA9  ") << QString::fromUtf8("\xC3\xA9t\xC3\xA9");
}

void test_Utils::trimmed_nullptr()
{
    QCOMPARE(utils::trimmed(nullptr), std::string());
}

void test_Utils::abspath_data()
{
#ifdef Q_OS_WINDOWS
    const QString root = "C:/";
#else
    const QString root = "/";
#endif

    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("expected_dir");
    QTest::addColumn<QString>("expected_path");

    QTest::newRow("null path") << QString() << QString() << QString();
    QTest::newRow("empty path") << "" << "" << "";
    QTest::newRow("same") << (root + "some/path/here") << (root + "some/path") << (root + "some/path/here");
    QTest::newRow("dotdot") << (root + "some/../here")<< root << (root + "here");
    QTest::newRow("dot") << (root + "some/./here") << (root + "some") << (root + "some/here");
    QTest::newRow("mixed") << (root + "some/.././here") << root << (root + "here");
}

void test_Utils::abspath()
{
    QFETCH(QString, path);
    QFETCH(QString, expected_dir);
    QFETCH(QString, expected_path);

    QCOMPARE(::clean_abs_dir(QFileInfo(path)), expected_dir);
    QCOMPARE(::clean_abs_path(QFileInfo(path)), expected_path);
}


QTEST_MAIN(test_Utils)
#include "test_Utils.moc"
