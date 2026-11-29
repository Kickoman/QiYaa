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
    if (!accepted && !activeAttempt && state() == State::SigningIn) {
        setState(State::SignedOut);
    }
    return accepted;
}

std::optional<Account::Attempt> Account::beginAuthentication() {
    if (clearing || state() == State::SignedIn) {
        return std::nullopt;
    }
    const Attempt attempt = ++lastAttempt;
    activeAttempt = attempt;
    setState(State::SigningIn);
    return isCurrentAttempt(attempt) ? activeAttempt : std::nullopt;
}

bool Account::isCurrentAttempt(Attempt attempt) const {
    return activeAttempt == attempt;
}

bool Account::completeAuthentication(Attempt attempt, const QString& displayName) {
    if (!isCurrentAttempt(attempt)) {
        return false;
    }
    name = displayName;
    setState(State::SignedIn);
    if (isCurrentAttempt(attempt) && loginDialog) {
        loginDialog->reject();
    }
    return isCurrentAttempt(attempt);
}

void Account::failAuthentication(Attempt attempt) {
    if (!isCurrentAttempt(attempt)) {
        return;
    }
    activeAttempt.reset();
    name.clear();
    if (!loginDialog) {
        setState(State::SignedOut);
    }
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
    activeAttempt.reset();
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
