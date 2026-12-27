AUTOMAKE_OPTIONS = subdir-objects
bin_PROGRAMS = navtexwebserver
navtexwebserver_SOURCES = ../receiver/message_store.c ../receiver/message_store.h https_fileserver.c gps.c gps.h
AM_CFLAGS= -I/usr/local/lib  -I/usr/local/include
navtexwebserver_LDADD =  -L/usr/local/lib -lcjson -ldl -lm -lsqlite3  -lmicrohttpd 
navtexwebserver_LDFLAGS =  -pthread 

EXTRA_DIST = build stations.json

navtexwwwdir = $(datadir)/navtex/www
navtexstationdatadir = $(datadir)/navtex
navtexdbfile = /var/lib/navtex/Navtex.db
navtexstationsfile = /var/lib/navtex/stations.json

AM_CPPFLAGS = -DWEB_ROOT=\"$(navtexwwwdir)\" \
              -DDATA_FILE=\"$(navtexdbfile)\" \
              -DSTATIONS_FILE=\"$(navtexstationsfile)\"

install-data-hook:
	$(MKDIR_P) $(DESTDIR)$(navtexwwwdir)
	cp -R $(srcdir)/build/. $(DESTDIR)$(navtexwwwdir)/
	$(MKDIR_P) $(DESTDIR)$(navtexstationdatadir)
	$(INSTALL_DATA) $(srcdir)/stations.json $(DESTDIR)$(navtexstationdatadir)/stations.json
	if test -z "$(DESTDIR)"; then \
	  $(MKDIR_P) /var/lib/navtex; \
	  if test ! -f /var/lib/navtex/stations.json; then \
	    $(INSTALL_DATA) $(srcdir)/stations.json /var/lib/navtex/stations.json; \
	  fi; \
	fi
