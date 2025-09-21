#include <QtCore/qglobal.h>     // <-- это важно: задаёт Q_OS_ANDROID
#include "VpnService.hpp"

#ifdef Q_OS_ANDROID

#include <QtCore/QJniObject>
#include <QtCore/QJniEnvironment>
#include <QtCore/QDebug>

// Получение текущей Activity из Qt
static QJniObject qtActivity()
{
    return QJniObject::callStaticObjectMethod(
        "org/qtproject/qt/android/QtNative",
        "activity",
        "()Landroid/app/Activity;");
}

static QJniObject qtContext()
{
    return QJniObject::callStaticObjectMethod(
        "org/qtproject/qt/android/QtNative",
        "activity",
        "()Landroid/app/Activity;"); // Context = Activity
}

bool VpnService::Prepare(int requestCode)
{
    QJniObject activity = qtActivity();
    if (!activity.isValid()) return false;

    jboolean ok = QJniObject::callStaticMethod<jboolean>(
        "com/flowforge/vpn/JVpnService",
        "prepare",
        "(Landroid/app/Activity;I)Z",
        activity.object<jobject>(),
        jint(requestCode));

    QJniEnvironment env;
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); return false; }
    return ok == JNI_TRUE;
}

void VpnService::StartService()
{
    QJniObject ctx = qtContext();
    if (!ctx.isValid())
        return;

    QJniObject::callStaticMethod<void>(
        "com/flowforge/vpn/JVpnService",
        "start",
        "(Landroid/content/Context;)V",
        ctx.object<jobject>());
}

int VpnService::Establish(const QString& session,
                          const QString& addr4, int prefix4,
                          const QString& addr6, int prefix6,
                          int mtu,
                          const QStringList& routes,
                          const QStringList& dns)
{
    QJniEnvironment env;

    // jstring параметры
    QJniObject jSession = QJniObject::fromString(session);
    QJniObject jAddr4   = QJniObject::fromString(addr4);
    QJniObject jAddr6   = QJniObject::fromString(addr6);

    // Массивы строк
    jclass strCls = env->FindClass("java/lang/String");

    jobjectArray jRoutes = env->NewObjectArray(routes.size(), strCls, nullptr);
    for (int i = 0; i < routes.size(); ++i)
    {
        QJniObject s = QJniObject::fromString(routes.at(i));
        env->SetObjectArrayElement(jRoutes, i, s.object<jstring>());
    }

    jobjectArray jDns = env->NewObjectArray(dns.size(), strCls, nullptr);
    for (int i = 0; i < dns.size(); ++i)
    {
        QJniObject s = QJniObject::fromString(dns.at(i));
        env->SetObjectArrayElement(jDns, i, s.object<jstring>());
    }

    // Поднять TUN
    jint fd = QJniObject::callStaticMethod<jint>(
        "com/flowforge/vpn/JVpnService",
        "establishTunnel",
        "(Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;II[Ljava/lang/String;[Ljava/lang/String;)I",
        jSession.object<jstring>(),
        jAddr4.object<jstring>(),
        jint(prefix4),
        jAddr6.object<jstring>(),
        jint(prefix6),
        jint(mtu),
        jRoutes,
        jDns);

    return int(fd);
}

bool VpnService::ProtectSocket(int fd)
{
    jboolean ok = QJniObject::callStaticMethod<jboolean>(
        "com/flowforge/vpn/JVpnService",
        "protectSocket",
        "(I)Z",
        jint(fd));

    return ok == JNI_TRUE;
}

void VpnService::StopService()
{
    QJniObject ctx = qtContext();
    if (!ctx.isValid()) {
        qWarning() << "[VPN] No Android context";
        return;
    }

    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(
        "com/flowforge/vpn/JVpnService",
        "stop",
        "(Landroid/content/Context;)V",
        ctx.object<jobject>());

    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}

#endif // Q_OS_ANDROID
