#pragma once

#ifdef Q_OS_ANDROID

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

class VpnService
{
public:
    // Подготовка (user-consent). requestCode — любой, например 4242.
    static bool Prepare(int requestCode);

    // Запуск сервиса (foreground)
    static void StartService();

    // Создать TUN и получить fd (>=0) либо -1 при ошибке
    static int Establish(const QString& session,
                         const QString& addr4, int prefix4,
                         const QString& addr6, int prefix6,
                         int mtu,
                         const QStringList& routes,
                         const QStringList& dns);

    // Исключить сокет транспорта из VPN
    static bool ProtectSocket(int fd);

    // Остановить сервис
    static void StopService();
};

#endif // Q_OS_ANDROID
