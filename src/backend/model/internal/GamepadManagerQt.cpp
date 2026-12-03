// Pegasus Frontend
// Copyright (C) 2017-2019  Mátyás Mustoha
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


#include "GamepadManagerQt.h"

#include "types/GamepadKeyId.h"


namespace {
GamepadButton translate_button(QGamepadManager::GamepadButton button)
{
#define GEN(from, to) case QGamepadManager::GamepadButton::Button##from: return GamepadButton::to
    switch (button) {
        GEN(Up, UP);
        GEN(Down, DOWN);
        GEN(Left, LEFT);
        GEN(Right, RIGHT);
        GEN(A, SOUTH);
        GEN(B, EAST);
        GEN(X, WEST);
        GEN(Y, NORTH);
        GEN(L1, L1);
        GEN(L2, L2);
        GEN(L3, L3);
        GEN(R1, R1);
        GEN(R2, R2);
        GEN(R3, R3);
        GEN(Select, SELECT);
        GEN(Start, START);
        GEN(Guide, GUIDE);
        default:
            return GamepadButton::INVALID;
    }
#undef GEN
}
GamepadAxis translate_axis(QGamepadManager::GamepadAxis axis)
{
#define GEN(from, to) case QGamepadManager::GamepadAxis::Axis##from: return GamepadAxis::to
    switch (axis) {
        GEN(LeftX, LEFTX);
        GEN(LeftY, LEFTY);
        GEN(RightX, RIGHTX);
        GEN(RightY, RIGHTY);
        default:
            return GamepadAxis::INVALID;
    }
#undef GEN
}
QGamepadManager::GamepadButton to_qt_button(GamepadButton button)
{
#define GEN(from, to) case GamepadButton::from: return QGamepadManager::GamepadButton::Button##to
    switch (button) {
        GEN(UP, Up);
        GEN(DOWN, Down);
        GEN(LEFT, Left);
        GEN(RIGHT, Right);
        GEN(SOUTH, A);
        GEN(EAST, B);
        GEN(WEST, X);
        GEN(NORTH, Y);
        GEN(L1, L1);
        GEN(L2, L2);
        GEN(L3, L3);
        GEN(R1, R1);
        GEN(R2, R2);
        GEN(R3, R3);
        GEN(SELECT, Select);
        GEN(START, Start);
        GEN(GUIDE, Guide);
        default:
            return QGamepadManager::ButtonInvalid;
    }
#undef GEN
}
QGamepadManager::GamepadAxis to_qt_axis(GamepadAxis axis)
{
#define GEN(from, to) case GamepadAxis::from: return QGamepadManager::GamepadAxis::Axis##to
    switch (axis) {
        GEN(LEFTX, LeftX);
        GEN(LEFTY, LeftY);
        GEN(RIGHTX, RightX);
        GEN(RIGHTY, RightY);
        default:
            return QGamepadManager::AxisInvalid;
    }
#undef GEN
}
} // namespace


namespace model {

GamepadManagerQt::GamepadManagerQt(QObject* parent)
    : GamepadManagerBackend(parent)
{
    connect(QGamepadManager::instance(), &QGamepadManager::gamepadConnected,
            this, &GamepadManagerQt::fwd_connection);
    connect(QGamepadManager::instance(), &QGamepadManager::gamepadDisconnected,
            this, &GamepadManagerBackend::disconnected);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 11, 0))
    connect(QGamepadManager::instance(), &QGamepadManager::gamepadNameChanged,
            this, &GamepadManagerBackend::nameChanged);
#endif

    connect(QGamepadManager::instance(), &QGamepadManager::gamepadButtonPressEvent,
            this, &GamepadManagerQt::fwd_button_press);
    connect(QGamepadManager::instance(), &QGamepadManager::gamepadButtonReleaseEvent,
            this, &GamepadManagerQt::fwd_button_release);
    connect(QGamepadManager::instance(), &QGamepadManager::gamepadAxisEvent,
            this, &GamepadManagerQt::fwd_axis_event);
    connect(QGamepadManager::instance(), &QGamepadManager::axisConfigured,
            this, &GamepadManagerQt::fwd_axis_cfg);
    connect(QGamepadManager::instance(), &QGamepadManager::buttonConfigured,
            this, &GamepadManagerQt::fwd_button_cfg);
    connect(QGamepadManager::instance(), &QGamepadManager::configurationCanceled,
            this, &GamepadManagerQt::fwd_cfg_canceled);

#ifdef Q_OS_ANDROID
    #define SET_GAMEPAD_KEY(fnName, enumName) \
        padkeynav.setButton ## fnName ## Key(static_cast<Qt::Key>(GamepadKeyId::enumName));
    SET_GAMEPAD_KEY(A, A);
    SET_GAMEPAD_KEY(B, B);
    SET_GAMEPAD_KEY(X, X);
    SET_GAMEPAD_KEY(Y, Y);
    SET_GAMEPAD_KEY(L1, L1);
    SET_GAMEPAD_KEY(L2, L2);
    SET_GAMEPAD_KEY(L3, L3);
    SET_GAMEPAD_KEY(R1, R1);
    SET_GAMEPAD_KEY(R2, R2);
    SET_GAMEPAD_KEY(R3, R3);
    SET_GAMEPAD_KEY(Select, SELECT);
    SET_GAMEPAD_KEY(Start, START);
    SET_GAMEPAD_KEY(Guide, GUIDE);
    #undef SET_GAMEPAD_KEY
#endif
}

void GamepadManagerQt::start(const backend::CliArgs&)
{
    m_active = true;
    for (const int device_id : QGamepadManager::instance()->connectedGamepads())
        fwd_connection(device_id);
}

void GamepadManagerQt::stop()
{
    cancel_recording();
    m_active = false;
}

void GamepadManagerQt::start_recording(int device_id, GamepadButton button)
{
    cancel_recording();
    const QGamepadManager::GamepadButton qt_btn = to_qt_button(button);
    if (qt_btn == QGamepadManager::ButtonInvalid) {
        emit configurationCanceled(device_id);
        return;
    }
    m_recording_device = device_id;
    m_recording_button = qt_btn;
    m_recording_axis = QGamepadManager::AxisInvalid;
    if (!QGamepadManager::instance()->configureButton(device_id, qt_btn)) {
        m_recording_device = -1;
        m_recording_button = QGamepadManager::ButtonInvalid;
        emit configurationCanceled(device_id);
    }
}

void GamepadManagerQt::start_recording(int device_id, GamepadAxis axis)
{
    cancel_recording();
    const QGamepadManager::GamepadAxis qt_axis = to_qt_axis(axis);
    if (qt_axis == QGamepadManager::AxisInvalid) {
        emit configurationCanceled(device_id);
        return;
    }
    m_recording_device = device_id;
    m_recording_button = QGamepadManager::ButtonInvalid;
    m_recording_axis = qt_axis;
    if (!QGamepadManager::instance()->configureAxis(device_id, qt_axis)) {
        m_recording_device = -1;
        m_recording_axis = QGamepadManager::AxisInvalid;
        emit configurationCanceled(device_id);
    }
}

void GamepadManagerQt::cancel_recording()
{
    if (m_recording_button != QGamepadManager::ButtonInvalid) {
        const int dev = m_recording_device;
        const auto btn = m_recording_button;
        m_recording_device = -1;
        m_recording_button = QGamepadManager::ButtonInvalid;
        QGamepadManager::instance()->cancelConfigureButton(dev, btn);
    }
    else if (m_recording_axis != QGamepadManager::AxisInvalid) {
        const int dev = m_recording_device;
        const auto axis = m_recording_axis;
        m_recording_device = -1;
        m_recording_axis = QGamepadManager::AxisInvalid;
        QGamepadManager::instance()->cancelConfigureAxis(dev, axis);
    }
}

void GamepadManagerQt::fwd_connection(int device_id)
{
    emit connected(device_id, QString());
}

void GamepadManagerQt::fwd_button_press(int device_id, QGamepadManager::GamepadButton button)
{
    if (!m_active)
        return;
    emit buttonChanged(device_id, translate_button(button), true);
}

void GamepadManagerQt::fwd_button_release(int device_id, QGamepadManager::GamepadButton button)
{
    if (!m_active)
        return;
    emit buttonChanged(device_id, translate_button(button), false);
}

void GamepadManagerQt::fwd_axis_event(int device_id, QGamepadManager::GamepadAxis axis, double value)
{
    if (!m_active)
        return;
    emit axisChanged(device_id, translate_axis(axis), value);
}

void GamepadManagerQt::fwd_button_cfg(int device_id, QGamepadManager::GamepadButton button)
{
    m_recording_device = -1;
    m_recording_button = QGamepadManager::ButtonInvalid;
    if (!m_active)
        return;
    emit buttonConfigured(device_id, translate_button(button));
}

void GamepadManagerQt::fwd_axis_cfg(int device_id, QGamepadManager::GamepadAxis axis)
{
    m_recording_device = -1;
    m_recording_axis = QGamepadManager::AxisInvalid;
    if (!m_active)
        return;
    emit axisConfigured(device_id, translate_axis(axis));
}

void GamepadManagerQt::fwd_cfg_canceled(int device_id)
{
    m_recording_device = -1;
    m_recording_button = QGamepadManager::ButtonInvalid;
    m_recording_axis = QGamepadManager::AxisInvalid;
    if (!m_active)
        return;
    emit configurationCanceled(device_id);
}

} // namespace model
