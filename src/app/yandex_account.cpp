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
    const auto attempt = beginAuthentication();
    if (!attempt) {
        return false;
    }
    const QPointer<YandexAccount> self(this);
    const auto isCurrent = [self, attempt = *attempt] { return self && self->isCurrentAttempt(attempt); };
    Q_EMIT statusText(tr("Connecting to Yandex Music…"));
    if (!isCurrent()) {
        return false;
    }
    parts.api->setToken(token);
    parts.library->connectAccount(
        [self, attempt = *attempt, token, save, isCurrent](const Yandex::Account& account, const QString& error) {
            if (!isCurrent()) {
                return;
            }
            if (!error.isEmpty()) {
                self->parts.library->logout();
                if (isCurrent()) {
                    Q_EMIT self->statusText(tr("Login failed: %1").arg(error));
                    if (self) {
                        self->failAuthentication(attempt);
                    }
                }
                return;
            }
            if (save) {
                Yandex::SaveToken(self->files.own, token);
            }
            Q_EMIT self->statusText(tr("Hello, %1!").arg(account.displayName));
            if (self) {
                self->completeAuthentication(attempt, account.displayName);
            }
        },
        isCurrent
    );
    return true;
}

}  // namespace App
