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

#include "helper/service.h"
#include "settings.h"
#include "operate.h"

#include <QTimer>

#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QVariant>
#include <QFile>

#include <algorithm>

inline constexpr uint8_t fanSpeedSettingsCount = 7;
inline constexpr uint8_t fanTempSettingsCount = 6;

Operate::Operate() {
    QDBusConnection bus = QDBusConnection::systemBus();

    if (!bus.isConnected()) {
        fprintf(stderr, "Cannot connect to the D-Bus system bus\n");
        return;
    }

    iface = new QDBusInterface(
        SERVICE_NAME,
        "/",
        INTERFACE_NAME,
        bus,
        this
    );

    if (!iface->isValid()) {
        printError(iface->lastError());
        delete iface;
        iface = nullptr;
        return;
    }

    const bool metricsConnected = bus.connect(
        SERVICE_NAME,
        "/",
        INTERFACE_NAME,
        "MetricsChanged",
        this,
        SLOT(onMetricsChanged(QVariantMap))
    );

    const bool configurationConnected = bus.connect(
        SERVICE_NAME,
        "/",
        INTERFACE_NAME,
        "ConfigurationChanged",
        this,
        SLOT(onConfigurationChanged(QVariantMap))
    );

    if (!metricsConnected)
        fprintf(stderr, "Could not connect MetricsChanged signal\n");

    if (!configurationConnected)
        fprintf(stderr, "Could not connect ConfigurationChanged signal\n");

    // The helper stays up while this app runs, also in the tray. Register again if it was restarted.
    auto *helperWatcher = new QDBusServiceWatcher(SERVICE_NAME, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(helperWatcher, &QDBusServiceWatcher::serviceRegistered, this, &Operate::registerWithHelper);
    registerWithHelper();
}

void Operate::registerWithHelper() const {
    iface->call(QDBus::NoBlock, "registerClient", iface->connection().baseService());
}

void Operate::startMonitoring() const {
    if (!iface) return;
    iface->call("setClientMonitoring", iface->connection().baseService(), true);
    printError(iface->lastError());
}

void Operate::stopMonitoring() const {
    if (!iface) return;
    iface->call("setClientMonitoring", iface->connection().baseService(), false);
    printError(iface->lastError());
}

bool Operate::updateEcData() {
    if (!iface)
        return false;

    const QDBusReply<QVariantMap> reply =
        iface->call("getStatusSnapshot");

    if (!reply.isValid()) {
        printError(iface->lastError());
        return false;
    }

    const QVariantMap snapshot = reply.value();

    if (!snapshot.value("valid").toBool())
        return false;

    // Häufig wechselnde Messwerte
    metricsSnapshot = {
        {"batteryCharge", snapshot.value("batteryCharge")},
        {"chargingStatus", snapshot.value("chargingStatus")},
        {"cpuTemp", snapshot.value("cpuTemp")},
        {"gpuTemp", snapshot.value("gpuTemp")},
        {"fan1Speed", snapshot.value("fan1Speed")},
        {"fan2Speed", snapshot.value("fan2Speed")}
    };

    // Konfiguration und Betriebszustände
    configurationSnapshot = {
        {"batteryThreshold", snapshot.value("batteryThreshold")},
        {"fan1SpeedSettings", snapshot.value("fan1SpeedSettings")},
        {"fan2SpeedSettings", snapshot.value("fan2SpeedSettings")},
        {"fan1TempSettings", snapshot.value("fan1TempSettings")},
        {"fan2TempSettings", snapshot.value("fan2TempSettings")},
        {"keyboardBacklightMode", snapshot.value("keyboardBacklightMode")},
        {"keyboardBrightness", snapshot.value("keyboardBrightness")},
        {"usbPowerShareState", snapshot.value("usbPowerShareState")},
        {"usbPowerShareOnBatteryState", snapshot.value("usbPowerShareOnBatteryState")},
        {"fnMetaSwapState", snapshot.value("fnMetaSwapState")},
        {"coolerBoostState", snapshot.value("coolerBoostState")},
        {"userMode", snapshot.value("userMode")},
        {"fanMode", snapshot.value("fanMode")}
    };

    // Statische Informationen
    staticSnapshot = {
        {"ecVersion", snapshot.value("ecVersion")},
        {"ecBuild", snapshot.value("ecBuild")},
        {"modelName", snapshot.value("modelName")},
        {"ecModuleLoaded", snapshot.value("ecModuleLoaded")},
        {"isAcpiEc", snapshot.value("isAcpiEc")},
        {"isEcSys", snapshot.value("isEcSys")}
    };

    return true;
}

inline QVariant Operate::value(
    const QVariantMap &snapshot,
    const char *key,
    const QVariant &fallback
) const {
    return snapshot.value(QString::fromLatin1(key), fallback);
}

QVector<int> Operate::intList(
    const QVariantMap &snapshot,
    const char *key
) const {
    QVector<int> result;
    const QVariant data = value(snapshot, key);

    if (data.metaType().id() == QMetaType::QVariantList) {
        const QVariantList values = data.toList();
        result.reserve(values.size());

        for (const QVariant &item : values)
            result.append(item.toInt());

    } else if (data.metaType().id() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument argument = data.value<QDBusArgument>();

        argument.beginArray();

        while (!argument.atEnd()) {
            QVariant item;
            argument >> item;
            result.append(item.toInt());
        }

        argument.endArray();
    }

    return result;
}

bool Operate::isEcModuleLoaded() const {
    return value(staticSnapshot, "ecModuleLoaded").toBool();
}

bool Operate::isAcpiEc() const {
    return value(staticSnapshot, "isAcpiEc").toBool();
}

bool Operate::isEcSys() const {
    return value(staticSnapshot, "isEcSys").toBool();
}

QString Operate::getEcVersion() const {
    return value(staticSnapshot, "ecVersion").toString();
}

QString Operate::getEcBuild() const {
    return value(staticSnapshot, "ecBuild").toString();
}

QString Operate::getModelName() const {
    return value(staticSnapshot, "modelName").toString();
}

int Operate::getBatteryCharge() const {
    return value(metricsSnapshot, "batteryCharge", -1).toInt();
}

ChargingState Operate::getChargingStatus() const {
    return static_cast<ChargingState>(
        value(metricsSnapshot, "chargingStatus", 5).toInt()
    );
}

uint8_t Operate::getCpuTemp() const {
    return static_cast<uint8_t>(
        value(metricsSnapshot, "cpuTemp", 0).toInt()
    );
}

std::optional<uint8_t> Operate::getGpuTemp() const {
    const int t = value(metricsSnapshot, "gpuTemp", -1).toInt();
    if (t < 0)
        return std::nullopt;
    return static_cast<uint8_t>(t);
}

int Operate::getFan1Speed() const {
    return value(metricsSnapshot, "fan1Speed", 0).toInt();
}

std::optional<int> Operate::getFan2Speed() const {
    const int v = value(metricsSnapshot, "fan2Speed", -1).toInt();
    if (v < 0)
        return std::nullopt;
    return v;
}

uint8_t Operate::getBatteryThreshold() const {
    return static_cast<uint8_t>(
        value(configurationSnapshot, "batteryThreshold", 0).toInt()
    );
}

uint8_t Operate::getKeyboardBacklightMode() const {
    return static_cast<uint8_t>(
        value(configurationSnapshot, "keyboardBacklightMode", 0).toInt()
    );
}

uint8_t Operate::getKeyboardBrightness() const {
    return static_cast<uint8_t>(
        value(configurationSnapshot, "keyboardBrightness", 0).toInt()
    );
}

bool Operate::getUsbPowerShareState() const {
    return value(configurationSnapshot, "usbPowerShareState", false).toBool();
}

bool Operate::getUsbPowerShareOnBatteryState() const {
    return value(configurationSnapshot, "usbPowerShareOnBatteryState", false).toBool();
}

bool Operate::getFnMetaSwapState() const {
    return value(configurationSnapshot, "fnMetaSwapState", false).toBool();
}

bool Operate::getCoolerBoostState() const {
    return value(configurationSnapshot, "coolerBoostState", false).toBool();
}

bool Operate::getTurboMode() const {
    return requestedTurbo.value_or(Settings::getValue("Settings/TurboMode").toBool());
}

UserMode Operate::getUserMode() const {
    return static_cast<UserMode>(
        value(configurationSnapshot, "userMode", static_cast<int8_t>(UserMode::Unknown)).toInt()
    );
}

FanMode Operate::getFanMode() const {
    return static_cast<FanMode>(
        value(configurationSnapshot, "fanMode", static_cast<int8_t>(FanMode::Unknown)).toInt()
    );
}

QVector<int> Operate::getFan1SpeedSettings() const {
    return intList(configurationSnapshot, "fan1SpeedSettings");
}

QVector<int> Operate::getFan2SpeedSettings() const {
    return intList(configurationSnapshot, "fan2SpeedSettings");
}

QVector<int> Operate::getFan1TempSettings() const {
    return intList(configurationSnapshot, "fan1TempSettings");
}

QVector<int> Operate::getFan2TempSettings() const {
    return intList(configurationSnapshot, "fan2TempSettings");
}


void Operate::callAsync(const char *method, const QVariant &arg, std::function<void()> onSuccess,
                        std::function<void()> onFailure) const {
    auto *self = const_cast<Operate *>(this);
    if (!iface) {
        // Fails like a refused call, and also only after the caller is done.
        QTimer::singleShot(0, self, [self, onFailure = std::move(onFailure)] {
            if (onFailure)
                onFailure();
            emit self->settingFailed();
        });
        return;
    }
    // asyncCall does not convert argument types, so they have to match the helper's signature exactly.
    ++pendingCalls;
    auto *watcher = new QDBusPendingCallWatcher(iface->asyncCall(method, arg), self);
    connect(watcher, &QDBusPendingCallWatcher::finished, self,
            [self, method, onSuccess = std::move(onSuccess), onFailure = std::move(onFailure)](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<bool> reply = *finished;
        finished->deleteLater();
        const bool ok = !reply.isError() && reply.value();
        if (ok && onSuccess)
            onSuccess();
        const bool idle = --self->pendingCalls == 0;
        if (idle)
            self->requestedTurbo.reset();
        if (ok) {
            if (idle && self->reportSkipped)
                self->redrawSkippedReport();
            return;
        }
        if (reply.isError())
            self->printError(reply.error());
        else
            fprintf(stderr, "Helper rejected call to %s\n", method);
        if (onFailure)
            onFailure();
        if (idle)
            self->reportSkipped = false;
        emit self->settingFailed();
    });
}

// The helper reports what it wrote only after its reply, so the skipped report is likely outdated by now.
// It is drawn only if no newer one arrives, which is the case when the write changed nothing.
void Operate::redrawSkippedReport() {
    const int generation = ++redrawGeneration;
    QTimer::singleShot(3000, this, [this, generation] {
        if (generation == redrawGeneration && pendingCalls == 0 && reportSkipped) {
            reportSkipped = false;
            emit configurationUpdated();
        }
    });
}

void Operate::setBatteryThreshold(const uint8_t value, std::function<void()> onSuccess,
                                  std::function<void()> onFailure) const {
    callAsync("setBatteryThreshold", static_cast<int>(value), std::move(onSuccess), std::move(onFailure));
}

void Operate::setKeyboardBacklightMode(const uint8_t value) const {
    callAsync("setKeyboardBacklightMode", value != 0);
}

void Operate::setKeyboardBrightness(const uint8_t value) const {
    callAsync("setKeyboardBrightness", static_cast<int>(value));
}

void Operate::setUsbPowerShareState(const bool enabled) const {
    callAsync("setUsbPowerShareState", enabled, [enabled] {
        Settings::setValue("Settings/UsbPowerShare", enabled);
    });
}

void Operate::setUsbPowerShareOnBatteryState(const bool enabled) const {
    callAsync("setUsbPowerShareOnBatteryState", enabled, [enabled] {
        Settings::setValue("Settings/UsbPowerShareOnBattery", enabled);
    });
}

void Operate::setFnMetaSwapState(const bool enabled) const {
    callAsync("setFnMetaSwapState", enabled, [enabled] {
        Settings::setValue("Settings/FnMetaSwap", enabled);
    });
}

void Operate::setCoolerBoostState(const bool enabled) const {
    callAsync("setCoolerBoostState", enabled);
}

void Operate::setTurboMode(const bool enabled) const {
    if (iface)
        requestedTurbo = enabled;
    callAsync("setTurboMode", enabled, [enabled] {
        Settings::setValue("Settings/TurboMode", enabled);
    });
}

void Operate::setUserMode(const UserMode userMode) const {
    if (userMode == UserMode::Unknown) return;

    callAsync("setUserMode", static_cast<int>(userMode), [userMode] {
        Settings::setValue("Settings/UserMode", userMode);
    });
}

bool Operate::setFanSettings(
    const QVector<int> &fan1Speed,
    const QVector<int> &fan2Speed,
    const QVector<int> &fan1Temp,
    const QVector<int> &fan2Temp,
    const bool store
) const {
    if (!iface)
        return false;

    const auto isValidSettings = [](const QVector<int> &values, const qsizetype expectedSize) {
        return values.size() == expectedSize &&
            std::all_of(values.cbegin(), values.cend(), [](const int value) {
                return value >= 0 && value <= 255;
            });
    };

    if (!isValidSettings(fan1Speed, fanSpeedSettingsCount) ||
        !isValidSettings(fan2Speed, fanSpeedSettingsCount) ||
        !isValidSettings(fan1Temp, fanTempSettingsCount) ||
        !isValidSettings(fan2Temp, fanTempSettingsCount))
        return false;

    const QList<int> fan1SpeedList(fan1Speed.cbegin(), fan1Speed.cend());
    const QList<int> fan2SpeedList(fan2Speed.cbegin(), fan2Speed.cend());
    const QList<int> fan1TempList(fan1Temp.cbegin(), fan1Temp.cend());
    const QList<int> fan2TempList(fan2Temp.cbegin(), fan2Temp.cend());

    const QDBusReply<bool> reply = iface->call(
        "setFanSettings",
        QVariant::fromValue(fan1SpeedList),
        QVariant::fromValue(fan2SpeedList),
        QVariant::fromValue(fan1TempList),
        QVariant::fromValue(fan2TempList)
    );

    if (!reply.isValid()) {
        printError(reply.error());
        return false;
    }

    if (!reply.value()) {
        fprintf(stderr, "Helper rejected the fan curve\n");
        return false;
    }

    if (store) {
        Settings::setValue("Settings/fan1SpeedSettings", fan1Speed);
        Settings::setValue("Settings/fan2SpeedSettings", fan2Speed);
        Settings::setValue("Settings/fan1TempSettings", fan1Temp);
        Settings::setValue("Settings/fan2TempSettings", fan2Temp);
        corruptFanSettings = false;
        fanRestoreFailed = false;
    }

    // The helper reports the new curve only later, but the GUI redraws from this snapshot right away.
    auto *self = const_cast<Operate *>(this);
    const auto remember = [self](const char *key, const QVector<int> &values) {
        self->configurationSnapshot.insert(key, QVariantList(values.cbegin(), values.cend()));
    };
    remember("fan1SpeedSettings", fan1Speed);
    remember("fan2SpeedSettings", fan2Speed);
    remember("fan1TempSettings", fan1Temp);
    remember("fan2TempSettings", fan2Temp);
    return true;
}

void Operate::setFanModeAdvanced(const bool enabled, std::function<void()> onFailure) const {
    callAsync("setFanModeAdvanced", enabled, [enabled] {
        Settings::setValue("Settings/fanModeAdvanced", enabled);
    }, std::move(onFailure));
}


void Operate::loadSettings() const {
    if (getUserMode() != UserMode::Unknown && Settings::isValueExist("Settings/UserMode")) {
        const UserMode userMode = static_cast<UserMode>(Settings::getValue("Settings/UserMode").toInt());
        if (userMode != UserMode::Unknown) {
            setUserMode(userMode);
        }
    }

    if (Settings::isValueExist("Settings/FnMetaSwap"))
        setFnMetaSwapState(Settings::getValue("Settings/FnMetaSwap").toBool());
    if (Settings::isValueExist("Settings/UsbPowerShare"))
        setUsbPowerShareState(Settings::getValue("Settings/UsbPowerShare").toBool());
    if (Settings::isValueExist("Settings/UsbPowerShareOnBattery"))
        setUsbPowerShareOnBatteryState(Settings::getValue("Settings/UsbPowerShareOnBattery").toBool());

    restoreFanSettings();
}

// Writes the stored curve before the stored mode, as the helper does not activate an unsafe curve.
void Operate::restoreFanSettings() const {
    QVector<int> fan1Speed = getFan1SpeedSettings();
    QVector<int> fan2Speed = getFan2SpeedSettings();
    QVector<int> fan1Temp = getFan1TempSettings();
    QVector<int> fan2Temp = getFan2TempSettings();

    bool hasFanSettings = false;
    corruptFanSettings = false;
    fanRestoreFailed = false;

    // Keep the device values for any curve whose stored setting is missing or corrupt.
    const auto loadVector = [this, &hasFanSettings](const char *key, QVector<int> &target, const int size) {
        if (!Settings::isValueExist(key))
            return;
        const QVector<int> stored = Settings::getValueVector(key);
        const bool outOfRange = std::any_of(stored.cbegin(), stored.cend(), [](const int v) { return v < 0 || v > 255; });
        if (stored.size() != size || outOfRange) {
            corruptFanSettings = true;
            return;
        }
        target = stored;
        hasFanSettings = true;
    };

    loadVector("Settings/fan1SpeedSettings", fan1Speed, fanSpeedSettingsCount);
    loadVector("Settings/fan2SpeedSettings", fan2Speed, fanSpeedSettingsCount);
    loadVector("Settings/fan1TempSettings", fan1Temp, fanTempSettingsCount);
    loadVector("Settings/fan2TempSettings", fan2Temp, fanTempSettingsCount);

    // While advanced mode is already on, a corrupt stored curve stops all writing, so the running curve does not
    // become a mix. Otherwise the intact ones are written. Nothing is stored, that stays for the user to apply.
    const bool keepRunningCurve = corruptFanSettings && getFanMode() == FanMode::Advanced;
    const bool written = keepRunningCurve || !hasFanSettings ||
            setFanSettings(fan1Speed, fan2Speed, fan1Temp, fan2Temp, false);
    fanRestoreFailed = !written;
    const bool curveApplied = written && !corruptFanSettings;

    if (!Settings::isValueExist("Settings/fanModeAdvanced")) {
        if (getFanMode() == FanMode::Advanced) // enabled elsewhere, so it survives a wake-up
            Settings::setValue("Settings/fanModeAdvanced", true);
        return;
    }

    // A failure only matters to the user while advanced fan control is in use.
    const bool advanced = Settings::getValue("Settings/fanModeAdvanced").toBool();
    auto *self = const_cast<Operate *>(this);
    std::function<void()> onFailure;
    if (advanced && !curveApplied) {
        // Not switched on with a curve other than the stored one.
        emit self->fanCurveFailed();
        return;
    }
    if (advanced)
        onFailure = [self] { emit self->fanCurveFailed(); };
    setFanModeAdvanced(advanced, std::move(onFailure));
}

QVector<int> Operate::getFanCurveToEdit(const char *key, const QVector<int> &device) const {
    if ((!corruptFanSettings && !fanRestoreFailed) || !Settings::isValueExist(key))
        return device;
    const QVector<int> stored = Settings::getValueVector(key);
    const bool intact = stored.size() == device.size() &&
            std::all_of(stored.cbegin(), stored.cend(), [](const int v) { return v >= 0 && v <= 255; });
    return intact ? stored : device;
}

void Operate::resetFanSettingsWarning() const {
    corruptFanSettings = false;
    fanRestoreFailed = false;
}

bool Operate::hasUnrestoredFanSettings() const {
    return corruptFanSettings || fanRestoreFailed;
}

void Operate::handleWakeEvent() const {
    if (Settings::isValueExist("Settings/fanModeAdvanced"))
        restoreFanSettings();
}

// Handles the outstanding replies now, so what they confirm is saved before the app quits.
void Operate::waitForPendingCalls() const {
    for (auto *watcher : findChildren<QDBusPendingCallWatcher *>())
        watcher->waitForFinished();
}

void Operate::printError(const QDBusError &error) const {
    if (error.isValid())
        fprintf(stderr, "Call failed: %s\n", qPrintable(error.message()));
}

void Operate::onMetricsChanged(const QVariantMap &snapshot) {
    metricsSnapshot = snapshot;
    emit metricsUpdated();
}

void Operate::onConfigurationChanged(const QVariantMap &snapshot) {
    configurationSnapshot = snapshot;
    // While calls are pending this may still show the old state, so redraw once they are all answered.
    if (pendingCalls == 0) {
        reportSkipped = false;
        emit configurationUpdated();
    } else
        reportSkipped = true;
}
