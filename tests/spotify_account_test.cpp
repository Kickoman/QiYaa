#include "app/spotify_account.h"
#include "spotify/client/credentials_file.h"
#include "spotify/client/identity.h"
#include "spotify/client/session.h"
#include "spotify/client/web.h"
#include "support/fake_access_point.h"
#include "support/mock_http_server.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <optional>
#include <string>

namespace {

using State = App::Account::State;

const QString kDeviceId = QString(40, u'd');

SpotifyClient::Endpoints EndpointsOf(const Tests::MockHttpServer& server) {
    SpotifyClient::Endpoints endpoints;
    endpoints.apresolve = server.baseUrl();
    endpoints.accounts = server.baseUrl();
    endpoints.clientToken = server.baseUrl();
    endpoints.login5 = server.baseUrl();
    endpoints.spclientScheme = QStringLiteral("http");
    return endpoints;
}

struct Stack {
    Tests::MockHttpServer http;
    Tests::FakeAccessPointServer accessPoint;
    QNetworkAccessManager network;
    SpotifyClient::Session
        session{&network, EndpointsOf(http), SpotifyClient::Identity(QStringLiteral("0.8.0"), kDeviceId)};
    SpotifyClient::Web web{&network, EndpointsOf(http), &session, kDeviceId, QStringLiteral("0.8.0")};
    QTemporaryDir directory;
    QString file = directory.filePath(QStringLiteral("spotify-credentials"));
    App::SpotifyAccount account{App::SpotifyAccount::Parts{&session, &web, &network, nullptr, EndpointsOf(http)}, file};
    App::Account& base = account;
    QStringList texts;

    Stack() {
        session.setServerKey(Tests::FakeAccessPointKey());
        session.setReconnectDelaysMs({50});
        http.json(
            "GET",
            QStringLiteral("/"),
            QJsonDocument(QJsonObject{{QStringLiteral("accesspoint"), QJsonArray{accessPoint.address()}}}).toJson()
        );
        QObject::connect(&account, &App::SpotifyAccount::statusText, [this](const QString& text) { texts << text; });
    }

    void save(const SpotifyProtocol::TBytes& data) {
        SpotifyClient::SaveCredentials(
            file,
            SpotifyProtocol::Credentials{
                .username = "owner",
                .type = SpotifyProtocol::AuthenticationType::StoredCredentials,
                .data = data,
            }
        );
    }
};

}  // namespace

class TestSpotifyAccount : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void nothingHappensWithoutSavedCredentials() {
        Stack stack;
        QVERIFY(!stack.base.restore());
        QCOMPARE(stack.base.state(), State::SignedOut);
        QTest::qWait(100);
        QCOMPARE(stack.accessPoint.connectionCount(), 0);
        QVERIFY(stack.texts.isEmpty());
    }

    void savedCredentialsLogInAndAreKeptUpToDate() {  // SPOT-04, SPOT-03
        Stack stack;
        stack.save({1, 2, 3});
        stack.accessPoint.welcomeBlob = {5, 6};
        QSignalSpy ways(&stack.account, &App::SpotifyAccount::loggedInWith);
        QVERIFY(stack.account.hasSavedLogin());
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        QVERIFY(stack.base.restore());
        QCOMPARE(stack.base.state(), State::SigningIn);
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(states.size(), 2);
        QCOMPARE(states.at(0).at(0).value<State>(), State::SigningIn);
        QCOMPARE(states.at(1).at(0).value<State>(), State::SignedIn);
        QCOMPARE(stack.base.displayName(), QStringLiteral("owner"));
        QVERIFY(ways.isEmpty());
        QTRY_COMPARE(stack.texts.value(0), QStringLiteral("Logged in to Spotify as owner"));
        QCOMPARE(SpotifyClient::LoadCredentials(stack.file)->data, (SpotifyProtocol::TBytes{5, 6}));
    }

    void aTokenLoginSavesTheReusableCredentialsNotTheToken_data() {
        QTest::addColumn<bool>("replaceRestore");
        QTest::newRow("signed out") << false;
        QTest::newRow("replace restore") << true;
    }

    void aTokenLoginSavesTheReusableCredentialsNotTheToken() {  // SPOT-03
        QFETCH(bool, replaceRestore);
        Stack stack;
        stack.accessPoint.welcomeBlob = {7, 7};
        QSignalSpy ways(&stack.account, &App::SpotifyAccount::loggedInWith);
        QVERIFY(!stack.account.hasSavedLogin());
        if (replaceRestore) {
            stack.save({1, 2, 3});
            QVERIFY(stack.base.restore());
            QCOMPARE(stack.base.state(), State::SigningIn);
        }
        stack.account.loginWithToken(QStringLiteral("BQ-token"), App::SpotifyAccount::Way::Browser);
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(ways.size(), 1);
        QCOMPARE(ways.first().at(0).value<App::SpotifyAccount::Way>(), App::SpotifyAccount::Way::Browser);
        const std::optional<SpotifyProtocol::Credentials> saved = SpotifyClient::LoadCredentials(stack.file);
        QVERIFY(saved);
        QCOMPARE(saved->data, (SpotifyProtocol::TBytes{7, 7}));
        QFile file(stack.file);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("BQ-token"));
    }

    void expiredCredentialsAreForgotten() {  // SPOT-04
        Stack stack;
        stack.save({1, 2, 3});
        stack.accessPoint.loginRefusal = static_cast<int>(SpotifyProtocol::LoginError::BadCredentials);
        QSignalSpy refusals(&stack.account, &App::SpotifyAccount::refused);
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        QSignalSpy loggedOut(&stack.base, &App::Account::loggedOut);
        QVERIFY(stack.base.restore());
        QTRY_COMPARE(stack.texts.value(0), QStringLiteral("The Spotify login has expired: log in again"));
        QCOMPARE(refusals.size(), 1);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(states.size(), 2);
        QCOMPARE(states.at(0).at(0).value<State>(), State::SigningIn);
        QCOMPARE(states.at(1).at(0).value<State>(), State::SignedOut);
        QCOMPARE(stack.base.state(), State::SignedOut);
        QVERIFY(stack.base.displayName().isEmpty());
        QVERIFY(loggedOut.isEmpty());
        QCOMPARE(refusals.first().at(0).value<App::SpotifyAccount::Refusal>(), App::SpotifyAccount::Refusal::Expired);
        QVERIFY(!QFile::exists(stack.file));
    }

    void anAccountWithoutPremiumIsToldSo() {  // SPOT-05
        Stack stack;
        stack.accessPoint.loginRefusal = static_cast<int>(SpotifyProtocol::LoginError::PremiumAccountRequired);
        QSignalSpy refusals(&stack.account, &App::SpotifyAccount::refused);
        QSignalSpy ways(&stack.account, &App::SpotifyAccount::loggedInWith);
        stack.account.loginWithToken(QStringLiteral("BQ-token"));
        QTRY_VERIFY(stack.texts.contains(QStringLiteral("Spotify Premium is needed to play")));
        QCOMPARE(refusals.size(), 1);
        QCOMPARE(
            refusals.first().at(0).value<App::SpotifyAccount::Refusal>(), App::SpotifyAccount::Refusal::PremiumRequired
        );
        QVERIFY(ways.isEmpty());
        QVERIFY(!QFile::exists(stack.file));
    }

    void logoutForgetsTheCredentials() {  // SPOT-06
        Stack stack;
        stack.save({1, 2, 3});
        QVERIFY(stack.base.restore());
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QStringList events;
        connect(&stack.base, &App::Account::loggingOut, this, [&] {
            events << "loggingOut";
            QCOMPARE(stack.base.state(), State::SignedIn);
            QCOMPARE(stack.base.displayName(), QStringLiteral("owner"));
            QVERIFY(stack.session.loggedIn());
            QVERIFY(stack.account.hasSavedLogin());
        });
        connect(&stack.base, &App::Account::stateChanged, this, [&](State state) {
            QCOMPARE(state, State::SignedOut);
            events << "stateChanged";
        });
        connect(&stack.base, &App::Account::loggedOut, this, [&] {
            events << "loggedOut";
            QCOMPARE(stack.base.state(), State::SignedOut);
            QVERIFY(stack.base.displayName().isEmpty());
            QVERIFY(!stack.session.loggedIn());
            QVERIFY(!stack.account.hasSavedLogin());
            QVERIFY(!QFile::exists(stack.file));
        });
        stack.base.logout();
        QCOMPARE(events, (QStringList{"loggingOut", "stateChanged", "loggedOut"}));
        QCOMPARE(stack.texts.last(), QStringLiteral("You have logged out of Spotify"));
    }

    void logoutFromConnectingStatusStopsTheSession() {
        Stack stack;
        connect(&stack.base, &App::Account::statusText, this, [&](const QString& text) {
            if (text == QStringLiteral("Connecting to Spotify…")) {
                stack.base.logout();
            }
        });
        stack.account.loginWithToken(QStringLiteral("cancelled-token"));
        QCOMPARE(stack.base.state(), State::SignedOut);
        QTest::qWait(100);
        QVERIFY(stack.http.requests().isEmpty());
        QVERIFY(!stack.session.loggedIn());
        QVERIFY(!stack.account.hasSavedLogin());
    }

    void aNewLoginFromConnectingStatusReplacesTheOriginalSession() {
        Stack stack;
        bool replacing = false;
        using Way = App::SpotifyAccount::Way;
        QSignalSpy ways(&stack.account, &App::SpotifyAccount::loggedInWith);
        connect(&stack.base, &App::Account::statusText, this, [&](const QString& text) {
            if (!replacing && text == QStringLiteral("Connecting to Spotify…")) {
                replacing = true;
                stack.account.loginWithToken(QStringLiteral("second-token"), Way::Browser);
            }
        });
        stack.account.loginWithToken(QStringLiteral("first-token"));
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(stack.http.requests().size(), 1);
        QCOMPARE(ways.size(), 1);
        QCOMPARE(ways.first().at(0).value<Way>(), Way::Browser);
        for (const auto& packet : stack.accessPoint.packets) {
            if (packet.command == 0xab) {
                const auto credentials = Tests::FieldOf(packet.payload, 10);
                const auto token = Tests::FieldOf(credentials, 30);
                QCOMPARE(Tests::TextOf(token), std::string("second-token"));
                return;
            }
        }
        QFAIL("the fake access point did not receive a login");
    }

    void aDroppedConnectionKeepsTheSignedInAccount() {  // SPOT-18
        Stack stack;
        QSignalSpy ways(&stack.account, &App::SpotifyAccount::loggedInWith);
        stack.account.loginWithToken(QStringLiteral("BQ-token"));
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(ways.size(), 1);
        const QString name = stack.base.displayName();
        QVERIFY(!name.isEmpty());
        const QStringList texts = stack.texts;
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        QSignalSpy loggingOut(&stack.base, &App::Account::loggingOut);
        QSignalSpy loggedOut(&stack.base, &App::Account::loggedOut);
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        QSignalSpy transport(&stack.session, &SpotifyClient::Session::loggedInChanged);
        connect(&stack.session, &SpotifyClient::Session::loggedInChanged, this, [&](bool connected) {
            if (!connected) {
                QCOMPARE(stack.base.state(), State::SignedIn);
                QCOMPARE(stack.base.displayName(), name);
            }
        });
        stack.accessPoint.welcomeBlob = {8, 9};
        stack.accessPoint.dropConnections();
        QTRY_COMPARE(transport.size(), 2);
        QCOMPARE(transport.at(0).at(0).toBool(), false);
        QCOMPARE(transport.at(1).at(0).toBool(), true);
        QCOMPARE(stack.base.state(), State::SignedIn);
        QCOMPARE(stack.base.displayName(), name);
        QCOMPARE(stack.texts, texts);
        QCOMPARE(ways.size(), 1);
        QVERIFY(states.isEmpty());
        QVERIFY(loggingOut.isEmpty());
        QVERIFY(loggedOut.isEmpty());
        QVERIFY(failed.isEmpty());
        QCOMPARE(SpotifyClient::LoadCredentials(stack.file)->data, (SpotifyProtocol::TBytes{8, 9}));
    }

    void aTerminalRefusalAfterAConnectionDropSignsOut() {  // SPOT-04, SPOT-18
        Stack stack;
        stack.account.loginWithToken(QStringLiteral("BQ-token"));
        QTRY_COMPARE(stack.base.state(), State::SignedIn);
        QSignalSpy states(&stack.base, &App::Account::stateChanged);
        QSignalSpy loggingOut(&stack.base, &App::Account::loggingOut);
        QSignalSpy loggedOut(&stack.base, &App::Account::loggedOut);
        QSignalSpy failed(&stack.base, &App::Account::loginFailed);
        stack.accessPoint.loginRefusal = static_cast<int>(SpotifyProtocol::LoginError::BadCredentials);
        stack.accessPoint.dropConnections();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(states.size(), 1);
        QCOMPARE(states.first().at(0).value<State>(), State::SignedOut);
        QCOMPARE(stack.base.state(), State::SignedOut);
        QVERIFY(stack.base.displayName().isEmpty());
        QVERIFY(!stack.session.loggedIn());
        QVERIFY(!stack.account.hasSavedLogin());
        QVERIFY(loggingOut.isEmpty());
        QVERIFY(loggedOut.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSpotifyAccount)
#include "spotify_account_test.moc"
