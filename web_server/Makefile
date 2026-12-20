CC=gcc
CFLAGS= -O3   -Wall  
WEB_ROOT ?= /usr/local/share/navtex/www
DATA_FILE ?= /var/lib/navtex/Navtex.db
CPPFLAGS += -DWEB_ROOT=\"$(WEB_ROOT)\" -DDATA_FILE=\"$(DATA_FILE)\"


all: https_fileserver

clean:
	rm -f *.o  https_fileserver
message_store.o: ../receiver/message_store.c ../receiver/message_store.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c ../receiver/message_store.c -o message_store.o
https_fileserver.o: https_fileserver.c ../receiver/message_store.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c https_fileserver.c
https_fileserver: https_fileserver.o message_store.o
	$(CC) $(CFLAGS) -pthread  https_fileserver.o message_store.o -lmicrohttpd  -lsqlite3 -lcjson -o https_fileserver
