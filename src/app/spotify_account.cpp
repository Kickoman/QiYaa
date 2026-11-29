#include "app/spotify_account.h"

#include "spotify/client/credentials_file.h"
#include "spotify/client/session.h"
#include "spotify/client/web.h"
#include "spotify/protocol/access_point.h"
#include "ui/spotify_login_dialog.h"

#include <QDialog>

#include <optional>
#include <utility>

namespace App {

SpotifyAccount::SpotifyAccount(const Parts& accountParts, QString credentialsFile, QObject* parent)
    : Account(parent)
    , parts(accountParts)
    , file(std::move(credentialsFile)) {
    connect(parts.session, &SpotifyClient::Session::loggedInChanged, this, &SpotifyAccount::onLoggedInChanged);
    connect(parts.session, &SpotifyClient::Session::loginRefused, this, &SpotifyAccount::onRefused);
}

bool SpotifyAccount::restore() {
    if (!canRestore()) {
        return false;
    }
    const std::optional<SpotifyProtocol::Credentials> credentials = SpotifyClient::LoadCredentials(file);
    if (!credentials) {
        return false;
    }
    const auto attempt = beginAuthentication();
    if (!attempt) {
        return false;
    }
    savedData = credentials->data;
    sessionAttempt = attempt;
    parts.session->login(*credentials);
    return true;
}

void SpotifyAccount::login() {
    if (!canOpenLoginDialog()) {
        return;
    }
    Ui::SpotifyLoginDialog dialog(parts.network, parts.endpoints, parts.dialogParent);
    if (runLoginDialog(dialog)) {
        loginWithToken(dialog.token(), dialog.way() == Ui::SpotifyLoginDialog::Way::Code ? Way::Code : Way::Browser);
    }
}

void SpotifyAccount::loginWithToken(const QString& accessToken, Way way) {
    const auto attempt = beginAuthentication();
    if (!attempt) {
        return;
    }
    Q_EMIT statusText(tr("Connecting to Spotify…"));
    if (!isCurrentAttempt(*attempt)) {
        return;
    }
    savedData.clear();
    pendingWay = way;
    sessionAttempt = attempt;
    parts.session->login(SpotifyProtocol::Credentials::FromAccessToken(accessToken.toStdString()));
}

void SpotifyAccount::clearSession() {
    resetSession();
    SpotifyClient::ForgetCredentials(file);
    Q_EMIT statusText(tr("You have logged out of Spotify"));
}

void SpotifyAccount::resetSession() {
    sessionAttempt.reset();
    savedData.clear();
    pendingWay.reset();
    parts.session->logout();
    parts.web->forgetTokens();
}

bool SpotifyAccount::hasSavedLogin() const {
    return SpotifyClient::LoadCredentials(file).has_value();
}

void SpotifyAccount::onLoggedInChanged(bool loggedIn) {
    const auto attempt = sessionAttempt;
    if (!loggedIn || !attempt || !isCurrentAttempt(*attempt)) {
        return;
    }
    const SpotifyProtocol::Credentials& credentials = parts.session->credentials();
    if (credentials.data != savedData) {
        SpotifyClient::SaveCredentials(file, credentials);
        savedData = credentials.data;
    }
    if (state() == State::SignedIn) {
        return;
    }
    const QString username = parts.session->username();
    const std::optional<Way> way = std::exchange(pendingWay, std::nullopt);
    Q_EMIT statusText(tr("Logged in to Spotify as %1").arg(username));
    if (completeAuthentication(*attempt, username) && way) {
        Q_EMIT loggedInWith(*way);
    }
}

void SpotifyAccount::onRefused(int code, const QString& description) {
    const auto attempt = sessionAttempt;
    if (!attempt || !isCurrentAttempt(*attempt)) {
        return;
    }
    Refusal refusal = Refusal::Other;
    QString text;
    switch (static_cast<SpotifyProtocol::LoginError>(code)) {
        case SpotifyProtocol::LoginError::BadCredentials:
            SpotifyClient::ForgetCredentials(file);
            text = tr("The Spotify login has expired: log in again");
            refusal = Refusal::Expired;
            break;
        case SpotifyProtocol::LoginError::PremiumAccountRequired:
            text = tr("Spotify Premium is needed to play");
            refusal = Refusal::PremiumRequired;
            break;
        default:
            text = tr("Spotify refused the login: %1").arg(description.isEmpty() ? QString::number(code) : description);
            break;
    }
    resetSession();
    if (isCurrentAttempt(*attempt)) {
        Q_EMIT statusText(text);
        failAuthentication(*attempt);
    }
    Q_EMIT refused(refusal);
}

}  // namespace App
