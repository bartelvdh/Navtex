#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Manuel - EA7JRS
#
# Navtex (fork EA7JRS) · Instala el receptor y la interfaz web como servicios.
#
#   sudo sh tools/instalar-servicios.sh                 instala y arranca
#   sudo sh tools/instalar-servicios.sh --usuario pepe  usuario que los ejecuta
#   sudo sh tools/instalar-servicios.sh --quitar        los para y los retira
#
# Antes hay que haber compilado e instalado los programas (./configure, make,
# sudo make install). Qué hace:
#   1. deja /opt/Navtex y su base de datos a nombre del usuario de servicio;
#   2. crea /etc/default/navtex (puerto de la interfaz web) si no existe;
#   3. instala la interfaz web y dos receptores (1 y 2), sin root. Qué equipo
#      usa cada uno y en qué banda se elige en la web, en Configuración (la rueda);
#   4. si hay otros servicios que usan el receptor SDRplay (SDRconnect, SDR++
#      en modo servidor), el receptor 1 queda incompatible con ellos: arrancar
#      uno para el otro. En ese caso el receptor 1 no arranca solo;
#   5. instala el ayudante de actualización: el botón «Actualizar» de la página
#      (Configuración) descarga, compila e instala la versión nueva desde esta carpeta.
set -eu

USUARIO="${SUDO_USER:-}"
QUITAR=0
while [ $# -gt 0 ]; do
  case "$1" in
    --usuario) shift; USUARIO="${1:?falta el nombre del usuario}" ;;
    --quitar) QUITAR=1 ;;
    -h|--help|--ayuda) sed -n '5,21p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "Opción desconocida: $1 (pruebe --ayuda)" >&2; exit 2 ;;
  esac
  shift
done

[ "$(id -u)" = 0 ] || { echo "Ejecútelo con sudo: sudo sh tools/instalar-servicios.sh" >&2; exit 1; }
# Sesión de root (su -, sudo -i, entrar como root): funciona, pero no es lo previsto. Lo que se crea queda a nombre de
# root y los servicios, que corren con un usuario normal, luego no pueden escribir en sus carpetas.
if [ -z "${SUDO_USER:-}" ] || [ "${SUDO_USER:-}" = root ]; then
  echo "AVISO: está en una sesión de root. Esto se instala con su usuario normal y sudo:" >&2
  echo "         sudo sh tools/instalar-servicios.sh" >&2
  echo "       Como root, las carpetas pueden quedar a nombre de root y los servicios no podrán escribir en ellas." >&2
fi
DIR="$(cd "$(dirname "$0")/.." && pwd)"
UNIDADES=/etc/systemd/system
paso() { printf '\n== %s\n' "$*"; }

if [ "$QUITAR" = 1 ]; then
  systemctl disable --now navtex-receiver.service navtex-receiver@1.service navtex-receiver@2.service navtex-web.service 2>/dev/null || true
  rm -f "$UNIDADES/navtex-receiver.service" "$UNIDADES/navtex-receiver@.service" "$UNIDADES/navtex-web.service"
  rm -rf "$UNIDADES/navtex-receiver.service.d" "$UNIDADES/navtex-receiver@1.service.d"
  systemctl disable --now navtex-update.path 2>/dev/null || true
  rm -f "$UNIDADES/navtex-update.path" "$UNIDADES/navtex-update.service" /opt/Navtex/actualizar.pedido /opt/Navtex/actualizacion.json /opt/Navtex/actualizacion.log
  rm -rf /usr/local/share/navtex
  systemctl daemon-reload
  echo "Servicios retirados. Se conservan /opt/Navtex, /etc/default/navtex y los programas."
  exit 0
fi

[ -n "$USUARIO" ] && [ "$USUARIO" != root ] || { echo "Indique el usuario que ejecutará los servicios: --usuario <nombre> (no root)" >&2; exit 1; }
id "$USUARIO" >/dev/null 2>&1 || { echo "No existe el usuario $USUARIO" >&2; exit 1; }
for p in navtexreceiver navtexwebserver; do
  [ -x "/usr/local/bin/$p" ] || { echo "Falta /usr/local/bin/$p: compile e instale antes (./configure && make && sudo make install)" >&2; exit 1; }
done
[ -f /opt/Navtex/Navtex.db ] || { echo "Falta /opt/Navtex/Navtex.db: ejecute antes sudo make install" >&2; exit 1; }

paso "Carpeta de datos para $USUARIO"
chown "$USUARIO" /opt/Navtex /opt/Navtex/Navtex.db
chmod 775 /opt/Navtex
chmod 664 /opt/Navtex/Navtex.db
# Los RTL-SDR se abren con el grupo plugdev
if getent group plugdev >/dev/null 2>&1; then usermod -aG plugdev "$USUARIO"; fi

paso "Ajustes"
if [ -f /etc/default/navtex ]; then
  echo "Se conserva /etc/default/navtex"
else
  install -m 644 "$DIR/systemd/navtex.default" /etc/default/navtex
  echo "Creado /etc/default/navtex"
fi

paso "Servicios"
# La versión anterior tenía un solo receptor, navtex-receiver.service
if [ -f "$UNIDADES/navtex-receiver.service" ]; then
  systemctl disable --now navtex-receiver.service >/dev/null 2>&1 || true
  rm -f "$UNIDADES/navtex-receiver.service"
  rm -rf "$UNIDADES/navtex-receiver.service.d"
fi
sed "s/@USUARIO@/$USUARIO/" "$DIR/systemd/navtex-receiver@.service" > "$UNIDADES/navtex-receiver@.service"
sed "s/@USUARIO@/$USUARIO/" "$DIR/systemd/navtex-web.service" > "$UNIDADES/navtex-web.service"
chmod 644 "$UNIDADES/navtex-receiver@.service" "$UNIDADES/navtex-web.service"

# Otros servicios que abren el receptor SDRplay: el receptor 1 alterna con ellos
OTROS=""
for u in sdrconnect.service sdrpp-server.service; do
  if systemctl cat "$u" >/dev/null 2>&1; then OTROS="$OTROS $u"; fi
done
OTROS="${OTROS# }"
rm -rf "$UNIDADES/navtex-receiver@1.service.d"
if [ -n "$OTROS" ]; then
  mkdir -p "$UNIDADES/navtex-receiver@1.service.d"
  printf '# Comparten el receptor SDRplay: arrancar uno para el otro\n[Unit]\nConflicts=%s\n' "$OTROS" > "$UNIDADES/navtex-receiver@1.service.d/10-receptor-compartido.conf"
fi
# Actualizar desde la página: la interfaz deja una petición y systemd arranca el ayudante como root.
# Aquí se anota de qué carpeta y de qué origen de git se actualiza; el ayudante no admite otros.
mkdir -p /usr/local/share/navtex
install -m 644 "$DIR/tools/actualizar.sh" /usr/local/share/navtex/actualizar.sh
install -m 644 "$DIR/systemd/navtex-update.path" "$UNIDADES/navtex-update.path"
install -m 644 "$DIR/systemd/navtex-update.service" "$UNIDADES/navtex-update.service"
ACTUALIZA=no
if [ -d "$DIR/.git" ] && command -v git >/dev/null 2>&1; then
  DUENO="$(stat -c %U "$DIR")"
  ORIGEN="$(if [ "$DUENO" = root ]; then git -C "$DIR" remote get-url origin; else runuser -u "$DUENO" -- git -C "$DIR" remote get-url origin; fi 2>/dev/null || true)"
  if [ -n "$ORIGEN" ]; then
    printf 'REPO=%s\nUSUARIO=%s\nORIGEN=%s\n' "$DIR" "$USUARIO" "$ORIGEN" > /usr/local/share/navtex/actualizar.conf
    chmod 644 /usr/local/share/navtex/actualizar.conf
    (if [ "$DUENO" = root ]; then git -C "$DIR" rev-parse --short=7 HEAD; else runuser -u "$DUENO" -- git -C "$DIR" rev-parse --short=7 HEAD; fi) > /usr/local/share/navtex/instalado 2>/dev/null || rm -f /usr/local/share/navtex/instalado
    ACTUALIZA=si
  fi
fi
[ "$ACTUALIZA" = si ] || rm -f /usr/local/share/navtex/actualizar.conf
systemctl daemon-reload
if [ "$ACTUALIZA" = si ]; then systemctl enable --now navtex-update.path; else systemctl disable --now navtex-update.path 2>/dev/null || true; fi

# restart, y no solo arrancar: si ya estaba en marcha seguiría con el programa anterior
systemctl enable navtex-web.service
systemctl restart navtex-web.service
# El receptor 2 está siempre en marcha; no toca ningún equipo hasta que se enciende en la web
systemctl enable navtex-receiver@2.service
systemctl restart navtex-receiver@2.service
if [ -n "$OTROS" ]; then
  systemctl disable navtex-receiver@1.service >/dev/null 2>&1 || true
  if systemctl is-active --quiet navtex-receiver@1.service; then systemctl restart navtex-receiver@1.service; fi
  echo "El receptor 1 comparte el SDRplay con: $OTROS"
  echo "Queda instalado pero NO arranca solo, para no quitarles el receptor."
  echo "  Recibir NAVTEX con él: sudo systemctl start navtex-receiver@1   (para los otros)"
  echo "  Volver a lo de antes:  sudo systemctl start ${OTROS%% *}"
else
  systemctl enable navtex-receiver@1.service
  systemctl restart navtex-receiver@1.service
fi
echo "El receptor 2 está en marcha y espera a que lo encienda en la web (en Configuración, el botón de la rueda)."
if [ "$ACTUALIZA" = si ]; then
  echo "Actualización desde la página (Configuración): sí, desde $DIR"
  case "$DIR/" in /opt/Navtex/*) echo "  Aviso: el código está dentro de /opt/Navtex, la carpeta de datos: el botón no actualizará. Clónelo en otra carpeta (por ejemplo /opt/navtex-src) y ejecute esto desde ella." ;; esac
else
  echo "Actualización desde la página: no (esta carpeta no es un clon de git)"
fi

paso "Estado"
sleep 3
PUERTO="$(sed -n 's/^WEB_PORT=\([0-9][0-9]*\).*/\1/p' /etc/default/navtex | head -1)"
echo "navtex-web:      $(systemctl is-active navtex-web.service 2>/dev/null || true)  (http://<este equipo>:${PUERTO:-8080}/)"
echo "receptor 1:       $(systemctl is-active navtex-receiver@1.service 2>/dev/null || true)"
echo "receptor 2:       $(systemctl is-active navtex-receiver@2.service 2>/dev/null || true)"
if command -v ufw >/dev/null 2>&1 && ufw status 2>/dev/null | grep -q '^Status: active'; then
  if ! ufw status | grep -q "^${PUERTO:-8080}/tcp"; then
    echo "El cortafuegos está activo y no abre el puerto ${PUERTO:-8080}. Para la red local, por ejemplo:"
    echo "  sudo ufw allow from 192.168.0.0/16 to any port ${PUERTO:-8080} proto tcp"
  fi
fi
echo "Registro:  journalctl -u 'navtex-receiver@*' -f"
