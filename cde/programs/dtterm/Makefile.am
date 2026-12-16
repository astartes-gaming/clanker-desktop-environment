MAINTAINERCLEANFILES = Makefile.in

bin_PROGRAMS = dtterm

dtterm_LDADD = $(LIBTERM) $(DTCLIENTLIBS) $(XTOOLLIB) 

if BSD
dtterm_LDADD += -lutil
endif

if HAS_UTEMPTER_LIBRARY
dtterm_LDADD += -lutempter
endif

dtterm_CFLAGS = -I$(top_builddir)/lib/DtTerm/TermPrim	\
	-I$(top_builddir)/lib/DtTerm/Term			\
	-I$(top_builddir)/lib/DtTerm/TermView	\
	$(DT_INCDIR) \
	-DSUN_TERMINAL_SERVER

dtterm_SOURCES = DtTermLogit.c DtTermMain.c DtTermFallBackResources.c	\
		 sunDtTermServer.c DtTermSyntax.c DtTermLogit.h		\
		 DtTermMain.h DtTermServer.h DtTermSyntax.h

CPP_TARGETS = dtterm.ti DtTermFallBackResources.c.src	\
	DtTermFallBackResources.c Dtterm.ad

BUILT_SOURCES = $(CPP_TARGETS)
CLEANFILES = $(CPP_TARGETS)

TRADCPP = $(top_builddir)/util/tradcpp/tradcpp

$(TRADCPP):
	$(MAKE) -C $(top_builddir)/util/tradcpp tradcpp

cfgdir = $(CDE_DATA_TOP)/config
dist_cfg_DATA = dtterm.ti
EXTRA_DIST = terminfoChecklist terminfoCreate install-terminfo.sh

Dtterm.ad: Dtterm.ad.src $(TRADCPP)
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $< > $@

DtTermFallBackResources.c.src: Dtterm.ad.src $(TRADCPP)
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# -DFALLBACK_RESOURCES $< > $@

DtTermFallBackResources.c: DtTermFallBackResources.c.src
	$(RM) $@
	./mkfallbk < DtTermFallBackResources.c.src > $@

dtterm.ti: terminfoChecklist terminfoCreate $(TRADCPP)
	$(RM) $@
	CPP="$(GENCPP)" $(SHELL) "$(srcdir)/terminfoCreate" < "$<" > "$@"

.PHONY: install-terminfo
# Ports run this after "make install" (OpenBSD's with
# TERMINFO=$(terminfodir)); that database is the one install-data-hook
# below has already filled, so there is nothing left to do for it.
install-terminfo: dtterm.ti
	@if test "$(TERMINFO)" = "$(terminfodir)" && \
	    test -d "$(DESTDIR)$(terminfodir)"; then \
	    echo "install-terminfo: dtterm is already in $(terminfodir) (make install)"; \
	else \
	    $(SHELL) "$(srcdir)/install-terminfo.sh" "$(TIC)" "$(DESTDIR)" "$(TERMINFO)" "$<"; \
	fi

# The compiled terminfo entry (dtterm points TERMINFO_DIRS at it), for
# systems whose terminfo database has no "dtterm".
terminfodir = $(CDE_INSTALLATION_TOP)/share/terminfo

install-data-hook: dtterm.ti
	if test "$(TIC)" != ":"; then \
	    $(MKDIR_P) $(DESTDIR)$(terminfodir) && \
	    $(TIC) -x -o $(DESTDIR)$(terminfodir) $<; \
	fi

uninstall-hook:
	rm -rf $(DESTDIR)$(terminfodir)/d/dtterm $(DESTDIR)$(terminfodir)/64/dtterm

install-exec-hook:
if INSTALL_DTTERM_SETUID
if REQUIRE_DTTERM_SETUID
	chown root "$(DESTDIR)$(bindir)/dtterm"
	chmod 4755 "$(DESTDIR)$(bindir)/dtterm"
else
	-chown root "$(DESTDIR)$(bindir)/dtterm" && chmod 4755 "$(DESTDIR)$(bindir)/dtterm"
endif
else
	chmod 0755 "$(DESTDIR)$(bindir)/dtterm"
endif

# Clanker: setuid / network program; PIE where the compiler isn't PIE by
# default (empty otherwise, see configure.ac)
dtterm_CFLAGS += $(PIE_CFLAGS)
dtterm_LDFLAGS = $(PIE_LDFLAGS)
