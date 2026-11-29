#include "app/account.h"
#include "support/mock_http_server.h"
#include "yandex/api_client.h"
#include "yandex/library.h"

#include <QFile>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

class TestAccount : public QObject {
    Q_OBJECT
private:
    struct Stack {
        Tests::MockHttpServer server;
        Tests::LocalNetworkAccessManager network;
        Yandex::ApiClient api{&network};
        Yandex::Library library{&api};
        QTemporaryDir directory;
        QTemporaryDir yaampDirectory;
        App::Account account{
            App::Account::Parts{&api, &library, &network, nullptr},
            App::Account::TokenFiles{
                directory.filePath(QStringLiteral("token")),
                {yaampDirectory.filePath(QStringLiteral("token.json"))},
                directory.path()
            }
        };
        QStringList texts;

        explicit Stack(const QString& accountStatus = QStringLiteral("account-status/ok")) {
            api.setBaseUrl(server.baseUrl());
            server.fixture("GET", "/account/status", accountStatus);
            QObject::connect(&account, &App::Account::statusText, [this](const QString& text) { texts << text; });
        }

        bool loggedIn() {
            return QTest::qWaitFor([this] { return library.isLoggedIn(); }, 5000);
        }

        QByteArray ownToken() const {
            QFile file(directory.filePath(QStringLiteral("token")));
            return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
        }
    };

private Q_SLOTS:
    void initTestCase() { qunsetenv("QIYAA_TOKEN"); }

    void aLoginGreetsWithoutSavingTheToken() {
        Stack stack;
        QSignalSpy connected(&stack.account, &App::Account::connected);
        stack.account.applyToken(QStringLiteral("test-token"), false);
        QVERIFY(stack.loggedIn());
        QCOMPARE(connected.size(), 1);
        QCOMPARE(connected.at(0).at(0).toString(), QStringLiteral("Kick"));
        QCOMPARE(stack.texts, (QStringList{"Connecting to Yandex Music…", "Hello, Kick!"}));
        QVERIFY(stack.ownToken().isEmpty());
    }

    void aLoginSavesTheTokenWhenAsked() {
        Stack stack;
        stack.account.applyToken(QStringLiteral("test-token"), true);
        QVERIFY(stack.loggedIn());
        QCOMPARE(stack.ownToken(), QByteArray("test-token"));
    }

    void aFailedLoginSaysWhy() {
        Stack stack(QStringLiteral("account-status/500-empty"));
        QSignalSpy failed(&stack.account, &App::Account::failed);
        stack.account.applyToken(QStringLiteral("test-token"), true);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(stack.texts.size(), 2);
        QVERIFY(stack.texts.at(1).startsWith(QStringLiteral("Login failed: ")));
        QVERIFY(!stack.library.isLoggedIn());
        QVERIFY(stack.ownToken().isEmpty());
    }

    void aTokenOfTheOldYaampIsCopiedToTheOwnFile() {
        Stack stack;
        QFile yaamp(stack.yaampDirectory.filePath(QStringLiteral("token.json")));
        QVERIFY(yaamp.open(QIODevice::WriteOnly));
        yaamp.write(R"({"access_token": "yaamp-token"})");
        yaamp.close();
        stack.account.start();
        QVERIFY(stack.loggedIn());
        QCOMPARE(stack.ownToken(), QByteArray("yaamp-token"));
    }

    void loggingOutSignalsBeforeClearingTheSessionAndToken() {
        Stack stack;
        stack.account.applyToken(QStringLiteral("test-token"), true);
        QVERIFY(stack.loggedIn());
        bool notified = false;
        QObject::connect(&stack.account, &App::Account::loggingOut, [&] {
            notified = true;
            QVERIFY(stack.library.isLoggedIn());
            QCOMPARE(stack.api.token(), QStringLiteral("test-token"));
            QCOMPARE(stack.ownToken(), QByteArray("test-token"));
        });
        stack.account.logout();
        QVERIFY(notified);
        QVERIFY(!stack.library.isLoggedIn());
        QVERIFY(stack.api.token().isEmpty());
        QVERIFY(stack.ownToken().isEmpty());
        QCOMPARE(stack.texts.last(), QStringLiteral("You have logged out"));
    }
};

QTEST_GUILESS_MAIN(TestAccount)
#include "account_test.moc"
