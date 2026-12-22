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

#include "mainwindow.h"

#include "./ui_mainwindow.h"
#include "settings.h"
#include "fancurvewidget.h"
#include "helper/service.h"

#include <QMessageBox>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QTimer>

#include <cmath>

Operate operate;
PowerMonitor powerMonitor;

bool isActive = false;
bool unsupportedEc = false;
bool isRepairingFanCurve = false; // advanced mode was refused, the curve stays editable
bool isUpdateDataError = false;

MainWindow::MainWindow(QWidget *parent)
        : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);

    updateLinkRowHeights();
    createFanCurves();
    updateConnectorColor();

    connect(&operate, &Operate::metricsUpdated,
            this, &MainWindow::updateMetrics);

    connect(&operate, &Operate::configurationUpdated,
            this, [this]() {
        if (!isActive) {
            // The EC data was not available at startup.
            if (unsupportedEc || !operate.updateEcData() || !isEcSupported())
                return;
            setTabsEnabled(true);
            isActive = true; // first, so this can not run twice
            loadConfigs();
            updateMetrics();
        }

        updateConfiguration();
    });

    connect(&operate, &Operate::settingFailed, this, &MainWindow::restoreControls);
    // Queued: a modal dialog must not hold up the caller.
    connect(&operate, &Operate::fanCurveFailed, this, [this] {
        if (operate.hasUnrestoredFanSettings() && !ui->fanSpeedResetButton->isEnabled())
            updateFanSpeedSettings();
        if (operate.getFanMode() != FanMode::Advanced) {
            isRepairingFanCurve = true;
            ui->fanControlTabWidget->setEnabled(true);
            checkFanSettingsChanged();
        }
        showFanCurveError();
    }, Qt::QueuedConnection);

    connect(ui->advancedFanControlCheckBox, &QCheckBox::toggled, this, &MainWindow::setFanModeAdvanced);

    connect(ui->fan1Speed1Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed1SpinBox->setValue(ui->fan1Speed1Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed1SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed1Slider->setValue(ui->fan1Speed1SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed2Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed2SpinBox->setValue(ui->fan1Speed2Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed2SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed2Slider->setValue(ui->fan1Speed2SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed3Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed3SpinBox->setValue(ui->fan1Speed3Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed3SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed3Slider->setValue(ui->fan1Speed3SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed4Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed4SpinBox->setValue(ui->fan1Speed4Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed4SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed4Slider->setValue(ui->fan1Speed4SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed5Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed5SpinBox->setValue(ui->fan1Speed5Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed5SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed5Slider->setValue(ui->fan1Speed5SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed6Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed6SpinBox->setValue(ui->fan1Speed6Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed6SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed6Slider->setValue(ui->fan1Speed6SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed7Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan1Speed7SpinBox->setValue(ui->fan1Speed7Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed7SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed7Slider->setValue(ui->fan1Speed7SpinBox->value());
        checkFanSettingsChanged();
    });

    connect(ui->fan1Speed2TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan1Speed1TempLabel->setText(QString("< %1 °C").arg(ui->fan1Speed2TempSpinBox->value()));
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed3TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed4TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed5TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed6TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan1Speed7TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });

    connect(ui->fan2Speed1Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed1SpinBox->setValue(ui->fan2Speed1Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed1SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed1Slider->setValue(ui->fan2Speed1SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed2Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed2SpinBox->setValue(ui->fan2Speed2Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed2SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed2Slider->setValue(ui->fan2Speed2SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed3Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed3SpinBox->setValue(ui->fan2Speed3Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed3SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed3Slider->setValue(ui->fan2Speed3SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed4Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed4SpinBox->setValue(ui->fan2Speed4Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed4SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed4Slider->setValue(ui->fan2Speed4SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed5Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed5SpinBox->setValue(ui->fan2Speed5Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed5SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed5Slider->setValue(ui->fan2Speed5SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed6Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed6SpinBox->setValue(ui->fan2Speed6Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed6SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed6Slider->setValue(ui->fan2Speed6SpinBox->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed7Slider, &QSlider::valueChanged, this, [this]() {
        ui->fan2Speed7SpinBox->setValue(ui->fan2Speed7Slider->value());
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed7SpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed7Slider->setValue(ui->fan2Speed7SpinBox->value());
        checkFanSettingsChanged();
    });

    connect(ui->fan2Speed2TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        ui->fan2Speed1TempLabel->setText(QString("< %1 °C").arg(ui->fan2Speed2TempSpinBox->value()));
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed3TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed4TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed5TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed6TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });
    connect(ui->fan2Speed7TempSpinBox, &QSpinBox::textChanged, this, [this]() {
        checkFanSettingsChanged();
    });

    connect(ui->fanSpeedResetButton, &QPushButton::clicked, this, &MainWindow::updateFanSpeedSettings);
    connect(ui->fanSpeedApplyButton, &QPushButton::clicked, this, &MainWindow::setFanSpeedSettings);
    connect(&powerMonitor, &PowerMonitor::currentChargerState, this, &MainWindow::on_ChargerStateChange);
    connect(&powerMonitor, &PowerMonitor::currentPowerProfile, this, &MainWindow::on_PowerProfileChange);

    connect(qApp, &QGuiApplication::saveStateRequest, this, &MainWindow::saveStateRequest);

    MainWindow::setWindowIcon(QIcon(":/images/AppIcon"));
    if (Settings::isValueExist("MainWindow/Width") && Settings::isValueExist("MainWindow/Height"))
        MainWindow::resize(Settings::getValue("MainWindow/Width").toInt(), Settings::getValue("MainWindow/Height").toInt());

    createTrayIcon();

    ui->tabWidget->tabBar()->setExpanding(true);
    // Disable debug tab
    ui->tabWidget->setTabVisible(5, false);
    setTabsEnabled(false);

    // The helper loads the EC module itself and exits if that fails.
    const bool hasEcData = operate.updateEcData();
    if (!hasEcData || !operate.isEcModuleLoaded())
        QMessageBox::critical(nullptr, this->windowTitle(), tr("The ec_sys module could not be detected, it is required to control the embedded controller."));

    if (hasEcData) {
        if (!isEcSupported())
            return;

        setTabsEnabled(true);
        isActive = true;

        loadConfigs();
        updateMetrics();
        updateConfiguration();
    }

    // Timer to detect sleep and reapply Advanced Mode Fan if necessary
    connect(&timerSleepWatcher, &QTimer::timeout, this, &MainWindow::timerSleepTimeout);
    timerSleepWatcher.setInterval(10 * 1000);
    timerSleepWatcher.start();

    ui->QtVersionValue->setText(QT_VERSION_STR);
    ui->versionValueLabel->setText(MControlCenter_VERSION);
    loadSettings();
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::loadSettings() const {
    ui->smoothFanCurveCheckBox->setChecked(Settings::getValue("Settings/SmoothFanCurve").toBool());
    on_autoAcDcProfilesGroupBox_clicked(Settings::getValue("Settings/autoAcDcProfilesState").toBool());
    if (!Settings::isValueExist("Settings/UserModeOnBattery")) {
        Settings::setValue("Settings/UserModeOnBattery", ui->userModeOnBatteryComboBox->currentIndex());
    }
    ui->userModeOnBatteryComboBox->setCurrentIndex(Settings::getValue("Settings/UserModeOnBattery").toInt());
    if (!Settings::isValueExist("Settings/UserModeOnCharger")) {
        Settings::setValue("Settings/UserModeOnCharger", ui->userModeOnChargerComboBox->currentIndex());
    }
    ui->userModeOnChargerComboBox->setCurrentIndex(Settings::getValue("Settings/UserModeOnCharger").toInt());
    on_autoPPDCheckBox_clicked(Settings::getValue("Settings/autoPPDstate").toBool());

    // init the custom battery threshold
    if (!Settings::isValueExist("Settings/CustomBatteryThreshold")) {
        Settings::setValue("Settings/CustomBatteryThreshold", 50);
    }
    ui->customBatteryThresholdSpinBox->setValue(Settings::getValue("Settings/CustomBatteryThreshold").toInt());
    shownBatteryThreshold = 0; // so a limit set outside the app is put into the field again
    setCustomBatteryTrayLabel(ui->customBatteryThresholdSpinBox->value());
    if (!Settings::isValueExist("Settings/BatteryThresholdSetting")) {
        switch (operate.getBatteryThreshold()) {
            case 0:
            case 100:
                Settings::setValue("Settings/BatteryThresholdSetting", 0);
                break;
            case 80:
                Settings::setValue("Settings/BatteryThresholdSetting", 1);
                break;
            case 60:
                Settings::setValue("Settings/BatteryThresholdSetting", 2);
                break;
            default:
                Settings::setValue("Settings/BatteryThresholdSetting", 3);
                break;
        }
    }

    if (!Settings::isValueExist("Settings/TurboMode")) {
        Settings::setValue("Settings/TurboMode", false);
    }

    updateBatteryThreshold(operate.getBatteryThreshold());
}

void MainWindow::setUpdateDataError(const bool error) {
    isUpdateDataError = error;
}

void MainWindow::setTabsEnabled(const bool enabled) const {
    ui->overviewTab->setEnabled(enabled);
    ui->modeFormWidget->setEnabled(enabled);
    ui->batteryTab->setEnabled(enabled);
    ui->fanControlTab->setEnabled(enabled);
    ui->keyboardTab->setEnabled(enabled);
    ui->debugTab->setEnabled(enabled);

    if (modeTrayMenu)
        modeTrayMenu->setEnabled(enabled);
    if (fanTrayMenu)
        fanTrayMenu->setEnabled(enabled);
    if (batteryTrayMenu)
        batteryTrayMenu->setEnabled(enabled);
    if (keyboardTrayMenu)
        keyboardTrayMenu->setEnabled(enabled);
    if (miscTrayMenu)
        miscTrayMenu->setEnabled(enabled);
}

void MainWindow::updateMetrics() const
{
    if (!isActive)
        return;

    updateBatteryCharge();
    updatePenCharge();
    updateChargingStatus();

    updateCpuTemp();
    updateGpuTemp();

    updateFan1Speed();
    updateFan2Speed();
}

void MainWindow::updateConfiguration() const
{
    if (!isActive)
        return;

    updateUserMode(operate.getUserMode());
    updateFanMode();

    updateCoolerBoostState(operate.getCoolerBoostState());
    updateBatteryThreshold(operate.getBatteryThreshold());

    // Also while the curves are not redrawn, the mode may have changed.
    showFanModeAdvanced(operate.getFanMode() == FanMode::Advanced);

    // Preserve locally edited fan curves while they are not yet applied.
    if (ui->fanSpeedResetButton->isEnabled())
        checkFanSettingsChanged();

    if (!ui->fanSpeedResetButton->isEnabled())
        updateFanSpeedSettings();

    updateKeyboardBacklightMode(operate.getKeyboardBacklightMode());
    updateKeyboardBrightness(operate.getKeyboardBrightness());

    updateUsbPowerShareState(operate.getUsbPowerShareState());
    updateUsbPowerShareOnBatteryState(operate.getUsbPowerShareOnBatteryState());

    updateTurboMode(operate.getTurboMode());
    updateFnMetaSwapState(operate.getFnMetaSwapState());
}

void MainWindow::restoreControls() const {
    if (!isActive)
        return;

    updateConfiguration();

    const bool advanced = operate.getFanMode() == FanMode::Advanced;
    showFanModeAdvanced(advanced);
    if (advanced) {
        checkFanSettingsChanged();
    } else if (!isRepairingFanCurve) { // else the next report would redraw over the edits
        ui->fanSpeedResetButton->setEnabled(false);
        ui->fanSpeedApplyButton->setEnabled(false);
    }
}

// Blocked, so that only the user's own clicks send a command to the helper.
void MainWindow::showFanModeAdvanced(const bool advanced) const {
    if (advanced)
        isRepairingFanCurve = false;
    const QSignalBlocker blocker(ui->advancedFanControlCheckBox);
    ui->advancedFanControlCheckBox->setChecked(advanced);
    ui->fanControlTabWidget->setEnabled(advanced || isRepairingFanCurve);
}

bool MainWindow::isEcSupported() {
    if (operate.getEcVersion() == "2622EMS1.112")
        return true;

    unsupportedEc = true; // first, the dialog below processes further signals
    QMessageBox::critical(
        nullptr,
        this->windowTitle(),
        tr("The EC version '") + operate.getEcVersion() +
        tr("' is not supported.")
    );
    return false;
}

void MainWindow::loadConfigs() const {
    ui->ecVersionValueLabel->setText(operate.getEcVersion());
    ui->ecBuildValueLabel->setText(operate.getEcBuild());
    ui->modelNameValueLabel->setText(operate.getModelName());
    if (operate.isAcpiEc()) {
        ui->EcBackendStatusLabel->setText(tr("acpi_ec"));
    } else if (operate.isEcSys()) {
        ui->EcBackendStatusLabel->setText(tr("ec_sys"));
    } else {
        ui->EcBackendStatusLabel->setText(
            tr("Failed to load both acpi_ec/ec_sys")
        );
    }

    operate.loadSettings();
    updateUserMode(operate.getUserMode());
    updateCoolerBoostState(operate.getCoolerBoostState());

    updateBatteryThreshold(operate.getBatteryThreshold());

    updateFanSpeedSettings();

    updateKeyboardBacklightMode(operate.getKeyboardBacklightMode());

    updateKeyboardBrightness(operate.getKeyboardBrightness());

    updateUsbPowerShareState(operate.getUsbPowerShareState());
    updateUsbPowerShareOnBatteryState(operate.getUsbPowerShareOnBatteryState());

    updateTurboMode(operate.getTurboMode());

    updateFnMetaSwapState(operate.getFnMetaSwapState());
}

void MainWindow::showFanCurveError() const {
    QMessageBox::warning(
        nullptr,
        this->windowTitle(),
        tr("The fan curve could not be applied. The helper may be unreachable, writing to the embedded "
           "controller may have failed, or the curve was rejected: temperatures must not decrease, and at "
           "%1 °C and above the fan speed must be at least %2.").arg(fanGuardTemp).arg(fanGuardMinSpeed));
}

QString MainWindow::intToQString(const int value) const {
    if (value < 0)
        return "-";
    return QString::number(value);
}

void MainWindow::updateBatteryCharge() const {
    ui->batteryChargeValueLabel->setText(intToQString(operate.getBatteryCharge()) + " %");
}

void MainWindow::updatePenCharge() const {
    uint8_t penChargeValue = 0;
    bool hasCharge = false;
    QFile presenceFile("/sys/class/power_supply/hid-0018:04F3:4516.0002-battery-7/present");
    QFile capacityFile("/sys/class/power_supply/hid-0018:04F3:4516.0002-battery-7/capacity");
    if (!presenceFile.open(QIODevice::ReadOnly) || presenceFile.readAll().toInt() == 0) {
        goto hide;
    }
    if (capacityFile.open(QIODevice::ReadOnly)) {
        penChargeValue = capacityFile.readAll().trimmed().toUInt(&hasCharge);
    }
    if (hasCharge) {
        ui->penChargeLabel->setVisible(true);
        ui->penChargeValueLabel->setVisible(true);
        ui->penChargeValueLabel->setText(intToQString(penChargeValue) + " %");
        return;
    }
hide:
    ui->penChargeLabel->setVisible(false);
    ui->penChargeValueLabel->setVisible(false);
}

void MainWindow::updateBatteryThreshold(uint8_t batteryThreshold) const {
    int choice = Settings::getValue("Settings/BatteryThresholdSetting").toInt();
    const int expected = choice == 0 ? 100 : choice == 1 ? 80 : choice == 2 ? 60
            : Settings::getValue("Settings/CustomBatteryThreshold").toInt();
    if (batteryThreshold == 0) // not read yet, or never set
        batteryThreshold = expected;
    else if (batteryThreshold != expected) { // changed from outside the app, show what is set
        choice = batteryThreshold == 100 ? 0 : batteryThreshold == 80 ? 1 : batteryThreshold == 60 ? 2 : 3;
        // Only when the value is new, so later updates do not undo what is being typed.
        if (choice == 3 && batteryThreshold != shownBatteryThreshold)
            ui->customBatteryThresholdSpinBox->setValue(batteryThreshold);
    }
    shownBatteryThreshold = batteryThreshold;

    switch (choice) {
        case 0:
            ui->bestMobilityRadioButton->setChecked(true);
            batteryThreshold = 100;
            bestMobilityAction->setChecked(true);
            break;
        case 1:
            ui->balancedBatteryRadioButton->setChecked(true);
            balancedBatteryAction->setChecked(true);
            break;
        case 2:
            ui->bestBatteryRadioButton->setChecked(true);
            bestBatteryAction->setChecked(true);
            break;
        default:
            ui->customBatteryThresholdRadioButton->setChecked(true);
            ui->customBatteryApplyButton->setEnabled(
                    batteryThreshold != ui->customBatteryThresholdSpinBox->value());
            customBatteryAction->setChecked(true);
            break;
    }

    ui->customBatteryThresholdSpinBox->setEnabled(ui->customBatteryThresholdRadioButton->isChecked());
    if (!ui->customBatteryThresholdRadioButton->isChecked())
        ui->customBatteryApplyButton->setEnabled(false);

    ui->batteryThresholdValueLabel->setText(QString::number(batteryThreshold) + " %");
}

void MainWindow::updateChargingStatus() const {
    QString chargingStatus;
    switch (operate.getChargingStatus()) {
        case ChargingState::NotCharging:
            chargingStatus = tr("Not charging");
            break;
        case ChargingState::Charging:
            chargingStatus = tr("Charging");
            break;
        case ChargingState::FullyCharged:
            chargingStatus = tr("Fully charged");
            break;
        case ChargingState::Discharging:
        case ChargingState::battery_fully_charged_no_power:
            chargingStatus = tr("Discharging");
            break;
        default:
            chargingStatus = tr("Unknown");
            break;
    }
    ui->chargingStatusValueLabel->setText(chargingStatus);
}

void MainWindow::updateCpuTemp() const {
    ui->cpuTempValueLabel->setText(intToQString(operate.getCpuTemp()) + " °C");
}

void MainWindow::updateGpuTemp() const {
    const std::optional<uint8_t> temp = operate.getGpuTemp();
    if (!temp.has_value() || temp.value() <= 0) {
        ui->gpuTempValueLabel->setVisible(false);
        ui->gpuTempLabel->setVisible(false);
    } else {
        ui->gpuTempValueLabel->setVisible(true);
        ui->gpuTempLabel->setVisible(true);
        ui->gpuTempValueLabel->setText(intToQString(temp.value()) + " °C");
    }
}

void MainWindow::updateFan1Speed() const {
    const int speed = operate.getFan1Speed();
    if (speed > 0)
        ui->fan1ValueLabel->setText(intToQString(speed) + " " + tr("rpm"));
    else
        ui->fan1ValueLabel->setText(tr("OFF"));
}

void MainWindow::updateFan2Speed() const {
    const std::optional<int> speed = operate.getFan2Speed();
    if (speed.has_value()) {
        ui->fan2ValueLabel->setVisible(true);
        ui->fan2Label->setVisible(true);
        ui->fanControlTabWidget->setTabEnabled(1, true);
        if (speed.value() > 0)
            ui->fan2ValueLabel->setText(intToQString(speed.value()) + " " + tr("rpm"));
        else
            ui->fan2ValueLabel->setText(tr("OFF"));
    } else {
        ui->fan2ValueLabel->setVisible(false);
        ui->fan2Label->setVisible(false);
        ui->fanControlTabWidget->setTabEnabled(1, false);
    }
}

void MainWindow::updateKeyboardBacklightMode(const uint8_t &index) const {
    const QSignalBlocker blocker(ui->keyboardBacklightModeComboBox);
    ui->keyboardBacklightModeComboBox->setCurrentIndex(index);
    if (index == 0) {
        keyboardAlwaysOn->setChecked(true);
    } else if (index == 1) {
        keyboardAutoOff->setChecked(true);
    }
}

void MainWindow::updateKeyboardBrightness(const uint8_t &brightness) const {
    const QSignalBlocker blocker(ui->keyboardBrightnessSlider);
    ui->keyboardBrightnessSlider->setSliderPosition(brightness);
}

void MainWindow::updateUsbPowerShareState(const bool &state) const {
    ui->usbPowerShareCheckBox->setChecked(state);
    usbPowerShareTrayAction->setChecked(state);
}

void MainWindow::updateUsbPowerShareOnBatteryState(const bool &state) const {
    ui->usbPowerShareOnBatteryCheckBox->setChecked(state);
    usbPowerShareOnBatteryTrayAction->setChecked(state);
}

void MainWindow::updateTurboMode(const bool &state) const {
    ui->turboModeCheckBox->setChecked(state);
    turboMode->setChecked(state);

    const QString label = state ? "Maximum\nPerformance" : "Performance";
    const QString description = state ?
            "Maximum performance at the cost of heat and increased power consumption" :
            "Full performance at the cost of heat and increased power consumption";
    ui->performanceModeRadioButton->setText(label);
    performanceMode->setText(label);
    ui->userModeOnChargerComboBox->setItemText(0, label);
    ui->userModeOnBatteryComboBox->setItemText(0, label);
    ui->performanceModeDescription->setText(description);
}

void MainWindow::updateFnMetaSwapState(const bool &state) const {
    ui->fnMetaSwapCheckBox->setChecked(state);
    fnMetaSwapTrayAction->setChecked(state);
}

void MainWindow::updateCoolerBoostState(const bool &state) const {
    ui->coolerBoostCheckBox->setChecked(state);
    coolerBoostAction->setChecked(state);
}

void MainWindow::updateUserMode(const UserMode &userMode) const {
    switch (userMode) {
        case UserMode::Turbo:
        case UserMode::Performance:
            ui->performanceModeRadioButton->setChecked(true);
            performanceMode->setChecked(true);
            break;

        case UserMode::Balanced:
            ui->balancedModeRadioButton->setChecked(true);
            balancedMode->setChecked(true);
            break;

        case UserMode::Silent:
            ui->silentModeRadioButton->setChecked(true);
            silentMode->setChecked(true);
            break;

        case UserMode::Eco:
            ui->ecoSilentModeRadioButton->setChecked(true);
            ecoSilentMode->setChecked(true);
            break;

        case UserMode::Unknown:
        default:
            ui->ecoSilentModeRadioButton->setChecked(false);
            ui->silentModeRadioButton->setChecked(false);
            ui->balancedModeRadioButton->setChecked(false);
            ui->performanceModeRadioButton->setChecked(false);
            break;
    }
}

static inline const char* getFanModeString() {
    if (operate.getCoolerBoostState())
        return "Turbotastic";
    switch (operate.getFanMode()) {
        case FanMode::Auto:
            return "Auto";
        case FanMode::Silent:
            return "Silent";
        case FanMode::Basic:
            return "Basic";
        case FanMode::Advanced:
            return "Advanced";
        default:
            return "Unknown";
    }
}

void MainWindow::updateFanMode() const {
    ui->fanModeValueLabel->setText(tr(getFanModeString()));
}

void MainWindow::updateFanSpeedSettings() const {
    showFanModeAdvanced(operate.getFanMode() == FanMode::Advanced);

    // Stored curves instead of the device's while restoring them is unfinished, also on Reset,
    // so that applying keeps them.
    const QVector fan1SpeedSettings =
            operate.getFanCurveToEdit("Settings/fan1SpeedSettings", operate.getFan1SpeedSettings());
    const QVector fan1TempSettings =
            operate.getFanCurveToEdit("Settings/fan1TempSettings", operate.getFan1TempSettings());
    const QVector fan2SpeedSettings =
            operate.getFanCurveToEdit("Settings/fan2SpeedSettings", operate.getFan2SpeedSettings());
    const QVector fan2TempSettings =
            operate.getFanCurveToEdit("Settings/fan2TempSettings", operate.getFan2TempSettings());

    if (fan1SpeedSettings.size() != 7 ||
        fan2SpeedSettings.size() != 7 ||
        fan1TempSettings.size() != 6 ||
        fan2TempSettings.size() != 6) {
        qWarning() << "Invalid fan settings received";
        return;
    }

    ui->fan1Speed1Slider->setValue(fan1SpeedSettings[0]);
    ui->fan1Speed2Slider->setValue(fan1SpeedSettings[1]);
    ui->fan1Speed3Slider->setValue(fan1SpeedSettings[2]);
    ui->fan1Speed4Slider->setValue(fan1SpeedSettings[3]);
    ui->fan1Speed5Slider->setValue(fan1SpeedSettings[4]);
    ui->fan1Speed6Slider->setValue(fan1SpeedSettings[5]);
    ui->fan1Speed7Slider->setValue(fan1SpeedSettings[6]);

    ui->fan1Speed1TempLabel->setText(QString("< %1 °C").arg(fan1TempSettings[0]));
    ui->fan1Speed2TempSpinBox->setValue(fan1TempSettings[0]);
    ui->fan1Speed3TempSpinBox->setValue(fan1TempSettings[1]);
    ui->fan1Speed4TempSpinBox->setValue(fan1TempSettings[2]);
    ui->fan1Speed5TempSpinBox->setValue(fan1TempSettings[3]);
    ui->fan1Speed6TempSpinBox->setValue(fan1TempSettings[4]);
    ui->fan1Speed7TempSpinBox->setValue(fan1TempSettings[5]);

    ui->fan2Speed1Slider->setValue(fan2SpeedSettings[0]);
    ui->fan2Speed2Slider->setValue(fan2SpeedSettings[1]);
    ui->fan2Speed3Slider->setValue(fan2SpeedSettings[2]);
    ui->fan2Speed4Slider->setValue(fan2SpeedSettings[3]);
    ui->fan2Speed5Slider->setValue(fan2SpeedSettings[4]);
    ui->fan2Speed6Slider->setValue(fan2SpeedSettings[5]);
    ui->fan2Speed7Slider->setValue(fan2SpeedSettings[6]);

    ui->fan2Speed1TempLabel->setText(QString("< %1 °C").arg(fan2TempSettings[0]));
    ui->fan2Speed2TempSpinBox->setValue(fan2TempSettings[0]);
    ui->fan2Speed3TempSpinBox->setValue(fan2TempSettings[1]);
    ui->fan2Speed4TempSpinBox->setValue(fan2TempSettings[2]);
    ui->fan2Speed5TempSpinBox->setValue(fan2TempSettings[3]);
    ui->fan2Speed6TempSpinBox->setValue(fan2TempSettings[4]);
    ui->fan2Speed7TempSpinBox->setValue(fan2TempSettings[5]);

    checkFanSettingsChanged();
}

// Remembers the choice right away, so the UI shows it, and takes it back if the helper does not confirm.
void MainWindow::selectBatteryThreshold(const uint8_t value, const BatteryThreshold choice) const {
    // Stored right away, as the controls are drawn from it. The last confirmed values are kept for a failure.
    if (pendingThresholdWrites++ == 0) {
        confirmedThresholdChoice = Settings::getValue("Settings/BatteryThresholdSetting");
        confirmedCustomThreshold = Settings::getValue("Settings/CustomBatteryThreshold");
    }
    Settings::setValue("Settings/BatteryThresholdSetting", choice);
    if (choice == BatteryThreshold::Custom)
        Settings::setValue("Settings/CustomBatteryThreshold", value);

    operate.setBatteryThreshold(value, [this, choice, value] {
        confirmedThresholdChoice = static_cast<int>(choice);
        if (choice == BatteryThreshold::Custom) // only its own write confirms the custom value
            confirmedCustomThreshold = value;
        finishThresholdWrite();
    }, [this] {
        finishThresholdWrite();
        if (!isActive) // restoreControls does not redraw then
            updateBatteryThreshold(operate.getBatteryThreshold());
    });
}

// Once all writes are answered, only what the helper confirmed stays stored.
void MainWindow::finishThresholdWrite() const {
    if (--pendingThresholdWrites > 0)
        return;
    Settings::setValue("Settings/BatteryThresholdSetting", confirmedThresholdChoice);
    if (Settings::getValue("Settings/CustomBatteryThreshold").toInt() == confirmedCustomThreshold.toInt())
        return;
    Settings::setValue("Settings/CustomBatteryThreshold", confirmedCustomThreshold);
    // The rejected value must not stay in the field, the next click would apply it.
    ui->customBatteryThresholdSpinBox->setValue(confirmedCustomThreshold.toInt());
    shownBatteryThreshold = 0;
}

void MainWindow::setBestMobility() const {
    selectBatteryThreshold(100, BatteryThreshold::Mobility);
    updateBatteryThreshold(100);
}

void MainWindow::setBalancedBattery() const {
    selectBatteryThreshold(80, BatteryThreshold::Balanced);
    updateBatteryThreshold(80);
}

void MainWindow::setBestBattery() const {
    selectBatteryThreshold(60, BatteryThreshold::BestBattery);
    updateBatteryThreshold(60);
}

void MainWindow::setCustomBattery() const {
    // What the spin box shows, which may be a value set outside the app.
    const uint8_t battery_threshold = ui->customBatteryThresholdSpinBox->value();
    selectBatteryThreshold(battery_threshold, BatteryThreshold::Custom);
    updateBatteryThreshold(battery_threshold);
}

void MainWindow::setCustomBatteryTrayLabel(const uint8_t value) const {
    customBatteryAction->setText(ui->customBatteryThresholdRadioButton->text() + " (" + intToQString(value) + "%)");
}

void MainWindow::setPerformanceMode() const {
    if (operate.getTurboMode()) {
        operate.setUserMode(UserMode::Turbo);
    } else {
        operate.setUserMode(UserMode::Performance);
    }
    updateUserMode(UserMode::Performance);
}

void MainWindow::setBalancedMode() const {
    operate.setUserMode(UserMode::Balanced);
    updateUserMode(UserMode::Balanced);
}

void MainWindow::setSilentMode() const {
    operate.setUserMode(UserMode::Silent);
    updateUserMode(UserMode::Silent);
}

void MainWindow::setEcoSilentMode() const {
    operate.setUserMode(UserMode::Eco);
    updateUserMode(UserMode::Eco);
}

void MainWindow::setCoolerBoostState(const bool enabled) const {
    operate.setCoolerBoostState(enabled);
    updateCoolerBoostState(enabled);
}

void MainWindow::setKeyboardAlwaysOn() const {
    operate.setKeyboardBacklightMode(0);
    updateKeyboardBacklightMode(0);
}

void MainWindow::setKeyboardAutoOff() const {
    operate.setKeyboardBacklightMode(1);
    updateKeyboardBacklightMode(1);
}

QVector<int> MainWindow::getFan1SpeedValues() const {
    QVector<int> fan1SpeedSettings;

    fan1SpeedSettings.push_back(ui->fan1Speed1Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed2Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed3Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed4Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed5Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed6Slider->value());
    fan1SpeedSettings.push_back(ui->fan1Speed7Slider->value());

    return fan1SpeedSettings;
}

QVector<int> MainWindow::getFan2SpeedValues() const {
    QVector<int> fan2SpeedSettings;

    fan2SpeedSettings.push_back(ui->fan2Speed1Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed2Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed3Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed4Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed5Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed6Slider->value());
    fan2SpeedSettings.push_back(ui->fan2Speed7Slider->value());

    return fan2SpeedSettings;
}

QVector<int> MainWindow::getFan1TempValues() const {
    QVector<int> fan1TempSettings;

    fan1TempSettings.push_back(ui->fan1Speed2TempSpinBox->value());
    fan1TempSettings.push_back(ui->fan1Speed3TempSpinBox->value());
    fan1TempSettings.push_back(ui->fan1Speed4TempSpinBox->value());
    fan1TempSettings.push_back(ui->fan1Speed5TempSpinBox->value());
    fan1TempSettings.push_back(ui->fan1Speed6TempSpinBox->value());
    fan1TempSettings.push_back(ui->fan1Speed7TempSpinBox->value());

    return fan1TempSettings;
}

QVector<int> MainWindow::getFan2TempValues() const {
    QVector<int> fan2TempSettings;

    fan2TempSettings.push_back(ui->fan2Speed2TempSpinBox->value());
    fan2TempSettings.push_back(ui->fan2Speed3TempSpinBox->value());
    fan2TempSettings.push_back(ui->fan2Speed4TempSpinBox->value());
    fan2TempSettings.push_back(ui->fan2Speed5TempSpinBox->value());
    fan2TempSettings.push_back(ui->fan2Speed6TempSpinBox->value());
    fan2TempSettings.push_back(ui->fan2Speed7TempSpinBox->value());

    return fan2TempSettings;
}

void MainWindow::setFanSpeedSettings() const {
    const bool applied = operate.setFanSettings(
        getFan1SpeedValues(),
        getFan2SpeedValues(),
        getFan1TempValues(),
        getFan2TempValues()
    );

    // Keep the edited values on failure, so they can be corrected.
    if (applied) {
        // A repaired curve switches the mode on again, which was held back because of it.
        const bool switchOn = isRepairingFanCurve && Settings::getValue("Settings/fanModeAdvanced").toBool();
        isRepairingFanCurve = false;
        showFanModeAdvanced(switchOn || operate.getFanMode() == FanMode::Advanced);
        if (switchOn)
            setFanModeAdvanced(true);
        // The sliders already show the applied curve, the helper's report redraws the rest.
        checkFanSettingsChanged();
    } else
        showFanCurveError();
}

void MainWindow::setFanModeAdvanced(const bool enabled) const {
    isRepairingFanCurve = false;
    std::function<void()> onFailure;
    if (enabled) {
        onFailure = [this]() {
            // Deferred until the controls are restored. The curve stays editable, as it may be the reason.
            QTimer::singleShot(0, this, [this]() {
                isRepairingFanCurve = true;
                ui->fanControlTabWidget->setEnabled(true);
                checkFanSettingsChanged();
                showFanCurveError();
            });
        };
    }
    operate.setFanModeAdvanced(enabled, std::move(onFailure));
    ui->fanControlTabWidget->setEnabled(enabled);
    ui->fanSpeedResetButton->setEnabled(enabled);
    ui->fanSpeedApplyButton->setEnabled(enabled);
}

void MainWindow::checkFanSettingsChanged() const {
    const bool fanSettingChanged = (getFan1SpeedValues() != operate.getFan1SpeedSettings() ||
                                    getFan2SpeedValues() != operate.getFan2SpeedSettings() ||
                                    getFan1TempValues() != operate.getFan1TempSettings() ||
                                    getFan2TempValues() != operate.getFan2TempSettings());
    // Applying also replaces a corrupt stored curve, even if the sliders match the device.
    ui->fanSpeedApplyButton->setEnabled(fanSettingChanged || operate.hasUnrestoredFanSettings());
    ui->fanSpeedResetButton->setEnabled(fanSettingChanged);
}

void MainWindow::showEvent(QShowEvent *event) {
    operate.startMonitoring();
    activateWindow();
}

// Each fan page shows the curve and, below it, the boxes to type its points in.
// The sliders stay hidden but keep holding the speeds.
void MainWindow::createFanCurves() const {
    struct Fan {
        QWidget *page;
        QList<QSlider *> speeds;
        QList<QSpinBox *> temps;
        QList<QSpinBox *> speedBoxes;
        QLabel *firstTemp; // the first point has no threshold of its own, only "below the second"
    };
    const Fan fans[] = {
        {ui->tabWidgetPage1, {ui->fan1Speed1Slider, ui->fan1Speed2Slider, ui->fan1Speed3Slider, ui->fan1Speed4Slider, ui->fan1Speed5Slider, ui->fan1Speed6Slider, ui->fan1Speed7Slider},
         {ui->fan1Speed2TempSpinBox, ui->fan1Speed3TempSpinBox, ui->fan1Speed4TempSpinBox, ui->fan1Speed5TempSpinBox, ui->fan1Speed6TempSpinBox, ui->fan1Speed7TempSpinBox},
         {ui->fan1Speed1SpinBox, ui->fan1Speed2SpinBox, ui->fan1Speed3SpinBox, ui->fan1Speed4SpinBox, ui->fan1Speed5SpinBox, ui->fan1Speed6SpinBox, ui->fan1Speed7SpinBox},
         ui->fan1Speed1TempLabel},
        {ui->tabWidgetPage2, {ui->fan2Speed1Slider, ui->fan2Speed2Slider, ui->fan2Speed3Slider, ui->fan2Speed4Slider, ui->fan2Speed5Slider, ui->fan2Speed6Slider, ui->fan2Speed7Slider},
         {ui->fan2Speed2TempSpinBox, ui->fan2Speed3TempSpinBox, ui->fan2Speed4TempSpinBox, ui->fan2Speed5TempSpinBox, ui->fan2Speed6TempSpinBox, ui->fan2Speed7TempSpinBox},
         {ui->fan2Speed1SpinBox, ui->fan2Speed2SpinBox, ui->fan2Speed3SpinBox, ui->fan2Speed4SpinBox, ui->fan2Speed5SpinBox, ui->fan2Speed6SpinBox, ui->fan2Speed7SpinBox},
         ui->fan2Speed1TempLabel}
    };
    QWidget *previous = ui->fanControlTabWidget;
    const auto follow = [&previous](QWidget *next) {
        QWidget::setTabOrder(previous, next);
        previous = next;
    };
    for (const Fan &fan: fans) {
        for (QWidget *control: fan.page->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
            control->hide();
        auto *layout = static_cast<QGridLayout *>(fan.page->layout());
        const int columns = static_cast<int>(fan.speedBoxes.size());
        auto *curve = new FanCurveWidget(fan.speeds, fan.temps, fan.page);
        layout->addWidget(curve, 0, 0, 1, columns + 1);

        const auto place = [layout](QWidget *widget, const int row, const int column) {
            layout->removeWidget(widget);
            layout->addWidget(widget, row, column, Qt::AlignCenter);
            widget->show();
        };
        auto *tempTitle = new QLabel(tr("Temperature"), fan.page);
        auto *speedTitle = new QLabel(tr("Speed"), fan.page);
        layout->addWidget(tempTitle, 1, 0);
        layout->addWidget(speedTitle, 2, 0);
        place(fan.firstTemp, 1, 1);
        for (int i = 0; i < fan.temps.size(); ++i)
            place(fan.temps.at(i), 1, i + 2);
        for (int i = 0; i < columns; ++i)
            place(fan.speedBoxes.at(i), 2, i + 1);

        connect(ui->smoothFanCurveCheckBox, &QCheckBox::toggled, curve, &FanCurveWidget::setSmooth);
        follow(curve);
        for (QSpinBox *box: fan.temps)
            follow(box);
        for (QSpinBox *box: fan.speedBoxes)
            follow(box);
    }
    connect(ui->smoothFanCurveCheckBox, &QCheckBox::clicked, this, [](const bool checked) {
        Settings::setValue("Settings/SmoothFanCurve", checked);
    });
    follow(ui->smoothFanCurveCheckBox);
    follow(ui->fanSpeedResetButton);
    follow(ui->fanSpeedApplyButton);
}

// The angled lines in front of dependent options, halfway between the text and the background.
void MainWindow::updateConnectorColor() const {
    const QColor text = palette().color(QPalette::WindowText);
    const QColor window = palette().color(QPalette::Window);
    // textShare in quarters of the text color, the rest is background
    const auto mix = [&text, &window](const int textShare) {
        const auto channel = [textShare](const int fore, const int back) {
            return (fore * textShare + back * (4 - textShare)) / 4;
        };
        return QColor(channel(text.red(), window.red()), channel(text.green(), window.green()),
                      channel(text.blue(), window.blue()));
    };
    for (QLabel *label: {ui->usbPowerShareConnectorLabel, ui->turboModeConnectorLabel}) {
        QPalette colors = label->palette();
        colors.setColor(QPalette::WindowText, mix(2));
        colors.setColor(QPalette::Disabled, QPalette::WindowText, mix(1)); // fades with its option
        label->setPalette(colors);
    }
}

void MainWindow::updateLinkRowHeights() const {
    // The layout would give these rows less than their size hint, which cuts off the links.
    for (QLabel *label: {ui->gitHubLabel, ui->gitHubValueLabel, ui->bugTrackerLabel,
                         ui->bugTrackerValueLabel, ui->label_12, ui->AcpiEcGitHubLabel}) {
        // Not sizeHint(): QLabel caches it together with the old minimum height.
        QTextDocument document;
        document.setDefaultFont(label->font());
        document.setDocumentMargin(0);
        const QString text = label->text();
        if (Qt::mightBeRichText(text))
            document.setHtml(text);
        else
            document.setPlainText(text);
        label->setMinimumHeight(static_cast<int>(std::ceil(document.size().height())));
        // Drops the size hint the label cached with the old minimum height.
        label->setText(QString());
        label->setText(text);
    }
}

void MainWindow::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        updateConnectorColor();
    // The labels get their new font only after this event, so measure afterwards.
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        QTimer::singleShot(0, this, &MainWindow::updateLinkRowHeights);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (trayIcon && trayIcon->isVisible()) {
        operate.stopMonitoring();
        MainWindow::hide();
        event->ignore();
        return;
    }
    quitApp();
}

void MainWindow::quitApp() const {
    operate.waitForPendingCalls();
    Settings::setValue("MainWindow/Width", MainWindow::width());
    Settings::setValue("MainWindow/Height", MainWindow::height());
    (void) QCoreApplication::quit();
}

void MainWindow::timerSleepTimeout() {
    const qint64 timeNow = QDateTime::currentMSecsSinceEpoch();
    if (timeLastWatcherInterval == 0) {
        timeLastWatcherInterval = timeNow;
        return;
    }
    const qint64 msecsSinceTimeout = timeNow - timeLastWatcherInterval;
    timeLastWatcherInterval = timeNow;
    if (msecsSinceTimeout > timerSleepWatcher.interval() + 5000) {
        // Went to sleep for at least 5 seconds
        if (isActive) { // nothing is written to an unsupported EC
            operate.handleWakeEvent();
            // A failed restore is not always reported, and nothing else would refill the sliders then.
            if (operate.hasUnrestoredFanSettings() && !ui->fanSpeedResetButton->isEnabled())
                updateFanSpeedSettings();
        }
    }
}

void MainWindow::setModeFromSelection(const PowerProfile profile) const {
    switch (profile) {
        case PowerProfile::Performance:
            setPerformanceMode();
            break;
        case PowerProfile::Balanced:
            setBalancedMode();
            break;
        case PowerProfile::Silent:
            setSilentMode();
            break;
        case PowerProfile::PowerSaver:
            setEcoSilentMode();
            break;
        case PowerProfile::Unknown:
        default:;
    }
}

void MainWindow::on_ChargerStateChange(const bool isCharging) const {
    if (ui->autoAcDcProfilesGroupBox->isChecked()) {
        const uint8_t SelectedModeOnBattery = Settings::getValue("Settings/UserModeOnBattery").toInt();
        const uint8_t SelectedModeOnCharger = Settings::getValue("Settings/UserModeOnCharger").toInt();

        const PowerProfile batteryProfile = static_cast<PowerProfile>(SelectedModeOnBattery);
        const PowerProfile chargerProfile = static_cast<PowerProfile>(SelectedModeOnCharger);

        if (isCharging) {
            setModeFromSelection(chargerProfile);
        } else {
            setModeFromSelection(batteryProfile);
        }
    } else {
        ui->autoPPDCheckBox->setEnabled(true);
    }
}

void MainWindow::on_PowerProfileChange(const PowerProfile profile) const {
    if (ui->autoPPDCheckBox->isChecked()) {
        switch (profile) {
        case PowerProfile::Performance:
            setPerformanceMode();
            ui->performanceModeRadioButton->setChecked(true);
            break;
        case PowerProfile::Balanced:
            setBalancedMode();
            ui->balancedModeRadioButton->setChecked(true);
            break;
        case PowerProfile::PowerSaver:
            setEcoSilentMode();
            ui->ecoSilentModeRadioButton->setChecked(true);
            break;
        case PowerProfile::Unknown:
            default:;
        }
    }
}

void MainWindow::on_bestMobilityRadioButton_clicked(const bool checked) const {
    if (checked)
        setBestMobility();
}

void MainWindow::on_balancedBatteryRadioButton_clicked(const bool checked) const {
    if (checked)
        setBalancedBattery();
}

void MainWindow::on_bestBatteryRadioButton_clicked(const bool checked) const {
    if (checked)
        setBestBattery();
}

void MainWindow::on_customBatteryThresholdRadioButton_clicked(const bool checked) const {
    if (checked) {
        ui->customBatteryThresholdSpinBox->setEnabled(true);
        setCustomBattery();
    } else {
        ui->customBatteryThresholdSpinBox->setDisabled(true);
        ui->customBatteryApplyButton->setDisabled(true);
    }
}

void MainWindow::on_customBatteryThresholdSpinBox_valueChanged(const int threshold) const {
    // The tray entry applies what the spin box shows.
    setCustomBatteryTrayLabel(threshold);
    ui->customBatteryApplyButton->setEnabled(
            ui->customBatteryThresholdRadioButton->isChecked() && operate.getBatteryThreshold() != threshold);
}

void MainWindow::on_customBatteryApplyButton_clicked() const {
    setCustomBattery();
}

void MainWindow::on_clearSettingsButton_clicked() const {
    QMessageBox box(QMessageBox::NoIcon, this->windowTitle(), tr("Do you really want to clear your settings?"),
                    QMessageBox::Yes | QMessageBox::No);
    box.setDefaultButton(QMessageBox::No); // Enter must not discard anything by accident
    if (box.exec() == QMessageBox::Yes) {
        clearSettings();
    }
}

void MainWindow::clearSettings() const {
    operate.waitForPendingCalls(); // or their replies would store old values again
    Settings::clear();
    isRepairingFanCurve = false;
    showFanModeAdvanced(operate.getFanMode() == FanMode::Advanced);
    if (operate.hasUnrestoredFanSettings()) { // nothing stored is left to repair
        operate.resetFanSettingsWarning();
        updateFanSpeedSettings();
        checkFanSettingsChanged();
    }
    loadSettings();
}

void MainWindow::on_usbPowerShareCheckBox_clicked(const bool checked) const {
    updateUsbPowerShareState(checked);
    operate.setUsbPowerShareState(checked);
}

void MainWindow::on_usbPowerShareOnBatteryCheckBox_clicked(const bool checked) const {
    updateUsbPowerShareOnBatteryState(checked);
    operate.setUsbPowerShareOnBatteryState(checked);
}

void MainWindow::on_turboModeCheckBox_clicked(const bool checked) const {
    updateTurboMode(checked);
    operate.setTurboMode(checked);
    //updateTurboMode(operate.getTurboMode());
}

void MainWindow::on_fnMetaSwapCheckBox_clicked(const bool checked) const {
    updateFnMetaSwapState(checked);
    operate.setFnMetaSwapState(checked);
}

void MainWindow::on_coolerBoostCheckBox_clicked(const bool checked) const {
    setCoolerBoostState(checked); // the helper only writes if something changes
}

void MainWindow::on_keyboardBrightnessSlider_valueChanged(const int value) const {
    updateKeyboardBrightness(value);
    operate.setKeyboardBrightness(value);
}

void MainWindow::on_keyboardBacklightModeComboBox_currentIndexChanged(const int index) const {
    if (index == 0) {
        setKeyboardAlwaysOn();
    } else if (index == 1) {
        setKeyboardAutoOff();
    }
}

void MainWindow::on_userModeOnBatteryComboBox_currentIndexChanged(const int index) const {
    Settings::setValue("Settings/UserModeOnBattery", index);
    powerMonitor.queryChargerState();
}

void MainWindow::on_userModeOnChargerComboBox_currentIndexChanged(const int index) const {
    Settings::setValue("Settings/UserModeOnCharger", index);
    powerMonitor.queryChargerState();
}

void MainWindow::on_autoAcDcProfilesGroupBox_clicked(const bool checked) const {
    if(checked) {
        if (!powerMonitor.connectToUpower()) {
            QMessageBox::critical(nullptr, this->windowTitle(), tr("Couldn't connect to UPower to get charger status.\n"
                                                                   "Make sure that UPower is installed and running then restart the system."));
            ui->autoAcDcProfilesGroupBox->setChecked(false);
            ui->autoAcDcProfilesGroupBox->setDisabled(true);
            return;
        }

        ui->autoAcDcProfilesGroupBox->setChecked(true);
        autoAcDcMode->setChecked(true);

        powerMonitor.disconnectFromPowerProfiles();
        ui->autoPPDCheckBox->setChecked(false);
        ui->autoPPDCheckBox->setDisabled(true);
        autoPPDMode->setChecked(false);
        autoPPDMode->setVisible(false);
        powerMonitor.queryChargerState();
    } else {
        ui->autoAcDcProfilesGroupBox->setChecked(false);
        autoAcDcMode->setChecked(false);

        ui->autoPPDCheckBox->setEnabled(true);
        autoPPDMode->setVisible(true);
        powerMonitor.disconnectFromUpower();
    }

    Settings::setValue("Settings/autoAcDcProfilesState", checked);
}

void MainWindow::on_autoPPDCheckBox_clicked(const bool checked) const {
    if (checked) {
        if (!powerMonitor.connectToPowerProfiles()) {
            QMessageBox::critical(nullptr, this->windowTitle(), tr("Couldn't connect to Power Profiles Daemon.\n"
                                                                   "Make sure that either Power Profiles Daemon or TuneD is installed and restart the system."));
            ui->autoPPDCheckBox->setChecked(false);
            return;
        }
        ui->autoPPDCheckBox->setChecked(true);
        autoPPDMode->setChecked(true);

        powerMonitor.disconnectFromUpower();
        ui->performanceModeRadioButton->setDisabled(true);
        ui->balancedModeRadioButton->setDisabled(true);
        ui->silentModeRadioButton->setDisabled(true);
        ui->ecoSilentModeRadioButton->setDisabled(true);

        ui->autoAcDcProfilesGroupBox->setChecked(false);
        ui->autoAcDcProfilesGroupBox->setDisabled(true);
        autoAcDcMode->setChecked(false);
        autoAcDcMode->setVisible(false);
        if (modeTrayActions)
            modeTrayActions->setVisible(false);
        powerMonitor.queryPowerProfile();
    } else {
        ui->autoPPDCheckBox->setChecked(false);
        autoPPDMode->setChecked(false);
        powerMonitor.disconnectFromPowerProfiles();

        ui->performanceModeRadioButton->setEnabled(true);
        ui->balancedModeRadioButton->setEnabled(true);
        ui->silentModeRadioButton->setEnabled(true);
        ui->ecoSilentModeRadioButton->setEnabled(true);

        ui->autoAcDcProfilesGroupBox->setEnabled(true);
        autoAcDcMode->setVisible(true);
        if (modeTrayActions)
            modeTrayActions->setVisible(true);
    }
    Settings::setValue("Settings/autoPPDstate", checked);
}

void MainWindow::on_performanceModeRadioButton_clicked(const bool checked) const {
    if (checked)
        setPerformanceMode();
}

void MainWindow::on_balancedModeRadioButton_clicked(const bool checked) const {
    if (checked)
        setBalancedMode();
}

void MainWindow::on_silentModeRadioButton_clicked(const bool checked) const {
    if (checked)
        setSilentMode();
}

void MainWindow::on_ecoSilentModeRadioButton_clicked(const bool checked) const {
    if (checked)
        setEcoSilentMode();
}

void MainWindow::iconActivated(const QSystemTrayIcon::ActivationReason reason) {
    switch (reason) {
        case QSystemTrayIcon::Trigger:
        case QSystemTrayIcon::DoubleClick:
            if (!MainWindow::isHidden()) {
                MainWindow::close();
            } else {
                MainWindow::showNormal();
            }
            break;
        case QSystemTrayIcon::MiddleClick:
            break;
        default:;
    }
}

void MainWindow::createTrayIcon() {
    createActions();

    modeTrayMenu = new QMenu(tr("Mode    "));
    modeTrayActions = new QActionGroup(this);
    modeTrayActions->setExclusive(true);

    modeTrayActions->addAction(performanceMode);
    modeTrayActions->addAction(balancedMode);
    modeTrayActions->addAction(silentMode);
    modeTrayActions->addAction(ecoSilentMode);

    modeTrayMenu->addAction(autoPPDMode);
    modeTrayMenu->addAction(autoAcDcMode);
    modeTrayMenu->addSeparator();
    modeTrayMenu->addAction(turboMode);
    modeTrayMenu->addSeparator();
    modeTrayMenu->addAction(performanceMode);
    modeTrayMenu->addAction(balancedMode);
    modeTrayMenu->addAction(silentMode);
    modeTrayMenu->addAction(ecoSilentMode);

    fanTrayMenu = new QMenu(tr("Cooling    "));
    fanTrayMenu->addAction(coolerBoostAction);


    batteryTrayMenu = new QMenu(tr("Battery    "));
    batteryTrayActions = new QActionGroup(this);
    batteryTrayActions->setExclusive(true);

    batteryTrayMenu->addAction(bestMobilityAction);
    batteryTrayMenu->addAction(balancedBatteryAction);
    batteryTrayMenu->addAction(bestBatteryAction);
    batteryTrayMenu->addAction(customBatteryAction);

    batteryTrayActions->addAction(bestMobilityAction);
    batteryTrayActions->addAction(balancedBatteryAction);
    batteryTrayActions->addAction(bestBatteryAction);
    batteryTrayActions->addAction(customBatteryAction);


    keyboardTrayMenu = new QMenu(tr("Keyboard    "));
    keyboardTrayActions = new QActionGroup(this);
    keyboardTrayActions->setExclusive(true);

    keyboardTrayMenu->addAction(keyboardAlwaysOn);
    keyboardTrayMenu->addAction(keyboardAutoOff);

    keyboardTrayActions->addAction(keyboardAlwaysOn);
    keyboardTrayActions->addAction(keyboardAutoOff);


    miscTrayMenu = new QMenu(tr("Misc    "));
    miscTrayMenu->addAction(usbPowerShareTrayAction);
    miscTrayMenu->addAction(usbPowerShareOnBatteryTrayAction);
    miscTrayMenu->addAction(fnMetaSwapTrayAction);


    trayIconMenu = new QMenu(this);
    trayIconMenu->addAction(restoreAction);
    trayIconMenu->addSeparator();
    trayIconMenu->addMenu(modeTrayMenu);
    trayIconMenu->addMenu(fanTrayMenu);
    trayIconMenu->addMenu(batteryTrayMenu);
    trayIconMenu->addMenu(keyboardTrayMenu);
    trayIconMenu->addMenu(miscTrayMenu);
    trayIconMenu->addSeparator();
    trayIconMenu->addAction(quitAction);

    trayIcon = new QSystemTrayIcon(this);
    trayIcon->setContextMenu(trayIconMenu);
    trayIcon->setIcon(QIcon(":/images/AppIcon"));
    trayIcon->setToolTip("MControlCenter"); //TODO

    trayIcon->show();

    connect(trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::iconActivated);
}

void MainWindow::createActions() {
    restoreAction = new QAction(tr("Show    "), this);
    connect(restoreAction, &QAction::triggered, this, &MainWindow::showNormal);

    autoPPDMode = new QAction(tr("System Profile"), this);
    autoPPDMode->setCheckable(true);

    autoAcDcMode = new QAction(tr("AC|DC based"), this);
    autoAcDcMode->setCheckable(true);

    turboMode = new QAction(ui->turboModeCheckBox->text(), this);
    turboMode->setCheckable(true);

    performanceMode = new QAction(ui->performanceModeRadioButton->text(), this);
    performanceMode->setCheckable(true);

    balancedMode = new QAction(ui->balancedModeRadioButton->text(), this);
    balancedMode->setCheckable(true);

    silentMode = new QAction(ui->silentModeRadioButton->text(), this);
    silentMode->setCheckable(true);

    ecoSilentMode = new QAction(ui->ecoSilentModeRadioButton->text(), this);
    ecoSilentMode->setCheckable(true);

    connect(autoPPDMode, &QAction::triggered, this, &MainWindow::on_autoPPDCheckBox_clicked);
    connect(autoAcDcMode, &QAction::triggered, this, &MainWindow::on_autoAcDcProfilesGroupBox_clicked);
    connect(turboMode, &QAction::triggered, this, &MainWindow::on_turboModeCheckBox_clicked);
    connect(performanceMode, &QAction::triggered, this, &MainWindow::setPerformanceMode);
    connect(balancedMode, &QAction::triggered, this, &MainWindow::setBalancedMode);
    connect(silentMode, &QAction::triggered, this, &MainWindow::setSilentMode);
    connect(ecoSilentMode, &QAction::triggered, this, &MainWindow::setEcoSilentMode);

    coolerBoostAction = new QAction(ui->coolerBoostCheckBox->text(), this);
    coolerBoostAction->setCheckable(true);

    connect(coolerBoostAction, &QAction::triggered, this, &MainWindow::setCoolerBoostState);


    bestMobilityAction = new QAction(ui->bestMobilityRadioButton->text() + " (100%)", this);
    bestMobilityAction->setCheckable(true);

    balancedBatteryAction = new QAction(ui->balancedBatteryRadioButton->text() + " (80%)", this);
    balancedBatteryAction->setCheckable(true);

    bestBatteryAction = new QAction(ui->bestBatteryRadioButton->text() + " (60%)", this);
    bestBatteryAction->setCheckable(true);

    customBatteryAction = new QAction(ui->customBatteryThresholdRadioButton->text(), this);
    customBatteryAction->setCheckable(true);

    connect(bestMobilityAction, &QAction::triggered, this, &MainWindow::setBestMobility);
    connect(balancedBatteryAction, &QAction::triggered, this, &MainWindow::setBalancedBattery);
    connect(bestBatteryAction, &QAction::triggered, this, &MainWindow::setBestBattery);
    connect(customBatteryAction, &QAction::triggered, this, &MainWindow::setCustomBattery);


    keyboardAlwaysOn = new QAction(tr("Always on"), this);
    keyboardAlwaysOn->setCheckable(true);

    keyboardAutoOff = new QAction(tr("Auto off"), this);
    keyboardAutoOff->setCheckable(true);

    connect(keyboardAlwaysOn, &QAction::triggered, this, &MainWindow::setKeyboardAlwaysOn);
    connect(keyboardAutoOff, &QAction::triggered, this, &MainWindow::setKeyboardAutoOff);


    usbPowerShareTrayAction = new QAction(tr("USB Power Share"), this);
    usbPowerShareTrayAction->setCheckable(true);

    usbPowerShareOnBatteryTrayAction = new QAction(tr("USB Power Share on battery"), this);
    usbPowerShareOnBatteryTrayAction->setCheckable(true);

    fnMetaSwapTrayAction = new QAction(tr("FN ⇄ Meta"), this);
    fnMetaSwapTrayAction->setCheckable(true);

    connect(usbPowerShareTrayAction, &QAction::triggered, this, &MainWindow::on_usbPowerShareCheckBox_clicked);
    connect(usbPowerShareOnBatteryTrayAction, &QAction::triggered, this, &MainWindow::on_usbPowerShareOnBatteryCheckBox_clicked);
    connect(fnMetaSwapTrayAction, &QAction::triggered, this, &MainWindow::on_fnMetaSwapCheckBox_clicked);


    quitAction = new QAction(tr("Quit    "), this);
    connect(quitAction, &QAction::triggered, this, &MainWindow::quitApp);
}

void MainWindow::saveStateRequest(QSessionManager &sessionManager) const {
    sessionManager.setRestartHint(QSessionManager::RestartNever);
}
