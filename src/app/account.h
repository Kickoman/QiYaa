#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QNetworkAccessManager;
class QWidget;

namespace Yandex {
class ApiClient;
class Library;
}  // namespace Yandex

namespace App {

class Account : public QObject {
    Q_OBJECT
public:
    struct TokenFiles {
        QString own;
        QStringList imported;
        QString ownDirectory;
    };

    struct Parts {
        Yandex::ApiClient* api = nullptr;
        Yandex::Library* library = nullptr;
        QNetworkAccessManager* network = nullptr;
        QWidget* dialogParent = nullptr;
    };

    Account(const Parts& parts, TokenFiles files, QObject* parent = nullptr);

    void start();
    void login();
    void logout();
    void applyToken(const QString& token, bool save);

Q_SIGNALS:
    void statusText(const QString& text);
    void connected(const QString& displayName);
    void failed();
    void loggingOut();

private:
    Parts parts;
    TokenFiles files;
};

}  // namespace App
