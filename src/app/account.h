#pragma once

#include <QObject>
#include <QString>

class QDialog;

namespace App {

class Account : public QObject {
    Q_OBJECT
public:
    enum class State { SignedOut, SigningIn, SignedIn };
    Q_ENUM(State)

    virtual bool restore() = 0;
    virtual void login() = 0;
    void logout();

    State state() const { return currentState; }
    QString displayName() const { return name; }

Q_SIGNALS:
    void stateChanged(State state);
    void loggingOut();
    void loggedOut();
    void loginFailed();
    void statusText(const QString& text);

protected:
    explicit Account(QObject* parent);

    bool canRestore() const;
    bool canOpenLoginDialog() const;
    bool runLoginDialog(QDialog& dialog);
    bool beginAuthentication();
    void completeAuthentication(const QString& displayName);
    void failAuthentication();
    virtual void clearSession() = 0;

private:
    void setState(State state);

    State currentState = State::SignedOut;
    QString name;
    QDialog* loginDialog = nullptr;
    bool authenticating = false;
    bool clearing = false;
};

}  // namespace App
