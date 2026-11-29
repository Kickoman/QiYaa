#include "app/account.h"

#include <QDialog>
#include <QScopedValueRollback>

namespace App {

Account::Account(QObject* parent)
    : QObject(parent) { }

bool Account::canRestore() const {
    return !clearing && !loginDialog && state() == State::SignedOut;
}

bool Account::canOpenLoginDialog() const {
    return !clearing && !loginDialog && state() != State::SignedIn;
}

bool Account::runLoginDialog(QDialog& dialog) {
    const QScopedValueRollback guard(loginDialog, &dialog);
    setState(State::SigningIn);
    const bool accepted = state() == State::SigningIn && dialog.exec() == QDialog::Accepted;
    if (!accepted && !authenticating && state() == State::SigningIn) {
        setState(State::SignedOut);
    }
    return accepted;
}

bool Account::beginAuthentication() {
    if (clearing || state() == State::SignedIn) {
        return false;
    }
    authenticating = true;
    setState(State::SigningIn);
    return authenticating;
}

void Account::completeAuthentication(const QString& displayName) {
    if (!authenticating) {
        return;
    }
    authenticating = false;
    name = displayName;
    if (loginDialog) {
        loginDialog->reject();
    }
    setState(State::SignedIn);
}

void Account::failAuthentication() {
    authenticating = false;
    name.clear();
    setState(State::SignedOut);
    Q_EMIT loginFailed();
}

void Account::logout() {
    if (clearing || (state() == State::SignedOut && !loginDialog)) {
        return;
    }
    const QScopedValueRollback guard(clearing, true);
    // Only established sessions have catalogs and logout telemetry to update.
    const bool hadSession = state() == State::SignedIn;
    if (hadSession) {
        Q_EMIT loggingOut();
    }
    authenticating = false;
    if (loginDialog) {
        loginDialog->reject();
    }
    clearSession();
    name.clear();
    setState(State::SignedOut);
    if (hadSession) {
        Q_EMIT loggedOut();
    }
}

void Account::setState(State nextState) {
    if (currentState != nextState) {
        currentState = nextState;
        Q_EMIT stateChanged(currentState);
    }
}

}  // namespace App
