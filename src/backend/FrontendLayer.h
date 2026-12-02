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


#pragma once

#include <QObject>
#include <memory>

class QQmlApplicationEngine;
class QQmlNetworkAccessManagerFactory;
class QTimer;


/// Manages the dynamic reload of the frontend layer
///
/// When we launch a game, the frontend stack may be teared down to save
/// resources, or to let the game draw on platforms that allow only one
/// program on the screen. However, this happens asyncronously (see QObject
/// destructor). When it's done, the relevant signal will be triggered. After
/// the actual execution is finished, the frontend layer can be rebuilt again.
/// If it was kept alive instead, it can simply be brought to the front.
///
/// Some funtions require a pointer to the API object, to connect and make
/// it accessible to the frontend.
class FrontendLayer : public QObject {
    Q_OBJECT

public:
    explicit FrontendLayer(QObject* const api_public, QObject* const api_private, QObject* parent = nullptr);
    ~FrontendLayer() override;

    void rebuild(bool restore_focus = false);
    void teardown();
    void bringToFront();
    bool isLoaded() const { return m_engine; }

    void clearCache();

signals:
    void rebuildComplete();
    void teardownComplete();

private:
    QObject* const m_api_public;
    QObject* const m_api_private;
    QQmlApplicationEngine* m_engine;
    QQmlApplicationEngine* m_tearing_down_engine = nullptr;
    QTimer* const m_focus_timer;
    std::unique_ptr<QQmlNetworkAccessManagerFactory> m_nam_factory;
    bool m_tearing_down = false;
    bool m_pending_rebuild = false;
    bool m_pending_restore_focus = false;
};
