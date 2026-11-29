#pragma once

#include "app/account.h"

#include <QStringList>

class QNetworkAccessManager;
class QWidget;

namespace Yandex {
class ApiClient;
class Library;
}  // namespace Yandex

namespace App {

class YandexAccount : public Account {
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

    YandexAccount(const Parts& parts, TokenFiles files, QObject* parent = nullptr);

    bool restore() override;
    void login() override;
    bool applyToken(const QString& token, bool save);

private:
    void clearSession() override;

    Parts parts;
    TokenFiles files;
};

}  // namespace App
