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
#include "helper.h"

#include "readwrite.h"

#include <QDBusConnectionInterface>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QProcess>
#include <QFile>

#include <algorithm>
#include <string>

ReadWrite rw;
static QByteArray cachedEcData;

Helper::Helper(QObject *obj) : QDBusAbstractAdaptor(obj) {
    idleTimer.setSingleShot(true);
    idleTimer.setInterval(helperIdleTimeoutMs);
    connect(&idleTimer, &QTimer::timeout, this, [this]() {
        if (clientWatcher.watchedServices().isEmpty())
            quit();
    });
    idleTimer.start();

    clientWatcher.setConnection(QDBusConnection::systemBus());
    clientWatcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&clientWatcher, &QDBusServiceWatcher::serviceUnregistered, this, &Helper::removeClient);
}

void Helper::registerClient(const QString &service) {
    // Only connection names, which are never reused.
    if (!service.startsWith(':') || clientWatcher.watchedServices().contains(service))
        return;
    clientWatcher.addWatchedService(service);
    // It may be gone already, then no signal would follow.
    if (!QDBusConnection::systemBus().interface()->isServiceRegistered(service))
        removeClient(service);
}

void Helper::setClientMonitoring(const QString &service, const bool enabled) {
    if (enabled) {
        // Registers too, as a restarted helper may get this before the app registered again.
        registerClient(service);
        if (!clientWatcher.watchedServices().contains(service))
            return;
        monitoringClients.insert(service);
        startMonitoring();
    } else if (monitoringClients.remove(service) && monitoringClients.isEmpty()) {
        stopMonitoring();
    }
}

void Helper::removeClient(const QString &service) {
    clientWatcher.removeWatchedService(service);
    setClientMonitoring(service, false);
    if (!clientWatcher.watchedServices().isEmpty())
        return;
    // Nobody is left to read the values, this also covers a crashed app.
    stopMonitoring();
    idleTimer.start();
}

void Helper::quit() const {
    // Given up first, so calls from now on start a new instance instead of reaching this one.
    QDBusConnection::systemBus().unregisterService(SERVICE_NAME);
    QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit);
}

namespace {
    constexpr uint8_t cpuTempAddress = 0x68;
    constexpr uint8_t gpuTempAddress = 0x80;
    constexpr uint8_t batteryChargeAddress = 0x42;
    constexpr uint8_t batteryThresholdAddress = 0xD7;
    constexpr uint8_t batteryChargingStatusAddress = 0x31;
    constexpr uint8_t batteryNotCharging = 0x01;
    constexpr uint8_t batteryCharging = 0x03;
    constexpr uint8_t batteryDischarging = 0x05;
    constexpr uint8_t batteryFullyCharged = 0x09;
    constexpr uint8_t batteryFullyChargedNoPower = 0x0D;
    constexpr uint8_t keyboardBacklightModeAddress = 0x2C;
    constexpr uint8_t keyboardBacklightAutoTurnOffBit = 0x08;
    constexpr uint8_t keyboardBacklightAddress = 0xD3;
    constexpr uint8_t keyboardBacklightBaseState = 0x80;
    constexpr uint8_t keyboardBacklightMaxState = 3;
    constexpr uint8_t usbPowerShareAddress = 0xBF;
    constexpr uint8_t usbPowerShareBit = 0x20;
    constexpr uint8_t usbPowerShareOnBatteryBit = 0x10; // unset: only on AC power
    constexpr uint8_t coolerBoostAddress = 0x98;
    constexpr uint8_t coolerBoostBit = 0x80;
    constexpr uint8_t fnMetaSwapAddress = 0xE8;
    constexpr uint8_t fnMetaSwapBit = 0x10;
    constexpr uint8_t fan1Address = 0xC9;
    constexpr uint8_t fan2Address = 0xCB;
    constexpr uint8_t fan1SpeedSettingStartAddress = 0x72;
    constexpr uint8_t fan2SpeedSettingStartAddress = 0x8A;
    constexpr uint8_t fan1TempSettingStartAddress = 0x6A;
    constexpr uint8_t fan2TempSettingStartAddress = 0x82;
    constexpr uint8_t fanSpeedSettingsCount = 7;
    constexpr uint8_t fanTempSettingsCount = 6;
    constexpr uint8_t shiftModeAddress = 0xD2;
    constexpr uint8_t shiftModeTurbo = 0xC5;
    constexpr uint8_t shiftModePerformance = 0xC4;
    constexpr uint8_t shiftModeBalanced = 0xC1;
    constexpr uint8_t shiftModeEco = 0xC2;
    constexpr uint8_t fanModeAddress = 0xD4;
    constexpr uint8_t fanModeAuto = 0x0D;
    constexpr uint8_t fanModeSilent = 0x1D;
    constexpr uint8_t fanModeBasic = 0x4D;
    constexpr uint8_t fanModeAdvanced = 0x8D;

    inline QByteArray ecData() {
        return cachedEcData;
    }

    static inline uint8_t readValue(const QByteArray &data, const uint8_t address) {
        return address < data.size() ? static_cast<uint8_t>(data.at(address)) : 0;
    }

    static inline QList<int> readValueList(const QByteArray &data, uint8_t start, int count) {
        QList<int> values;
        if (data.size() < static_cast<int>(start) + count)
            return values;
        for (int i = 0; i < count; ++i) {
            values.append(readValue(data, static_cast<uint8_t>(start + i)));
        }
        return values;
    }

    // Returns true on success (also if nothing had to change); `changed` tells whether a write happened.
    static inline bool writeBit(ReadWrite &rw, const uint8_t address, const uint8_t bit, const bool enabled, bool &changed) {
        // Callers must run updateData() first: other bits of this register may belong to the kernel
        // driver (e.g. mic mute LED), and writing back a stale byte would revert them.
        changed = false;
        const uint8_t current = readValue(ecData(), address);
        const uint8_t new_value = enabled ? current | bit : current & ~bit;
        if (new_value == current)
            return true;
        changed = true;
        return rw.writeToFile(address, new_value);
    }

    static bool isValidSettings(
        const QList<int> &values,
        const int expectedSize
    ) {
        return values.size() == expectedSize &&
            std::all_of(
                values.cbegin(),
                values.cend(),
                [](const int value) {
                    return value >= 0 && value <= 255;
                }
            );
    }

    // speeds[0] applies below temps[0], speeds[i] from temps[i - 1] on.
    static inline bool isSafeCurve(const QList<int> &speeds, const QList<int> &temps) {
        if (!isValidSettings(speeds, fanSpeedSettingsCount) ||
            !isValidSettings(temps, fanTempSettingsCount) ||
            !std::is_sorted(temps.cbegin(), temps.cend()))
            return false;
        for (int i = 0; i < speeds.size(); ++i) {
            const bool reachesGuardTemp = i == temps.size() || temps.at(i) > fanGuardTemp;
            if (speeds.at(i) > fanMaxSpeed || (reachesGuardTemp && speeds.at(i) < fanGuardMinSpeed))
                return false;
        }
        return true;
    }

    static inline bool writeSettings(ReadWrite &rw, const QList<int> &values, const int expectedSize,
                    const uint8_t startAddress) {
        if (!isValidSettings(values, expectedSize)) {
            fprintf(stderr, "Fan settings out of range (0-255) or wrong size\n");
            return false;
        }
        bool ok = true;
        for (int i = 0; i < values.size(); ++i) {
            const uint8_t current = readValue(ecData(), startAddress + i);
            const uint8_t new_value = static_cast<uint8_t>(values.at(i));
            if (current != new_value && !rw.writeToFile(startAddress + i, new_value))
                ok = false;
        }
        return ok;
    }
}

bool Helper::updateData() {
    idleTimer.start(); // every request reads the EC, which counts as being used
    return readEcData();
}

// For the monitoring: it must not keep a helper alive that no app is registered with.
bool Helper::readEcData() {
    // Re-select the backend on every read so acpi_ec and ec_sys can be swapped while running.
    // If neither is there, try to load ec_sys, but not on every 500 ms monitoring tick.
    if (!isEcModuleLoaded() && (!lastModuleLoad.isValid() || lastModuleLoad.elapsed() > 10000)) {
        lastModuleLoad.start();
        (void) loadEcModule();
    }
    cachedEcData = rw.readFromFile();
    return cachedEcData.size() == 256;
}

static inline QVariantList toVariantList(const QList<int> &values) {
    QVariantList list;
    list.reserve(values.size());
    for (const int value : values) {
        list.append(value);
    }
    return list;
}

QVariantMap Helper::getStatusSnapshot() {
    QVariantMap result;
    const bool valid = updateData();

    result.insert(QStringLiteral("valid"), valid);
    if (!valid)
        return result;

    result.insert(QStringLiteral("ecVersion"), getEcVersion());
    result.insert(QStringLiteral("ecBuild"), getEcBuild());
    result.insert(QStringLiteral("modelName"), getModelName());
    result.insert(QStringLiteral("batteryCharge"), getBatteryCharge());
    result.insert(QStringLiteral("batteryThreshold"), getBatteryThreshold());
    result.insert(QStringLiteral("chargingStatus"), getChargingStatus());
    result.insert(QStringLiteral("cpuTemp"), getCpuTemp());
    result.insert(QStringLiteral("gpuTemp"), getGpuTemp());
    result.insert(QStringLiteral("fan1Speed"), getFan1Speed());
    result.insert(QStringLiteral("fan2Speed"), getFan2Speed());
    result.insert(QStringLiteral("fan1SpeedSettings"), toVariantList(getFan1SpeedSettings()));
    result.insert(QStringLiteral("fan2SpeedSettings"), toVariantList(getFan2SpeedSettings()));
    result.insert(QStringLiteral("fan1TempSettings"), toVariantList(getFan1TempSettings()));
    result.insert(QStringLiteral("fan2TempSettings"), toVariantList(getFan2TempSettings()));
    result.insert(QStringLiteral("keyboardBacklightMode"), getKeyboardBacklightMode());
    result.insert(QStringLiteral("keyboardBrightness"), getKeyboardBrightness());
    result.insert(QStringLiteral("usbPowerShareState"), getUsbPowerShareState());
    result.insert(QStringLiteral("usbPowerShareOnBatteryState"), getUsbPowerShareOnBatteryState());
    result.insert(QStringLiteral("fnMetaSwapState"), getFnMetaSwapState());
    result.insert(QStringLiteral("coolerBoostState"), getCoolerBoostState());
    result.insert(QStringLiteral("userMode"), getUserMode());
    result.insert(QStringLiteral("fanMode"), getFanMode());
    result.insert(QStringLiteral("ecModuleLoaded"), isEcModuleLoaded());
    result.insert(QStringLiteral("isAcpiEc"), isAcpiEc());
    result.insert(QStringLiteral("isEcSys"), isEcSys());
    return result;
}

QVariantMap Helper::getMetricsSnapshot() const
{
    QVariantMap result;

    result.insert("batteryCharge", getBatteryCharge());
    result.insert("chargingStatus", getChargingStatus());
    result.insert("cpuTemp", getCpuTemp());
    result.insert("gpuTemp", getGpuTemp());
    result.insert("fan1Speed", getFan1Speed());
    result.insert("fan2Speed", getFan2Speed());
    return result;
}

QVariantMap Helper::getConfigurationSnapshot() const
{
    QVariantMap result;

    result.insert("batteryThreshold", getBatteryThreshold());
    result.insert("keyboardBacklightMode", getKeyboardBacklightMode());
    result.insert("keyboardBrightness", getKeyboardBrightness());
    result.insert("usbPowerShareState", getUsbPowerShareState());
    result.insert("usbPowerShareOnBatteryState", getUsbPowerShareOnBatteryState());
    result.insert("fnMetaSwapState", getFnMetaSwapState());
    result.insert("coolerBoostState", getCoolerBoostState());
    result.insert("userMode", getUserMode());
    result.insert("fanMode", getFanMode());
    result.insert("fan1SpeedSettings", toVariantList(getFan1SpeedSettings()));
    result.insert("fan2SpeedSettings", toVariantList(getFan2SpeedSettings()));
    result.insert("fan1TempSettings", toVariantList(getFan1TempSettings()));
    result.insert("fan2TempSettings", toVariantList(getFan2TempSettings()));
    return result;
}

QString Helper::getEcVersion() const {
    return QString::fromLocal8Bit(ecData().mid(0xA0, 12));
}

QString Helper::getEcBuild() const {
    const std::string build = ecData().mid(0xAC, 16).toStdString();
    if (build.size() < 16) return QString::fromStdString(build);
    // Stored as MMDDYYYY followed by the time, shown as dd.mm.yyyy.
    return QString::fromStdString(build.substr(2, 2) + "." + build.substr(0, 2) + "." + build.substr(4, 4) + " " + build.substr(8, 8));
}

QString Helper::getModelName() const {
    QFile file("/sys/devices/virtual/dmi/id/product_name");
    if (file.open(QIODevice::ReadOnly)) return QString::fromLocal8Bit(file.readAll()).trimmed();
    return {};
}

int Helper::getBatteryCharge() const {
    return static_cast<int>(readValue(ecData(), batteryChargeAddress)) - 1;
}

int Helper::getBatteryThreshold() const {
    return readValue(ecData(), batteryThresholdAddress) & 0x7F;
}

int Helper::getChargingStatus() const {
    switch (readValue(ecData(), batteryChargingStatusAddress)) {
        case batteryCharging:
            return 0;
        case batteryDischarging:
            return 1;
        case batteryNotCharging:
            return 2;
        case batteryFullyCharged:
            return 3;
        case batteryFullyChargedNoPower:
            return 4;
        default:
            return 5;
    }
}

int Helper::getCpuTemp() const {
    return readValue(ecData(), cpuTempAddress);
}

int Helper::getGpuTemp() const {
    const auto data = ecData();
    return gpuTempAddress < data.size() ? readValue(data, gpuTempAddress) : -1;
}

int Helper::getFan1Speed() const {
    const auto data = ecData();
    const int value = (readValue(data, fan1Address - 1) << 8) | readValue(data, fan1Address);
    return value > 0 ? 480000 / value : value;
}

int Helper::getFan2Speed() const {
    const auto data = ecData();
    if (data.size() <= fan2Address) {
        return -1;
    }
    const int value = (readValue(data, fan2Address - 1) << 8) | readValue(data, fan2Address);
    return value > 0 ? 480000 / value : value;
}

QList<int> Helper::getFan1SpeedSettings() const {
    return readValueList(ecData(), fan1SpeedSettingStartAddress, fanSpeedSettingsCount);
}

QList<int> Helper::getFan2SpeedSettings() const {
    return readValueList(ecData(), fan2SpeedSettingStartAddress, fanSpeedSettingsCount);
}

QList<int> Helper::getFan1TempSettings() const {
    return readValueList(ecData(), fan1TempSettingStartAddress, fanTempSettingsCount);
}

QList<int> Helper::getFan2TempSettings() const {
    return readValueList(ecData(), fan2TempSettingStartAddress, fanTempSettingsCount);
}

int Helper::getKeyboardBacklightMode() const {
    return (readValue(ecData(), keyboardBacklightModeAddress) & keyboardBacklightAutoTurnOffBit) ? 1 : 0;
}

int Helper::getKeyboardBrightness() const {
    return readValue(ecData(), keyboardBacklightAddress) & 0x7F;
}

bool Helper::getUsbPowerShareState() const {
    return readValue(ecData(), usbPowerShareAddress) & usbPowerShareBit;
}

bool Helper::getUsbPowerShareOnBatteryState() const {
    return readValue(ecData(), usbPowerShareAddress) & usbPowerShareOnBatteryBit;
}

bool Helper::getFnMetaSwapState() const {
    return readValue(ecData(), fnMetaSwapAddress) & fnMetaSwapBit;
}

bool Helper::getCoolerBoostState() const {
    return readValue(ecData(), coolerBoostAddress) & coolerBoostBit;
}

int Helper::getUserMode() const {
    const auto data = ecData();
    switch (readValue(data, shiftModeAddress)) {
        case shiftModeTurbo:
            return static_cast<int>(UserMode::Turbo);
        case shiftModePerformance:
            return static_cast<int>(UserMode::Performance);
        case shiftModeBalanced:
            return static_cast<int>(readValue(data, fanModeAddress) == fanModeSilent ? UserMode::Silent : UserMode::Balanced);
        case shiftModeEco:
            return static_cast<int>(UserMode::Eco);
        default:
            return static_cast<int>(UserMode::Unknown);
    }
}

int Helper::getFanMode() const {
    switch (readValue(ecData(), fanModeAddress)) {
        case fanModeAuto:
            return static_cast<int>(FanMode::Auto);
        case fanModeSilent:
            return static_cast<int>(FanMode::Silent);
        case fanModeBasic:
            return static_cast<int>(FanMode::Basic);
        case fanModeAdvanced:
            return static_cast<int>(FanMode::Advanced);
        default:
            return static_cast<int>(FanMode::Unknown);
    }
}

bool Helper::setBatteryThreshold(const int value) {
    if (value < 0 || value > 100) {
        fprintf(stderr, "Battery threshold out of range (0-100)\n");
        return false;
    }
    if (!updateData())
        return false;
    const uint8_t new_value = value | 0x80;
    if (new_value == readValue(ecData(), batteryThresholdAddress))
        return true;
    const bool ok = rw.writeToFile(batteryThresholdAddress, new_value);
    scheduleStatusCheck();
    return ok;
}

bool Helper::setKeyboardBacklightMode(const bool enabled) {
    if (!updateData())
        return false;
    bool changed = false;
    const bool ok = writeBit(rw, keyboardBacklightModeAddress, keyboardBacklightAutoTurnOffBit, enabled, changed);
    if (changed)
        scheduleStatusCheck();
    return ok;
}

bool Helper::toggleKeyboardBacklightMode() {
    if (!updateData()) {
        fprintf(stderr, "Data could not be updated\n");
        return getKeyboardBacklightMode();
    }
    const bool enable = !getKeyboardBacklightMode();
    bool changed = false;
    const bool ok = writeBit(rw, keyboardBacklightModeAddress, keyboardBacklightAutoTurnOffBit, enable, changed);
    scheduleStatusCheck();
    return ok ? enable : !enable;
}

bool Helper::setKeyboardBrightness(const int value) {
    if (value < 0 || value > keyboardBacklightMaxState) {
        fprintf(stderr, "Keyboard brightness out of range (0-3)\n");
        return false;
    }
    if (!updateData())
        return false;
    const uint8_t new_value = keyboardBacklightBaseState | value;
    if (new_value == readValue(ecData(), keyboardBacklightAddress))
        return true;
    const bool ok = rw.writeToFile(keyboardBacklightAddress, new_value);
    scheduleStatusCheck();
    return ok;
}

bool Helper::setUsbPowerShareState(const bool enabled) {
    if (!updateData())
        return false;
    bool changed = false;
    const bool ok = writeBit(rw, usbPowerShareAddress, usbPowerShareBit, enabled, changed);
    if (changed)
        scheduleStatusCheck();
    return ok;
}

bool Helper::setUsbPowerShareOnBatteryState(const bool enabled) {
    if (!updateData())
        return false;
    bool changed = false;
    const bool ok = writeBit(rw, usbPowerShareAddress, usbPowerShareOnBatteryBit, enabled, changed);
    if (changed)
        scheduleStatusCheck();
    return ok;
}

bool Helper::setFnMetaSwapState(const bool enabled) {
    if (!updateData())
        return false;
    bool changed = false;
    const bool ok = writeBit(rw, fnMetaSwapAddress, fnMetaSwapBit, enabled, changed);
    if (changed)
        scheduleStatusCheck();
    return ok;
}

bool Helper::setCoolerBoostState(const bool enabled) {
    if (!updateData())
        return false;
    bool changed = false;
    const bool ok = writeBit(rw, coolerBoostAddress, coolerBoostBit, enabled, changed);
    if (changed)
        scheduleStatusCheck();
    return ok;
}

bool Helper::setTurboMode(const bool enabled) {
    if (!updateData())
        return false;
    const uint8_t current = readValue(ecData(), shiftModeAddress);
    uint8_t new_value;
    if (enabled && current == shiftModePerformance)
        new_value = shiftModeTurbo;
    else if (!enabled && current == shiftModeTurbo)
        new_value = shiftModePerformance;
    else
        return true;
    const bool ok = rw.writeToFile(shiftModeAddress, new_value);
    scheduleStatusCheck();
    return ok;
}

bool Helper::setUserMode(const int mode) {
    uint8_t shiftMode = 0;
    uint8_t fanMode = fanModeAuto;
    switch (static_cast<UserMode>(mode)) {
        case UserMode::Turbo:
            shiftMode = shiftModeTurbo;
            break;
        case UserMode::Performance:
            shiftMode = shiftModePerformance;
            break;
        case UserMode::Balanced:
            shiftMode = shiftModeBalanced;
            break;
        case UserMode::Silent:
            shiftMode = shiftModeBalanced;
            fanMode = fanModeSilent;
            break;
        case UserMode::Eco:
            shiftMode = shiftModeEco;
            fanMode = fanModeSilent;
            break;
        default:
            fprintf(stderr, "Invalid user mode\n");
            return false;
    }
    // Read before writing, so a failing read can not leave the mode half applied.
    if (!updateData())
        return false;
    const bool wasAdvanced = readValue(ecData(), fanModeAddress) == fanModeAdvanced;
    bool ok = rw.writeToFile(shiftModeAddress, shiftMode);
    // The EC may change the fan mode together with the shift mode, so look again if possible.
    const bool isAdvanced = updateData() ? readValue(ecData(), fanModeAddress) == fanModeAdvanced : wasAdvanced;
    if (!isAdvanced)
        ok = rw.writeToFile(fanModeAddress, fanMode) && ok;
    scheduleStatusCheck();
    return ok;
}

bool Helper::setFanSettings(
    const QList<int> &fan1Speed,
    const QList<int> &fan2Speed,
    const QList<int> &fan1Temp,
    const QList<int> &fan2Temp
) {
    // Alle vier Kurven vor dem Schreiben validieren.
    // Compare against the current EC contents, not a cached copy.
    if (!updateData())
        return false;

    // Devices with a single fan have an all-zero fan 2 table. It is left untouched if the caller also
    // sends all zeros; any other fan 2 curve is checked and written, so a zeroed table can be repaired.
    const QList<int> currentFan2 = getFan2SpeedSettings();
    const auto isAllZero = [](const QList<int> &values) {
        return std::all_of(values.cbegin(), values.cend(), [](const int v) { return v == 0; });
    };
    const bool writeFan2 = !(isAllZero(currentFan2) && isAllZero(fan2Speed));

    if (!isSafeCurve(fan1Speed, fan1Temp) || (writeFan2 && !isSafeCurve(fan2Speed, fan2Temp))) {
        fprintf(stderr, "Rejected unsafe or malformed fan curve\n");
        return false;
    }

    // Alle vier Kurven schreiben.
    bool ok = writeSettings(rw, fan1Speed, fanSpeedSettingsCount, fan1SpeedSettingStartAddress);
    ok = writeSettings(rw, fan1Temp, fanTempSettingsCount, fan1TempSettingStartAddress) && ok;
    if (writeFan2) {
        ok = writeSettings(rw, fan2Speed, fanSpeedSettingsCount, fan2SpeedSettingStartAddress) && ok;
        ok = writeSettings(rw, fan2Temp, fanTempSettingsCount, fan2TempSettingStartAddress) && ok;
    }

    // Status nur einmal aktualisieren.
    scheduleStatusCheck();

    return ok;
}

bool Helper::setFanModeAdvanced(const bool enabled) {
    if (!updateData())
        return false;
    const uint8_t current = readValue(ecData(), fanModeAddress);
    uint8_t new_value;
    if (enabled) {
        new_value = fanModeAdvanced;
    } else {
        const UserMode userMode = static_cast<UserMode>(getUserMode());
        new_value = (userMode == UserMode::Silent || userMode == UserMode::Eco) ? fanModeSilent : fanModeAuto;
    }
    if (current == new_value)
        return true;
    if (enabled) {
        // The EC may still hold a curve that setFanSettings would refuse.
        const QList<int> fan2Speed = getFan2SpeedSettings();
        const bool hasFan2 = std::any_of(fan2Speed.cbegin(), fan2Speed.cend(), [](const int v) { return v != 0; });
        if (!isSafeCurve(getFan1SpeedSettings(), getFan1TempSettings()) ||
            (hasFan2 && !isSafeCurve(fan2Speed, getFan2TempSettings()))) {
            fprintf(stderr, "Refused to activate the unsafe fan curve in the EC\n");
            return false;
        }
    }
    const bool ok = rw.writeToFile(fanModeAddress, new_value);
    scheduleStatusCheck();
    return ok;
}

bool Helper::isEcModuleLoaded() const {
    const bool isAcpiEc = rw.isAcpiEc();
    if (rw.useAcpiEc()) {
        if (!isAcpiEc)
            fprintf(stderr, "%s\n", qPrintable("The acpi_ec kernel module is loaded"));
        return true;
    }
    const bool isEcSys = rw.isEcSys();
    if (rw.useEcSys()) {
        if (!isEcSys)
            fprintf(stderr, "%s\n", qPrintable("The ec_sys kernel module is loaded"));
        return true;
    }
    rw.clear(); // so this is reported once, not on every read
    if (isAcpiEc || isEcSys)
        fprintf(stderr, "%s\n", qPrintable("The acpi_ec and ec_sys kernel module are not loaded"));
    return false;
}

bool Helper::isAcpiEc() const {
    return rw.isAcpiEc();
}

bool Helper::isEcSys() const {
    return rw.isEcSys();
}

bool Helper::loadEcModule() {
    // acpi_ec takes precedence, so ec_sys is only needed as a fallback.
    if (rw.useAcpiEc())
        return isEcModuleLoaded();

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start("/usr/sbin/modprobe", QStringList() << "ec_sys" << "write_support=1");
    if (!process.waitForFinished(10000)) {
        fprintf(stderr, "modprobe ec_sys timed out\n");
        process.kill();
        process.waitForFinished(1000);
    } else if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        fprintf(stderr, "modprobe ec_sys failed with exit code %d\n", process.exitCode());
    }
    const QByteArray output = process.readAllStandardOutput();
    if (!output.isEmpty())
        fprintf(stderr, "%s", output.constData());
    return isEcModuleLoaded();
}

void Helper::startMonitoring() {
    idleTimer.start();
    if (statusTimer)
        return;

    statusTimer = new QTimer(this);
    statusTimer->setInterval(500);

    connect(statusTimer, &QTimer::timeout,
            this, &Helper::checkStatusChanges);

    statusTimer->start();

    // Sends the current state right away, the app may still be waiting for it. If this read fails,
    // the timer retries.
    lastMetrics.clear();
    lastConfiguration.clear();
    checkStatusChanges();
}

void Helper::stopMonitoring() {
    if (!statusTimer)
        return;
    
    statusTimer->stop();
    statusTimer->deleteLater();
    statusTimer = nullptr;
}

// Runs after the current D-Bus call has returned, so the caller does not wait for another EC read.
void Helper::scheduleStatusCheck() {
    QTimer::singleShot(0, this, &Helper::checkStatusChanges);
}

void Helper::checkStatusChanges() {
    if (!readEcData())
        return;

    const QVariantMap metrics = getMetricsSnapshot();
    const QVariantMap configuration = getConfigurationSnapshot();

    if (metrics != lastMetrics) {
        lastMetrics = metrics;
        emit MetricsChanged(metrics);
    }

    if (configuration != lastConfiguration) {
        lastConfiguration = configuration;
        emit ConfigurationChanged(configuration);
    }
}

int main(int argc, char *argv[]) {
    QCoreApplication a(argc, argv);

    QObject obj;
    auto *helper = new Helper(&obj);

    QObject::connect(&a, &QCoreApplication::aboutToQuit, helper, &Helper::aboutToQuit);

    if (!QDBusConnection::systemBus().registerObject("/", &obj, QDBusConnection::ExportAdaptors)) {
        fprintf(stderr, "%s\n", qPrintable(QDBusConnection::systemBus().lastError().message()));
        return 1;
    }

    if (!QDBusConnection::systemBus().registerService(SERVICE_NAME)) {
        fprintf(stderr, "%s\n", qPrintable(QDBusConnection::systemBus().lastError().message()));
        return 1;
    }

    //helper->startMonitoring();
    if (!helper->loadEcModule()) {
        fprintf(stderr, "%s\n", "Could not load the EC module");
        return 1;
    }

    return QCoreApplication::exec();
}
