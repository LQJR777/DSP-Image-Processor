// ============================================================================
//  main.cpp —— 程序入口：注册 QML 类型与 ImageProvider
// ============================================================================
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "bridge/AppController.h"
#include "bridge/ImageProvider.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Material")); // Material Dark 主题在 QML 中设定

    QQmlApplicationEngine engine;

    // ImageProvider 由引擎接管所有权，QML 端通过 image://processor/... 访问
    engine.addImageProvider(QStringLiteral("processor"), new dsp::ImageProvider());

    dsp::AppController controller;
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);

    const QUrl url(QStringLiteral("qrc:/DSImageProcessor/qml/Main.qml"));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl) QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
