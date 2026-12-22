/* Copyright (C) 2022  Dmitry Serov
 *
 * This file is part of MControlCenter.
 *
 * MControlCenter is free software: you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of
 * the License, or (at your option) any later version.
 *
 * MControlCenter is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with MControlCenter. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef HELPER_H
#define HELPER_H

#include "service.h"

#include <QtDBus/QDBusAbstractAdaptor>
#include <QtDBus/QDBusServiceWatcher>
#include <QtCore/QObject>
#include <QElapsedTimer>
#include <QVariantMap>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QList>

enum class UserMode : int8_t {
    Unknown = -1,
    Eco,
    Silent,
    Balanced,
    Performance,
    Turbo,
};

enum class FanMode : int8_t {
    Unknown = -1,
    Auto,
    Silent,
    Basic,
    Advanced,
};

class Helper : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", INTERFACE_NAME)
public:
    explicit Helper(QObject *obj);

    // Internal only: not slots, therefore not callable over D-Bus.
    bool updateData();
    bool readEcData();
    [[nodiscard]] bool loadEcModule();
    // They only evaluate the cached EC data; over D-Bus use getStatusSnapshot(), which refreshes it.
    [[nodiscard]] QString getEcVersion() const;
    [[nodiscard]] QString getEcBuild() const;
    [[nodiscard]] QString getModelName() const;
    [[nodiscard]] int getBatteryCharge() const;
    [[nodiscard]] int getBatteryThreshold() const;
    [[nodiscard]] int getChargingStatus() const;
    [[nodiscard]] int getCpuTemp() const;
    [[nodiscard]] int getGpuTemp() const;
    [[nodiscard]] int getFan1Speed() const;
    [[nodiscard]] int getFan2Speed() const;
    [[nodiscard]] QList<int> getFan1SpeedSettings() const;
    [[nodiscard]] QList<int> getFan2SpeedSettings() const;
    [[nodiscard]] QList<int> getFan1TempSettings() const;
    [[nodiscard]] QList<int> getFan2TempSettings() const;
    [[nodiscard]] int getKeyboardBacklightMode() const;
    [[nodiscard]] int getKeyboardBrightness() const;
    [[nodiscard]] bool getUsbPowerShareState() const;
    [[nodiscard]] bool getUsbPowerShareOnBatteryState() const;
    [[nodiscard]] bool getFnMetaSwapState() const;
    [[nodiscard]] bool getCoolerBoostState() const;
    [[nodiscard]] int getUserMode() const;
    [[nodiscard]] int getFanMode() const;

signals:
    void aboutToQuit();

public slots:
    Q_NOREPLY void quit() const;
    // Keeps the helper running while the given bus connection (the app's own) exists.
    Q_NOREPLY void registerClient(const QString &service);
    // For apps: the monitoring runs as long as at least one of them wants it.
    Q_NOREPLY void setClientMonitoring(const QString &service, bool enabled);
    Q_NOREPLY void startMonitoring();
    Q_NOREPLY void stopMonitoring();
    [[nodiscard]] QVariantMap getStatusSnapshot();
    // Typed EC operations. Raw EC addresses are intentionally not exposed over D-Bus.
    [[nodiscard]] bool setBatteryThreshold(int value);
    [[nodiscard]] bool setKeyboardBacklightMode(bool enabled);
    [[nodiscard]] bool toggleKeyboardBacklightMode();
    [[nodiscard]] bool setKeyboardBrightness(int value);
    [[nodiscard]] bool setUsbPowerShareState(bool enabled);
    [[nodiscard]] bool setUsbPowerShareOnBatteryState(bool enabled);
    [[nodiscard]] bool setFnMetaSwapState(bool enabled);
    [[nodiscard]] bool setCoolerBoostState(bool enabled);
    [[nodiscard]] bool setTurboMode(bool enabled);
    [[nodiscard]] bool setUserMode(int mode);
    [[nodiscard]] bool setFanSettings(
        const QList<int> &fan1Speed,
        const QList<int> &fan2Speed,
        const QList<int> &fan1Temp,
        const QList<int> &fan2Temp
    );
    [[nodiscard]] bool setFanModeAdvanced(bool enabled);
    [[nodiscard]] bool isEcModuleLoaded() const;
    [[nodiscard]] bool isAcpiEc() const;
    [[nodiscard]] bool isEcSys() const;

private:
    QTimer *statusTimer = nullptr;
    QTimer idleTimer;
    QDBusServiceWatcher clientWatcher; // the registered apps
    QSet<QString> monitoringClients;
    QElapsedTimer lastModuleLoad;

    QVariantMap lastMetrics;
    QVariantMap lastConfiguration;
    QVariantMap getMetricsSnapshot() const;
    QVariantMap getConfigurationSnapshot() const;
    void scheduleStatusCheck();

private slots:
    void checkStatusChanges();
    void removeClient(const QString &service);

signals:
    void MetricsChanged(const QVariantMap &metrics);
    void ConfigurationChanged(const QVariantMap &configuration);
};

#endif // HELPER_H
