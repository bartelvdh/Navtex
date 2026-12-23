AUTOMAKE_OPTIONS = subdir-objects
bin_PROGRAMS = navtexwebserver
navtexwebserver_SOURCES = ../receiver/message_store.c ../receiver/message_store.h https_fileserver.c gps.c gps.h
AM_CFLAGS= -I/usr/local/lib  -I/usr/local/include
navtexwebserver_LDADD =  -L/usr/local/lib -lcjson -ldl -lm -lsqlite3  -lmicrohttpd 
navtexwebserver_LDFLAGS =  -pthread 

EXTRA_DIST = build

navtexwwwdir = $(datadir)/navtex/www
navtexdbfile = /var/lib/navtex/Navtex.db

AM_CPPFLAGS = -DWEB_ROOT=\"$(navtexwwwdir)\" \
              -DDATA_FILE=\"$(navtexdbfile)\"

install-data-hook:
	$(MKDIR_P) $(DESTDIR)$(navtexwwwdir)
	cp -R $(srcdir)/build/. $(DESTDIR)$(navtexwwwdir)/
