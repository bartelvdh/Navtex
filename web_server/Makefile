CC=gcc
CFLAGS= -O3   -Wall  
prefix ?= /usr/local
bindir ?= $(prefix)/bin
datadir ?= $(prefix)/share
WEB_ROOT ?= $(datadir)/navtex/www
DATA_FILE ?= /var/lib/navtex/Navtex.db
STATIONS_FILE ?= /var/lib/navtex/stations.json
CPPFLAGS += -I/usr/local/include -DWEB_ROOT=\"$(WEB_ROOT)\" -DDATA_FILE=\"$(DATA_FILE)\" -DSTATIONS_FILE=\"$(STATIONS_FILE)\"
LDFLAGS += -L/usr/local/lib -pthread
LDLIBS += -lcjson -ldl -lm -lsqlite3 -lmicrohttpd


all: navtexwebserver

clean:
	rm -f *.o navtexwebserver
message_store.o: ../receiver/message_store.c ../receiver/message_store.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c ../receiver/message_store.c -o message_store.o
gps.o: gps.c gps.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c gps.c -o gps.o
https_fileserver.o: https_fileserver.c ../receiver/message_store.h gps.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c https_fileserver.c
navtexwebserver: https_fileserver.o message_store.o gps.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

install-binPROGRAMS: navtexwebserver
	mkdir -p "$(DESTDIR)$(bindir)"
	install -m 755 navtexwebserver "$(DESTDIR)$(bindir)/navtexwebserver"

install-exec-am: install-binPROGRAMS

install-data-am:
	@echo "Installing web UI to $(DESTDIR)$(WEB_ROOT)"
	mkdir -p "$(DESTDIR)$(WEB_ROOT)"
	cp -R "$(CURDIR)/build/." "$(DESTDIR)$(WEB_ROOT)/"
	mkdir -p "$(DESTDIR)$(datadir)/navtex"
	install -m 644 "$(CURDIR)/stations.json" "$(DESTDIR)$(datadir)/navtex/stations.json"
	if test -z "$(DESTDIR)"; then \
	  mkdir -p /var/lib/navtex; \
	  if test ! -f /var/lib/navtex/stations.json; then \
	    install -m 644 "$(CURDIR)/stations.json" /var/lib/navtex/stations.json; \
	  fi; \
	fi

install-am: install-exec-am install-data-am
install-exec: install-exec-am
install-data: install-data-am
install: install-am

.PHONY: all clean install install-am install-exec install-exec-am install-data install-data-am install-binPROGRAMS
