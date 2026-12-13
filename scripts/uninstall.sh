#!/bin/bash -e

SHORTCUT='mcontrolcenter.desktop'

echo "Start uninstall"

rm -fv /usr/bin/mcontrolcenter
rm -fv /usr/share/applications/$SHORTCUT
rm -fv /home/$SUDO_USER/.local/share/applications/$SHORTCUT
rm -fv /usr/share/icons/hicolor/scalable/apps/mcontrolcenter.svg
rm -fv /usr/libexec/mcontrolcenter-helper
rm -fv /etc/dbus-1/system.d/mcontrolcenter-helper.conf
rm -fv /usr/share/dbus-1/system.d/mcontrolcenter-helper.conf
rm -fv /usr/share/dbus-1/system-services/mcontrolcenter.helper.service

if [ -d /run/systemd/system ]; then
    systemctl stop mcontrolcenter-helper.service || true
fi
rm -fv /usr/lib/systemd/system/mcontrolcenter-helper.service
if [ -d /run/systemd/system ]; then
    systemctl daemon-reload
fi

echo "Uninstall was successful"
