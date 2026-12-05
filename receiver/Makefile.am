bin_PROGRAMS = navtexreceiver
navtexreceiver_SOURCES = capt_sched.c  message_store.c  decoder.C  fir1cpp.C  fir2cpp.C  fir3cpp.C  nav_b_sm.C  nav_sched.C capt_sched.h  decoder.h  fir1cpp.h  fir2cpp.h  fir3cpp.h  message_store.h  nav_b_sm.h  nav_sched.h wav.c wav.h iq_source.h rtl_source.c rtl_decim.c rtl_decim.h sdr_inuse.c sdr_inuse.h file_source.c kiwi_source.c kiwi_proto.c kiwi_proto.h
AM_CFLAGS= -I/usr/local/lib  -I/usr/local/include
navtexreceiver_LDADD =  -L/usr/local/lib $(RECEIVER_LIBS)  -lcjson -ldl -lm -lsqlite3
navtexreceiver_LDFLAGS =  -pthread 
#pkgdata_DATA = Navtex.db

# make check: the decimator of the RTL-SDR source
check_PROGRAMS = test_rtl_decim test_inuse
TESTS = test_rtl_decim test_inuse
test_inuse_SOURCES = test_inuse.c sdr_inuse.c sdr_inuse.h
test_rtl_decim_SOURCES = test_rtl_decim.c rtl_decim.c rtl_decim.h
test_rtl_decim_LDADD = -lm

navtexdir = /opt/Navtex/

AM_CPPFLAGS = -DDATA_FILE=\"/opt/Navtex/Navtex.db\"


# Distribute the script with the source package
EXTRA_DIST = generate_db.sh

# Rule to build the empty database
all-local: Navtex.db

Navtex.db:
	@echo "Generating empty SQLite database..."
	./generate_db.sh

# Install the database only when there is none: reinstalling must not wipe
# the stored messages and the configuration. The directory and the database
# belong to the user who ran "sudo make install" (or to root), not to everyone.
install-data-hook: all-local
	$(MKDIR_P) $(DESTDIR)$(navtexdir)
	@if [ -f $(DESTDIR)$(navtexdir)/Navtex.db ]; then \
	  echo "Keeping the existing $(DESTDIR)$(navtexdir)/Navtex.db"; \
	else \
	  $(INSTALL_DATA) Navtex.db $(DESTDIR)$(navtexdir)/Navtex.db; \
	fi
	@chmod 775 $(DESTDIR)$(navtexdir)
	@chmod 664 $(DESTDIR)$(navtexdir)/Navtex.db
	@# whose they are: who ran "sudo make install"; in a root session, the user tools/instalar-servicios.sh noted down
	@if [ -z "$(DESTDIR)" ] && [ "$$(id -u)" = 0 ] && { [ -z "$$SUDO_USER" ] || [ "$$SUDO_USER" = root ]; }; then \
	  echo "AVISO: sesion de root. Instale con su usuario normal y sudo (sudo make install): como root las carpetas pueden quedar a nombre de root y los servicios no podran escribir en ellas." >&2; \
	fi
	@if [ -z "$(DESTDIR)" ]; then \
	  U="$$SUDO_USER"; \
	  if [ -z "$$U" ] || [ "$$U" = root ]; then U="$$(sed -n 's/^USUARIO=//p' /usr/local/share/navtex/actualizar.conf 2>/dev/null | head -1)"; fi; \
	  if [ -n "$$U" ] && id "$$U" >/dev/null 2>&1; then chown "$$U" $(navtexdir) $(navtexdir)/Navtex.db; fi; \
	fi

CLEANFILES = Navtex.db
