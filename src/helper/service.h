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

// Fan curve safety limits, enforced by the helper and shown by the app: whenever the temperature is
// at or above fanGuardTemp, the active curve step must have at least fanGuardMinSpeed.
constexpr int fanGuardTemp = 85;
constexpr int fanGuardMinSpeed = 60;
constexpr int fanMaxSpeed = 150; // upper end of the sliders in the UI

// Without a registered app the helper quits after this long without reading the EC.
// D-Bus starts it again on the next call.
constexpr int helperIdleTimeoutMs = 60 * 1000;

#define SERVICE_NAME "mcontrolcenter.helper"
#define INTERFACE_NAME "dmitry_s93.MControlCenter"
#define INTERFACE_NAME_MSI_EC "BeardOverflow.msi_ec"
