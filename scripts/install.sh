#!/bin/bash -e

BIN_PATH='/usr/bin/'
LIB_EXEC_PATH='/usr/libexec/'
SCALABLE_ICONS_PATH='/usr/share/icons/hicolor/scalable/apps/'
SHORTCUTS_PATH='/usr/share/applications/'
DBUS_SYSTEM_PATH='/usr/share/dbus-1/system.d/'
DBUS_SERVICES_PATH='/usr/share/dbus-1/system-services/'
SYSTEMD_UNIT_PATH='/usr/lib/systemd/system/'

APP_DIR='./app/'

APP_BIN='mcontrolcenter'
SVG_ICON='mcontrolcenter.svg'
SHORTCUT='mcontrolcenter.desktop'
HELPER_BIN='mcontrolcenter-helper'
DBUS_CONF='mcontrolcenter-helper.conf'
DBUS_SERVICE='mcontrolcenter.helper.service'
SYSTEMD_UNIT='mcontrolcenter-helper.service'

echo "Installation start"

install -vDm755 $APP_DIR$APP_BIN $BIN_PATH$APP_BIN

rm -fv /home/$SUDO_USER/.local/share/applications/$SHORTCUT
install -vDm644 $APP_DIR$SHORTCUT $SHORTCUTS_PATH$SHORTCUT

install -vDm644 $APP_DIR$SVG_ICON $SCALABLE_ICONS_PATH$SVG_ICON

install -vDm755 $APP_DIR$HELPER_BIN $LIB_EXEC_PATH$HELPER_BIN

install -vDm644 $APP_DIR$DBUS_CONF $DBUS_SYSTEM_PATH$DBUS_CONF

install -vDm644 $APP_DIR$DBUS_SERVICE $DBUS_SERVICES_PATH$DBUS_SERVICE
install -vDm644 $APP_DIR$SYSTEMD_UNIT $SYSTEMD_UNIT_PATH$SYSTEMD_UNIT

# Pick up the new unit and stop a running helper; D-Bus starts it again on demand
if [ -d /run/systemd/system ]; then
    systemctl daemon-reload
    systemctl stop $SYSTEMD_UNIT
    pkill -x mcontrolcenter- || true
fi

echo "Installation was successful"

