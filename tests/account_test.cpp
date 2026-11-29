#include "app/yandex_account.h"
#include "support/mock_http_server.h"
#include "yandex/api_client.h"
#include "yandex/library.h"

#include <QFile>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using State = App::Account::State;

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
        App::YandexAccount account{
            App::YandexAccount::Parts{&api, &library, &network, nullptr},
            App::YandexAccount::TokenFiles{
                directory.filePath(QStringLiteral("token")),
                {yaampDirectory.filePath(QStringLiteral("token.json"))},
                directory.path()
            }
        };
        App::Account& base = account;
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
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        stack.account.applyToken(QStringLiteral("test-token"), false);
        QVERIFY(stack.loggedIn());
        QCOMPARE(states.size(), 2);
        QCOMPARE(states.at(0).at(0).value<State>(), State::SigningIn);
        QCOMPARE(states.at(1).at(0).value<State>(), State::SignedIn);
        QCOMPARE(stack.base.displayName(), QStringLiteral("Kick"));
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
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        QSignalSpy loggedOut(&stack.base, &App::Account::loggedOut);
        stack.account.applyToken(QStringLiteral("test-token"), true);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(states.size(), 2);
        QCOMPARE(states.at(0).at(0).value<State>(), State::SigningIn);
        QCOMPARE(states.at(1).at(0).value<State>(), State::SignedOut);
        QVERIFY(stack.base.displayName().isEmpty());
        QVERIFY(stack.api.token().isEmpty());
        QVERIFY(loggedOut.isEmpty());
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
        QVERIFY(stack.base.restore());
        QVERIFY(stack.loggedIn());
        QCOMPARE(stack.ownToken(), QByteArray("yaamp-token"));
        stack.base.logout();
        QVERIFY(QFile::exists(stack.directory.filePath(QStringLiteral("token"))));
        QVERIFY(stack.ownToken().isEmpty());
        QVERIFY(QFile::exists(yaamp.fileName()));
        QVERIFY(!stack.base.restore());
        QCOMPARE(stack.base.state(), State::SignedOut);
    }

    void loggingOutSignalsBeforeClearingTheSessionAndToken() {
        Stack stack;
        stack.account.applyToken(QStringLiteral("test-token"), true);
        QVERIFY(stack.loggedIn());
        QStringList events;
        QObject::connect(&stack.base, &App::Account::loggingOut, [&] {
            events << "loggingOut";
            QCOMPARE(stack.base.state(), State::SignedIn);
            QCOMPARE(stack.base.displayName(), QStringLiteral("Kick"));
            QVERIFY(stack.library.isLoggedIn());
            QCOMPARE(stack.api.token(), QStringLiteral("test-token"));
            QCOMPARE(stack.ownToken(), QByteArray("test-token"));
        });
        QObject::connect(&stack.base, &App::Account::stateChanged, [&](State state) {
            QCOMPARE(state, State::SignedOut);
            events << "stateChanged";
        });
        QObject::connect(&stack.base, &App::Account::loggedOut, [&] {
            events << "loggedOut";
            QCOMPARE(stack.base.state(), State::SignedOut);
            QVERIFY(stack.base.displayName().isEmpty());
            QVERIFY(!stack.library.isLoggedIn());
            QVERIFY(stack.ownToken().isEmpty());
        });
        stack.base.logout();
        QCOMPARE(events, (QStringList{"loggingOut", "stateChanged", "loggedOut"}));
        QVERIFY(!stack.library.isLoggedIn());
        QVERIFY(stack.api.token().isEmpty());
        QVERIFY(stack.ownToken().isEmpty());
        QCOMPARE(stack.texts.last(), QStringLiteral("You have logged out"));
    }
    void restoreUsesAnExistingOwnToken() {
        Stack stack;
        QVERIFY(!stack.base.restore());
        QVERIFY(stack.server.requests().isEmpty());
        QFile token(stack.directory.filePath(QStringLiteral("token")));
        QVERIFY(token.open(QIODevice::WriteOnly));
        QCOMPARE(token.write("stored-token"), 12);
        token.close();
        QVERIFY(stack.base.restore());
        QCOMPARE(stack.base.state(), State::SigningIn);
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(stack.ownToken(), QByteArray("stored-token"));
        QCOMPARE(stack.api.token(), QStringLiteral("stored-token"));
    }

    void aFailedRestoreClearsTheSessionAndKeepsTheFile() {
        Stack stack(QStringLiteral("account-status/500-empty"));
        QFile token(stack.directory.filePath(QStringLiteral("token")));
        QVERIFY(token.open(QIODevice::WriteOnly));
        QCOMPARE(token.write("stored-token"), 12);
        token.close();
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        QVERIFY(stack.base.restore());
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(stack.base.state(), State::SignedOut);
        QVERIFY(!stack.library.isLoggedIn());
        QVERIFY(stack.api.token().isEmpty());
        QCOMPARE(stack.ownToken(), QByteArray("stored-token"));
    }

    void logoutFromConnectingStatusStopsTheRequest() {
        Stack stack;
        connect(&stack.base, &App::Account::statusText, this, [&](const QString& text) {
            if (text == QStringLiteral("Connecting to Yandex Music…")) {
                stack.base.logout();
            }
        });
        QVERIFY(!stack.account.applyToken(QStringLiteral("test-token"), true));
        QCOMPARE(stack.base.state(), State::SignedOut);
        QVERIFY(stack.api.token().isEmpty());
        QTest::qWait(100);
        QVERIFY(stack.server.requests().isEmpty());
    }

    void aNewLoginFromConnectingStatusReplacesTheOriginalRequest() {
        Stack stack;
        bool replacing = false;
        connect(&stack.base, &App::Account::statusText, this, [&](const QString& text) {
            if (!replacing && text == QStringLiteral("Connecting to Yandex Music…")) {
                replacing = true;
                QVERIFY(stack.account.applyToken(QStringLiteral("second-token"), true));
            }
        });
        QVERIFY(!stack.account.applyToken(QStringLiteral("first-token"), true));
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(stack.server.requests().size(), 1);
        QCOMPARE(stack.server.requests().first().headers.value("authorization"), QByteArray("OAuth second-token"));
        QCOMPARE(stack.ownToken(), QByteArray("second-token"));
    }

    void anObsoleteLoginCannotWriteTheProfileOrToken_data() {
        QTest::addColumn<bool>("replace");
        QTest::newRow("logout") << false;
        QTest::newRow("replacement") << true;
    }

    void anObsoleteLoginCannotWriteTheProfileOrToken() {
        QFETCH(bool, replace);
        Stack stack;
        std::function<void()> release;
        stack.server.on("GET", "/account/status", [&release](const Tests::MockRequest&) {
            return Tests::MockResponse{
                .body = R"({"result":{"account":{"uid":1,"displayName":"Old"}}})",
                .defer = [&release](std::function<void()> send) { release = std::move(send); }
            };
        });
        QSignalSpy replies(&stack.network, &QNetworkAccessManager::finished);
        QSignalSpy loggingOut(&stack.base, &App::Account::loggingOut);
        QSignalSpy loggedOut(&stack.base, &App::Account::loggedOut);
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        stack.account.applyToken(QStringLiteral("first-token"), true);
        QTRY_VERIFY(release);
        if (replace) {
            stack.server.fixture("GET", "/account/status", "account-status/ok");
            stack.account.applyToken(QStringLiteral("second-token"), true);
            QTRY_COMPARE(stack.base.state(), State::SignedIn);
        } else {
            stack.base.logout();
            QCOMPARE(stack.base.state(), State::SignedOut);
        }
        QSignalSpy profile(&stack.library, &Yandex::Library::accountChanged);
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        release();
        QTRY_COMPARE(replies.size(), replace ? 2 : 1);
        QVERIFY(profile.isEmpty());
        QVERIFY(states.isEmpty());
        QVERIFY(loggingOut.isEmpty());
        QVERIFY(loggedOut.isEmpty());
        QVERIFY(failed.isEmpty());
        QCOMPARE(stack.library.isLoggedIn(), replace);
        QCOMPARE(stack.base.displayName(), replace ? QStringLiteral("Kick") : QString());
        QCOMPARE(stack.api.token(), replace ? QStringLiteral("second-token") : QString());
        QCOMPARE(stack.ownToken(), replace ? QByteArray("second-token") : QByteArray());
    }
};

QTEST_GUILESS_MAIN(TestAccount)
#include "account_test.moc"
