// Pegasus Frontend
// Copyright (C) 2017  Mátyás Mustoha
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#include "FrontendLayer.h"

#include "Paths.h"
#include "imggen/BlurhashProvider.h"
#include "utils/DiskCachedNAM.h"

#ifdef Q_OS_ANDROID
#include "platform/AndroidAppIconProvider.h"
#endif

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlNetworkAccessManagerFactory>
#include <QTimer>
#include <QWindow>


namespace {

class DiskCachedNAMFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager* create(QObject* parent) override;
};

QNetworkAccessManager* DiskCachedNAMFactory::create(QObject* parent)
{
    return utils::create_disc_cached_nam(parent);
}

} // namespace


FrontendLayer::FrontendLayer(QObject* const api_public, QObject* const api_private, QObject* parent)
    : QObject(parent)
    , m_api_public(api_public)
    , m_api_private(api_private)
    , m_engine(nullptr)
    , m_focus_timer(new QTimer(this))
    , m_nam_factory(new DiskCachedNAMFactory)
{
    // Note: the pointer to the Api is non-owning and constant during the runtime
    m_focus_timer->setSingleShot(true);
    connect(m_focus_timer, &QTimer::timeout, this, &FrontendLayer::bringToFront);
}

FrontendLayer::~FrontendLayer()
{
    m_focus_timer->stop();
    // Ensure all QML engines (including one awaiting DeferredDelete) are
    // destroyed before m_nam_factory.
    if (m_tearing_down_engine) {
        QQmlApplicationEngine* const engine = m_tearing_down_engine;
        m_tearing_down_engine = nullptr;
        m_tearing_down = false;
        m_pending_rebuild = false;
        engine->disconnect(this);
        delete engine;
    }
    if (m_engine) {
        delete m_engine;
        m_engine = nullptr;
    }
}

void FrontendLayer::rebuild(bool restore_focus)
{
    if (m_tearing_down) {
        m_pending_rebuild = true;
        m_pending_restore_focus = restore_focus;
        return;
    }
    if (m_engine) {
        if (restore_focus) {
            bringToFront();
            m_focus_timer->start(100);
        }
        return;
    }
    m_focus_timer->stop();

    m_engine = new QQmlApplicationEngine(this);
    m_engine->addImportPath(QStringLiteral("lib/qml"));
    m_engine->addImportPath(QStringLiteral("qml"));
    m_engine->setNetworkAccessManagerFactory(m_nam_factory.get());

    m_engine->addImageProvider(QStringLiteral("blurhash"), new BlurhashProvider);
#ifdef Q_OS_ANDROID
    m_engine->addImageProvider(QStringLiteral("androidicons"), new AndroidAppIconProvider);
#endif

    m_engine->rootContext()->setContextProperty(QStringLiteral("api"), m_api_public);
    m_engine->rootContext()->setContextProperty(QStringLiteral("Api"), m_api_public);
    m_engine->rootContext()->setContextProperty(QStringLiteral("Internal"), m_api_private);
    m_engine->load(QUrl(QStringLiteral("qrc:/frontend/main.qml")));

    if (restore_focus) {
        bringToFront();
        m_focus_timer->start(100);
    }

    emit rebuildComplete();
}

void FrontendLayer::teardown()
{
    if (!m_engine)
        return;
    m_focus_timer->stop();
    m_tearing_down = true;
    m_pending_rebuild = false;
    m_pending_restore_focus = false;

    QQmlApplicationEngine* const old_engine = m_engine;
    m_engine = nullptr;
    m_tearing_down_engine = old_engine;

    connect(old_engine, &QQmlApplicationEngine::destroyed, this, [this, old_engine]() {
        if (m_tearing_down_engine == old_engine)
            m_tearing_down_engine = nullptr;
        m_tearing_down = false;
        if (m_pending_rebuild) {
            const bool restore = m_pending_restore_focus;
            m_pending_rebuild = false;
            m_pending_restore_focus = false;
            rebuild(restore);
            return;
        }
        emit teardownComplete();
    });

    old_engine->deleteLater();
}

void FrontendLayer::bringToFront()
{
    if (!m_engine)
        return;

    const auto root_objects = m_engine->rootObjects();
    if (root_objects.isEmpty())
        return;

    auto* const window = qobject_cast<QWindow*>(root_objects.first());
    if (!window)
        return;

    const Qt::WindowStates states = window->windowStates();
    if (states & Qt::WindowMinimized)
        window->setWindowStates(states & ~Qt::WindowMinimized);

    if (!window->isVisible())
        window->show();
    window->raise();
    window->requestActivate();
}

void FrontendLayer::clearCache()
{
    if (!m_engine)
        return;
    m_engine->clearComponentCache();
}
