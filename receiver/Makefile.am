bin_PROGRAMS = navtexreceiver
navtexreceiver_SOURCES = capt_sched.c capture_sdrplay.c capture_rtlsdr.c iq_pipeline.c message_store.c decoder.C fir0cpp.C fir1cpp.C fir2cpp.C fir3cpp.C nav_b_sm.C nav_sched.C capt_sched.h capture_options.h capture_sdrplay.h capture_rtlsdr.h iq_pipeline.h decoder.h fir0cpp.h fir1cpp.h fir2cpp.h fir3cpp.h message_store.h nav_b_sm.h nav_sched.h wav.c
AM_CFLAGS= -I/usr/local/lib  -I/usr/local/include
navtexreceiver_LDADD =  -L/usr/local/lib -lrtlsdr -lcjson -ldl -lm -lsqlite3
navtexreceiver_LDFLAGS =  -pthread 
#pkgdata_DATA = Navtex.db

navtexdatadir = $(datadir)/navtex
nodist_navtexdata_DATA = Navtex.db

navtexstatedir = /var/lib/navtex
navtexdbfile = $(navtexstatedir)/Navtex.db

AM_CPPFLAGS = -DDATA_FILE=\"$(navtexdbfile)\"


# Distribute the script with the source package
EXTRA_DIST = generate_db.sh

# Rule to build the empty database
all-local: Navtex.db

Navtex.db:
	@echo "Generating empty SQLite database..."
	$(srcdir)/generate_db.sh

install-data-hook:
	@if test -z "$(DESTDIR)"; then \
		$(MKDIR_P) "$(navtexstatedir)"; \
		if test ! -e "$(navtexdbfile)"; then \
			$(INSTALL_DATA) "$(builddir)/Navtex.db" "$(navtexdbfile)"; \
		fi; \
	fi
