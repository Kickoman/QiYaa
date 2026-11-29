#pragma once

#include "app/account.h"
#include "spotify/client/endpoints.h"

#include <cstdint>
#include <optional>
#include <vector>

class QNetworkAccessManager;
class QWidget;

namespace SpotifyClient {
class Session;
class Web;
}  // namespace SpotifyClient

namespace App {

class SpotifyAccount : public Account {
    Q_OBJECT
public:
    struct Parts {
        SpotifyClient::Session* session = nullptr;
        SpotifyClient::Web* web = nullptr;
        QNetworkAccessManager* network = nullptr;
        QWidget* dialogParent = nullptr;
        SpotifyClient::Endpoints endpoints;
    };

    enum class Way { Code, Browser };
    enum class Refusal { Expired, PremiumRequired, Other };

    SpotifyAccount(const Parts& parts, QString credentialsFile, QObject* parent = nullptr);

    bool restore() override;
    void login() override;
    void loginWithToken(const QString& accessToken, Way way = Way::Code);
    bool hasSavedLogin() const;

Q_SIGNALS:
    void loggedInWith(App::SpotifyAccount::Way way);
    void refused(App::SpotifyAccount::Refusal refusal);

private:
    void clearSession() override;
    void resetSession();
    void onLoggedInChanged(bool loggedIn);
    void onRefused(int code, const QString& description);

    Parts parts;
    QString file;
    std::vector<std::uint8_t> savedData;
    std::optional<Way> pendingWay;
    std::optional<Attempt> sessionAttempt;
};

}  // namespace App
