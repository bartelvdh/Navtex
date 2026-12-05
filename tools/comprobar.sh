#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Manuel - EA7JRS
#
# Comprobación de la instalación de Navtex: paquetes, librerías, programas, carpetas, servicios,
# puerto y versión. Solo lee; no cambia nada ni enseña contraseñas.
#
#   sh tools/comprobar.sh          (con su usuario; no hace falta sudo)

# ---- salida
N_OK=0; N_AV=0; N_MAL=0
ok()    { N_OK=$((N_OK+1));   printf '  [ OK ]    %s\n' "$*"; }
aviso() { N_AV=$((N_AV+1));   printf '  [AVISO]   %s\n' "$*"; }
mal()   { N_MAL=$((N_MAL+1)); printf '  [FALTA]   %s\n' "$*"; }
dato()  { printf '            %s\n' "$*"; }
titulo(){ printf '\n== %s\n' "$*"; }
tiene() { command -v "$1" >/dev/null 2>&1; }
paquete() {  # paquete de Debian instalado: nombre [opcional]
  if dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q "install ok installed"; then
    ok "$1 $(dpkg-query -W -f='${Version}' "$1" 2>/dev/null)"
  elif [ -n "$2" ]; then aviso "$1 no está instalado ($2)"
  else mal "$1 no está instalado: sudo apt install $1"; fi
}
servicio() { # servicio de systemd: nombre [opcional]
  a=$(systemctl is-active "$1" 2>/dev/null); e=$(systemctl is-enabled "$1" 2>/dev/null)
  if [ "$a" = active ]; then ok "$1: en marcha (arranque: ${e:-?})"
  elif [ -n "$2" ]; then aviso "$1: ${a:-no existe} ($2)"
  else mal "$1: ${a:-no existe} (arranque: ${e:-?})  ->  journalctl -u $1 -n 20 --no-pager"; fi
}
escucha() { # ¿hay alguien escuchando en ese puerto TCP?
  if tiene ss; then ss -ltn 2>/dev/null | awk '{print $4}' | grep -q ":$1\$"; else return 2; fi
}
usb() { # equipo USB por fabricante:producto
  tiene lsusb && lsusb 2>/dev/null | grep -qi "$1"
}
resumen() {
  printf '\n== Resumen: %s bien, %s avisos, %s faltan\n' "$N_OK" "$N_AV" "$N_MAL"
  [ "$N_MAL" -eq 0 ] && echo "   Nada que falte." || echo "   Lo marcado [FALTA] hay que arreglarlo; cada línea dice cómo."
  echo "   Este informe no contiene contraseñas ni claves: se puede pegar tal cual."
}
titulo "Equipo"
[ -r /proc/device-tree/model ] && dato "$(tr -d '\0' < /proc/device-tree/model)"
[ -r /etc/os-release ] && dato "$(. /etc/os-release; echo "$PRETTY_NAME") · $(uname -m) · núcleo $(uname -r)"
dato "Usuario: $(id -un)$( [ "$(id -u)" = 0 ] && echo '  (root: mejor con su usuario normal, sin sudo)')"
dato "Hora: $(date -u '+%Y-%m-%d %H:%M:%S UTC')$( tiene timedatectl && [ "$(timedatectl show -p NTPSynchronized --value 2>/dev/null)" = yes ] && echo ' · sincronizada' )"
dato "Disco libre en /opt: $(df -h /opt 2>/dev/null | awk 'NR==2{print $4}') · memoria libre: $(free -h 2>/dev/null | awk '/^Mem/{print $7}')"

DATOS=/opt/Navtex
REPO_CONF=$(sed -n 's/^REPO=//p' /usr/local/share/navtex/actualizar.conf 2>/dev/null | head -1)
CONF=/usr/local/share/navtex/actualizar.conf
PUERTO=$(sed -n 's/^WEB_PORT=//p' /etc/default/navtex 2>/dev/null | head -1); PUERTO=${PUERTO:-8080}
USUARIO_SVC=$(systemctl show -p User --value navtex-web 2>/dev/null); USUARIO_SVC=${USUARIO_SVC:-$(id -un)}

titulo "Navtex · paquetes para compilar"
for p in git build-essential autoconf automake libcjson-dev libsqlite3-dev libmicrohttpd-dev sqlite3; do paquete "$p"; done
paquete librtlsdr-dev "solo con RTL-SDR"

titulo "Navtex · programas"
for p in navtexreceiver navtexwebserver; do
  if [ -x "/usr/local/bin/$p" ]; then
    ok "/usr/local/bin/$p ($(date -r "/usr/local/bin/$p" '+%Y-%m-%d %H:%M'))"
    F=$(ldd "/usr/local/bin/$p" 2>/dev/null | grep "not found" | awk '{print $1}' | tr '\n' ' ')
    [ -z "$F" ] || mal "a $p le faltan librerías: $F"
    for l in sdrplay_api rtlsdr; do ldd "/usr/local/bin/$p" 2>/dev/null | grep -q "lib$l" && dato "$p compilado con $l"; done
  else mal "/usr/local/bin/$p no está: compile e instale (make && sudo make install)"; fi
done

titulo "Navtex · receptor"
SDRPLAY=""
for f in /usr/local/lib/libsdrplay_api.so* /usr/lib/libsdrplay_api.so* /usr/lib/*/libsdrplay_api.so*; do [ -e "$f" ] && SDRPLAY=$f; done
if [ -n "$SDRPLAY" ] || { tiene ldconfig && ldconfig -p 2>/dev/null | grep -q libsdrplay_api; }; then
  ok "API de SDRplay instalada"
  servicio sdrplay "el servicio de la API de SDRplay; hace falta con un SDRplay"
else aviso "API de SDRplay sin instalar (solo hace falta con un SDRplay: sdrplay.com/api)"; fi
usb 1df7: && ok "SDRplay enchufado" || dato "SDRplay: no se ve por USB"
usb 0bda:283 && ok "RTL-SDR enchufado" || dato "RTL-SDR: no se ve por USB"

if id -nG "$USUARIO_SVC" 2>/dev/null | tr ' ' '\n' | grep -qx plugdev; then ok "$USUARIO_SVC está en el grupo plugdev (abre los RTL-SDR)"
else aviso "$USUARIO_SVC no está en plugdev: sudo usermod -aG plugdev $USUARIO_SVC (solo importa con RTL-SDR o HackRF)"; fi
OTROS=$(ps -eo comm= 2>/dev/null | grep -E '^(SDRconnect|sdrpp|gqrx|CubicSDR|rsp_tcp|rtl_tcp|rtl_fm|dump1090|readsb|AIS-catcher|navtexreceiver|wefaxreceiver)' | sort -u | tr '\n' ' ')
[ -n "$OTROS" ] && dato "Programas de radio en marcha (un equipo solo lo usa uno a la vez): $OTROS"

titulo "Navtex · carpeta de datos ($DATOS)"
if [ -d "$DATOS" ]; then
  ok "$DATOS existe (dueño: $(stat -c %U "$DATOS"))"
  [ -f "$DATOS/build/index.html" ] && ok "interfaz web instalada ($(date -r "$DATOS/build/index.html" '+%Y-%m-%d %H:%M'))" || mal "falta $DATOS/build: sudo make install"
  [ -f "$DATOS/Navtex.db" ] && ok "base de datos: $(du -h "$DATOS/Navtex.db" | cut -f1)" || aviso "aún no hay base de datos ($DATOS/Navtex.db)"
  [ "$(stat -c %U "$DATOS")" = "$USUARIO_SVC" ] || aviso "el dueño de $DATOS no es el usuario del servicio ($USUARIO_SVC): sudo sh tools/instalar-servicios.sh"
  [ -d "$DATOS/.git" ] && { [ "$REPO_CONF" = /opt/navtex-src ] && dato "en $DATOS queda el código de la instalación antigua: ya no se usa (el bueno está en /opt/navtex-src)" || aviso "hay un clon de git dentro de $DATOS: el código debe ir en /opt/navtex-src"; }
  tiene sqlite3 && [ -f "$DATOS/Navtex.db" ] && dato "mensajes guardados: $(sqlite3 "$DATOS/Navtex.db" 'select count(*) from messages' 2>/dev/null || echo '?')"
else mal "$DATOS no existe: sudo make install"; fi

titulo "Navtex · carpeta del código"
REPO=$(sed -n 's/^REPO=//p' "$CONF" 2>/dev/null | head -1)
[ -n "$REPO" ] || { AQUI=$(cd "$(dirname "$0")/.." 2>/dev/null && pwd); [ -f "$AQUI/configure.ac" ] && REPO=$AQUI; }
if [ -n "$REPO" ] && [ -d "$REPO/.git" ]; then
  ok "$REPO (dueño: $(stat -c %U "$REPO"))"
  [ "$REPO" = /opt/navtex-src ] || aviso "no está en /opt/navtex-src (README, «Si el código está en otra carpeta»)"
  VCOD=$(sed -n 's/^AC_INIT(\[[^]]*\], *\[\([^]]*\)\].*/\1/p' "$REPO/configure.ac" | head -1)
  dato "versión del código: ${VCOD:-?} · rama $(git -C "$REPO" rev-parse --abbrev-ref HEAD 2>/dev/null) · $(git -C "$REPO" log -1 --format='%h %cd' --date=short 2>/dev/null)"
  # web_server/Makefile lo reescribe ./configure: no es un cambio hecho a mano
  CAMB=$(git -C "$REPO" status --porcelain 2>/dev/null | grep -v '^??' | grep -vc ' web_server/Makefile$')
  [ "${CAMB:-0}" -eq 0 ] || aviso "hay $CAMB archivos del código cambiados a mano (git -C $REPO status): el botón de actualizar no los pisará"
  [ -f "$CONF" ] && ok "botón «Actualizar» de la página: preparado" || aviso "botón «Actualizar» sin preparar: sudo sh tools/instalar-servicios.sh desde $REPO"
else mal "no encuentro la carpeta del código (debería ser /opt/navtex-src; README, apartado Instalación)"; fi

titulo "Navtex · servicios"
servicio navtex-web
servicio navtex-receiver@1 "si comparte el SDRplay con otro programa no arranca solo"
servicio navtex-receiver@2 "el segundo receptor"
servicio navtex-update.path "el botón de actualizar de la página"
[ "$USUARIO_SVC" = root ] && aviso "el servicio web corre como root: sudo sh tools/instalar-servicios.sh --usuario <su usuario>" || dato "los servicios corren como: $USUARIO_SVC"

titulo "Navtex · página (puerto $PUERTO)"
escucha "$PUERTO"; r=$?
[ $r -eq 0 ] && ok "hay un programa escuchando en el $PUERTO" || { [ $r -eq 1 ] && mal "nadie escucha en el $PUERTO (¿servicio parado, o el puerto lo cambió en /etc/default/navtex?)"; }
if tiene curl; then
  R=$(curl -s -m 5 "http://127.0.0.1:$PUERTO/api/status" 2>/dev/null)
  VINST=$(printf '%s' "$R" | sed -n 's/.*"version" *: *"\([^"]*\)".*/\1/p' | head -1)
  if [ -n "$VINST" ]; then
    ok "responde; versión instalada: $VINST"
    [ -z "$VCOD" ] || [ "$VCOD" = "$VINST" ] || aviso "el código es la $VCOD y lo que corre es la $VINST: falta compilar, instalar y reiniciar (README, Actualizar)"
  else mal "la página no responde como Navtex en el $PUERTO (puede ser otro programa en ese puerto)"; fi
else aviso "sin curl no puedo preguntar la versión: sudo apt install curl"; fi
IP=$(hostname -I 2>/dev/null | awk '{print $1}'); [ -n "$IP" ] && dato "Dirección: http://$IP:$PUERTO/"
if tiene ufw && ufw status 2>/dev/null | grep -q "Status: active"; then
  ufw status 2>/dev/null | grep -q "$PUERTO" && ok "cortafuegos: el $PUERTO está abierto" || aviso "cortafuegos activo sin regla para el $PUERTO"
fi

titulo "Navtex · últimos avisos del registro"
journalctl -u 'navtex-*' -p warning -n 5 --no-pager -o cat 2>/dev/null | sed 's/^/            /' | cut -c1-200
resumen
