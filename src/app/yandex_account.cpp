#include "app/yandex_account.h"

#include "ui/login_dialog.h"
#include "yandex/api_client.h"
#include "yandex/library.h"
#include "yandex/token.h"

#include <QDialog>
#include <QLatin1String>
#include <QPointer>

#include <utility>

namespace App {

YandexAccount::YandexAccount(const Parts& accountParts, TokenFiles tokenFiles, QObject* parent)
    : Account(parent)
    , parts(accountParts)
    , files(std::move(tokenFiles)) { }

bool YandexAccount::restore() {
    if (!canRestore()) {
        return false;
    }
    const Yandex::TokenSource token = Yandex::FindToken(files.own, files.imported);
    if (token.token.isEmpty()) {
        return false;
    }
    qInfo("Using Yandex token from %s", qPrintable(token.origin));
    const bool imported =
        !token.origin.startsWith(files.ownDirectory) && !token.origin.startsWith(QLatin1String("environment"));
    return applyToken(token.token, imported);
}

void YandexAccount::login() {
    if (!canOpenLoginDialog()) {
        return;
    }
    Ui::LoginDialog dialog(parts.network, parts.dialogParent);
    if (runLoginDialog(dialog)) {
        applyToken(dialog.token(), true);
    }
}

void YandexAccount::clearSession() {
    parts.library->logout();
    Yandex::ForgetToken(files.own);
    Q_EMIT statusText(tr("You have logged out"));
}

bool YandexAccount::applyToken(const QString& token, bool save) {
    if (!beginAuthentication()) {
        return false;
    }
    parts.api->setToken(token);
    Q_EMIT statusText(tr("Connecting to Yandex Music…"));
    const QPointer<YandexAccount> self(this);
    parts.library->connectAccount([self, token, save](const Yandex::Account& account, const QString& error) {
        if (!self) {
            return;
        }
        if (!error.isEmpty()) {
            self->parts.library->logout();
            Q_EMIT self->statusText(tr("Login failed: %1").arg(error));
            self->failAuthentication();
            return;
        }
        if (save) {
            Yandex::SaveToken(self->files.own, token);
        }
        Q_EMIT self->statusText(tr("Hello, %1!").arg(account.displayName));
        self->completeAuthentication(account.displayName);
    });
    return true;
}

}  // namespace App
