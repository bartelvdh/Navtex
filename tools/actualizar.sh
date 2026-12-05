#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Manuel - EA7JRS
#
# Navtex (fork EA7JRS) · Ayudante de actualización: lo que hace el botón «Actualizar» de la página.
#
# No se ejecuta a mano: lo arranca systemd (navtex-update.path) como root cuando la interfaz
# web deja una petición en /opt/Navtex/actualizar.pedido, con una palabra:
#   comprobar   mira en GitHub si hay una versión nueva
#   instalar    la descarga (git), la compila, la instala y reinicia los servicios
# Lo que va pasando queda en /opt/Navtex/actualizacion.json, que la página lee, y el detalle de
# la compilación en /opt/Navtex/actualizacion.log.
#
# La carpeta del código y el usuario los anota tools/instalar-servicios.sh en
# /usr/local/share/navtex/actualizar.conf. El código se descarga y se compila con el dueño de
# esa carpeta, no como root; solo «make install» y los servicios van como root.
#
# Para probarlo sin tocar el sistema: ACTUALIZAR_CONF, ACTUALIZAR_DATOS y ACTUALIZAR_PRUEBA=1
# (con la prueba no instala ni toca los servicios).

principal() {
  NOMBRE=navtex
  CONF="${ACTUALIZAR_CONF:-/usr/local/share/$NOMBRE/actualizar.conf}"
  DATOS="${ACTUALIZAR_DATOS:-/opt/Navtex}"
  PRUEBA="${ACTUALIZAR_PRUEBA:-0}"
  PEDIDO="$DATOS/actualizar.pedido"
  ESTADO="$DATOS/actualizacion.json"
  REGISTRO="$DATOS/actualizacion.log"
  MARCA="$(dirname "$CONF")/instalado"
  REPO=""; USUARIO=""; ORIGEN=""
  INSTALADA=""; HECHO=""; DISPONIBLE=""; NUEVO=""; DETRAS=0

  [ -r "$CONF" ] || { echo "Falta $CONF: ejecute tools/instalar-servicios.sh" >&2; exit 1; }
  # el archivo es de root: tres líneas CLAVE=valor
  REPO="$(sed -n 's/^REPO=//p' "$CONF" | head -1)"
  USUARIO="$(sed -n 's/^USUARIO=//p' "$CONF" | head -1)"
  ORIGEN="$(sed -n 's/^ORIGEN=//p' "$CONF" | head -1)"

  QUE="$(head -c 20 "$PEDIDO" 2>/dev/null | tr -cd 'a-z')"
  rm -f "$PEDIDO"
  case "$QUE" in comprobar|instalar) ;; *) exit 0 ;; esac

  limpio() { printf '%s' "$1" | tr -d '"\\' | tr '\n\t\r' '   ' | tr -cd '[:print:]áéíóúñÁÉÍÓÚÑü¿¡«»' | cut -c1-300; }
  # estado <estado> <paso> <mensaje>
  estado() {
    {
      printf '{"state":"%s","step":"%s","message":"%s",' "$1" "$2" "$(limpio "$3")"
      printf '"installed":"%s","installed_commit":"%s",' "$(limpio "$INSTALADA")" "$(limpio "$HECHO")"
      printf '"available":"%s","available_commit":"%s","behind":%s,"when":%s}\n' "$(limpio "$DISPONIBLE")" "$(limpio "$NUEVO")" "${DETRAS:-0}" "$(date +%s)"
    } > "$ESTADO.tmp" && chmod 644 "$ESTADO.tmp" && mv -f "$ESTADO.tmp" "$ESTADO"
  }
  fallo() { estado error "$1" "$2"; echo "$1: $2" >&2; exit 1; }
  version_de() { sed -n 's/^AC_INIT(\[[^]]*\], *\[\([^]]*\)\]).*/\1/p' | head -1; }

  [ -n "$REPO" ] && [ -d "$REPO/.git" ] || fallo carpeta "No se encuentra la carpeta del código ($REPO). Ejecute de nuevo tools/instalar-servicios.sh desde ella."
  REPO="$(cd "$REPO" && pwd -P)"
  # La interfaz web puede escribir en su carpeta de datos: un código que estuviera dentro de ella
  # no es de fiar para compilarlo e instalarlo como root.
  case "$REPO/" in "$(cd "$DATOS" && pwd -P)"/*) fallo carpeta "El código está dentro de la carpeta de datos ($DATOS). Clónelo en otra carpeta (por ejemplo /opt/$NOMBRE-src) y ejecute desde ella tools/instalar-servicios.sh." ;; esac

  DUENO="$(stat -c %U "$REPO")"
  como() { if [ "$DUENO" = root ] || [ "$(id -u)" != 0 ]; then "$@"; else runuser -u "$DUENO" -- "$@"; fi; }
  g() { como git -C "$REPO" "$@"; }

  INSTALADA="$(version_de < "$REPO/configure.ac")"
  HECHO="$(cat "$MARCA" 2>/dev/null | tr -cd '0-9a-f' | cut -c1-7)"
  [ "$(g remote get-url origin 2>/dev/null)" = "$ORIGEN" ] || fallo origen "El origen de git de $REPO ya no es $ORIGEN. Si lo cambió a propósito, ejecute de nuevo tools/instalar-servicios.sh."
  RAMA="$(g rev-parse --abbrev-ref HEAD 2>/dev/null)"
  [ -n "$RAMA" ] && [ "$RAMA" != HEAD ] || fallo rama "La carpeta del código no está en ninguna rama."

  estado checking descargando "Mirando si hay una versión nueva"
  : > "$REGISTRO"; chmod 644 "$REGISTRO"
  timeout 180 sh -c 'exec "$@"' sh $( [ "$DUENO" = root ] || [ "$(id -u)" != 0 ] || printf 'runuser -u %s --' "$DUENO" ) git -C "$REPO" fetch --quiet origin "$RAMA" >> "$REGISTRO" 2>&1 \
    || fallo red "No se pudo consultar GitHub: $(tail -1 "$REGISTRO")"
  NUEVO="$(g rev-parse --short=7 "origin/$RAMA" 2>/dev/null)"
  DETRAS="$(g rev-list --count "HEAD..origin/$RAMA" 2>/dev/null || echo 0)"
  DISPONIBLE="$(g show "origin/$RAMA:configure.ac" 2>/dev/null | version_de)"
  AQUI="$(g rev-parse --short=7 HEAD)"
  # sin la marca, lo instalado es lo que hay en la carpeta
  [ -n "$HECHO" ] || HECHO="$AQUI"

  if [ "$DETRAS" = 0 ] && [ "$HECHO" = "$AQUI" ]; then
    DISPONIBLE="$INSTALADA"
    estado uptodate "" "Está al día"
    exit 0
  fi
  if [ "$QUE" = comprobar ]; then
    estado available "" "Hay una versión nueva"
    exit 0
  fi

  estado updating descargando "Descargando el código"
  # web_server/Makefile está en el repositorio y ./configure lo reescribe: se deja como vino antes
  # de traer lo nuevo, para que nunca cuente como un cambio propio (se vuelve a generar al compilar)
  g checkout -- web_server/Makefile >> "$REGISTRO" 2>&1 || true
  if [ "$DETRAS" != 0 ]; then
    g merge --ff-only "origin/$RAMA" >> "$REGISTRO" 2>&1 \
      || fallo descargando "No se pudo traer el código nuevo: en la carpeta hay cambios propios. $(tail -1 "$REGISTRO")"
  fi
  estado updating compilando "Compilando"
  como sh -c 'cd "$1" && autoreconf -i && { automake --add-missing || true; } && autoreconf && ./configure && make clean && make' sh "$REPO" >> "$REGISTRO" 2>&1 \
    || fallo compilando "No compila. Sigue en marcha la versión anterior. $(grep -i 'error' "$REGISTRO" | tail -1)"
  estado updating instalando "Instalando y reiniciando los servicios"
  if [ "$PRUEBA" != 1 ]; then
    ( cd "$REPO" && make install ) >> "$REGISTRO" 2>&1 || fallo instalando "Falló la instalación: $(tail -1 "$REGISTRO")"
  fi
  INSTALADA="$(version_de < "$REPO/configure.ac")"; DISPONIBLE="$INSTALADA"
  HECHO="$(g rev-parse --short=7 HEAD)"; NUEVO="$HECHO"; DETRAS=0
  printf '%s\n' "$HECHO" > "$MARCA"
  # antes de reiniciar: la página ve el resultado en cuanto vuelve el servidor
  estado ok "" "Actualizado"
  if [ "$PRUEBA" != 1 ]; then
    # vuelve a montar los servicios (pueden haber cambiado) y los reinicia
    sh "$REPO/tools/instalar-servicios.sh" --usuario "$USUARIO" >> "$REGISTRO" 2>&1 \
      || fallo instalando "Instalado, pero no se pudieron montar los servicios: $(tail -1 "$REGISTRO")"
  fi
  exit 0
}
# Todo dentro de una función: el intérprete lee el archivo entero antes de empezar, y así puede
# sustituirse a sí mismo durante la actualización.
principal "$@"
