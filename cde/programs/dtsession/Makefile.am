MAINTAINERCLEANFILES = Makefile.in

bin_PROGRAMS = dtsession

# Touchscreen gestures (XInput 2.2 + XTest), when available
if HAVE_XI_TOUCH
bin_PROGRAMS += dttouch
dttouch_SOURCES = dttouch.c
dttouch_LDADD = -lXi -lXtst $(XTOOLLIB)
endif

# The Windows key alone opens the application menu (XInput 2)
if HAVE_XI2
bin_PROGRAMS += dtsuperkey
dtsuperkey_SOURCES = dtsuperkey.c
dtsuperkey_LDADD = -lXi $(XTOOLLIB)
endif

bin_SCRIPTS = dtsession_res dtbrowsertheme

# Named by the python3 configure found; "/usr/bin/env python3" without one.
EXTRA_DIST = dtbrowsertheme.in
dtbrowsertheme: dtbrowsertheme.in Makefile
	if test -n "$(PYTHON3)"; then \
	    sed '1s|^#!/usr/bin/env python3$$|#!$(PYTHON3)|' $(srcdir)/dtbrowsertheme.in > $@.tmp; \
	else cp $(srcdir)/dtbrowsertheme.in $@.tmp; fi
	mv -f $@.tmp $@

# Laptop keys and lock-before-sleep (see Xsession.d/0070.dtmodern)
dist_bin_SCRIPTS = dtwatch dtscale dthwkeys dtmixer dtscreenshot dtsleeplock dtcompositor dtpower dtaltwm dtaltwm-i3config dtwayland \
		   dtxfwmtheme dttaskmgr dtkeyboard dtmodernapp dtxsettings dtsandboxtheme dtterminal \
		   dtdisplays dtgamescope \
		   dtnotify dtclipboard dtmedia \
		   dtnightlight dtupdate dtbranding dtnested dtmaxx

# freedesktop.org entries for CDE's own applications, so the
# application menu (dtappfind) files them in the usual categories.
# maxx-*.desktop: programs of the MaXX Interactive Desktop, run through
# dtmaxx; their TryExec hides them when /opt/MaXX is not installed.
# Xsession.d/0070.dtmodern adds this share folder to XDG_DATA_DIRS in
# CDE sessions only (OnlyShowIn=CDE as well).
cdeappsdir = $(CDE_INSTALLATION_TOP)/share/applications
dist_cdeapps_DATA = applications/cde-dtappmgr.desktop \
	applications/cde-dtbuilder.desktop \
	applications/cde-dtcalc.desktop \
	applications/cde-dtcm.desktop \
	applications/cde-dtdisplays.desktop \
	applications/cde-dtfile.desktop \
	applications/cde-dthelpview.desktop \
	applications/cde-dticon.desktop \
	applications/cde-dtmail.desktop \
	applications/cde-dtnested.desktop \
	applications/cde-dtpad.desktop \
	applications/cde-dtprintinfo.desktop \
	applications/cde-dtscreenshot.desktop \
	applications/cde-dtstyle.desktop \
	applications/cde-dttaskmgr.desktop \
	applications/cde-dtterminal.desktop \
	applications/maxx-winterm.desktop \
	applications/maxx-xnedit.desktop \
	applications/maxx-fm.desktop \
	applications/maxx-imgviewer.desktop \
	applications/maxx-sceneviewer.desktop \
	applications/maxx-iconsmith.desktop \
	applications/maxx-gr_osview2.desktop \
	applications/maxx-gmemusage.desktop \
	applications/maxx-xsensors.desktop

# xdg-desktop-portal back-ends for CDE sessions; found through
# XDG_DATA_DIRS like the entries above.
cdeportaldir = $(CDE_INSTALLATION_TOP)/share/xdg-desktop-portal
dist_cdeportal_DATA = cde-portals.conf

# xfwm4 defaults for CDE sessions (Xsession.d/0070.dtmodern)
xfconfdir = $(CDE_INSTALLATION_TOP)/config/xdg/xfce4/xfconf/xfce-perchannel-xml
dist_xfconf_DATA = xfwm4.xml

if HAS_PAM_LIBRARY
DTPAMSVCLIB = $(LIBPAMSVC)
else
DTPAMSVCLIB =
endif

dtsession_CFLAGS = -DCDE_INSTALLATION_TOP=\"$(CDE_INSTALLATION_TOP)\" \
-DCDE_DATA_TOP=\"$(CDE_DATA_TOP)\" \
          -DCDE_CONFIGURATION_TOP=\"$(CDE_CONFIGURATION_TOP)\" \
	  -Ddtsession

dtsession_SOURCES = SmMain.c SmHelp.c SmGlobals.c SmCommun.c		\
	SmError.c SmProperty.c SmProtocol.c SmSave.c SmScreen.c		\
	SmRestore.c SmUI.c SmWindow.c SmLock.c SrvPalette.c		\
	SrvFile_io.c SmStrDefs.c SmConMgmt.c SmXSMP.c SmAuth.c		\
	SmWatch.c SmProp.c SmDB.c SmDbus.c SmDbus.h OWsync.h SmGlobals.h SmProperty.h	\
	SmScreen.h SmXSMP.h SmAuth.h Sm.h SmProp.h SmUI.h		\
	SrvFile_io.h SmCommun.h SmHelp.h SmProtocol.h SmWatch.h Srv.h	\
	SmConMgmt.h SmHftRing.h SmResource.h SmWindow.h SrvPalette.h	\
	SmDB.h SmLock.h SmRestore.h SmXdef.h SmError.h			\
	SmMigResources.h SmSave.h SmXrm.h


dtsession_LDADD = $(top_builddir)/lib/DtSvc/libDtSvcSys.la $(DTCLIENTLIBS) $(XTOOLLIB) $(DTPAMSVCLIB)

# org.freedesktop.ScreenSaver on the session bus (optional)
if HAVE_DBUS
dtsession_CFLAGS += $(DBUS_CFLAGS)
dtsession_LDADD += $(DBUS_LIBS)
endif

if SOLARIS
dtsession_SOURCES += OWsync.c
dtsession_LDADD += -lelf
endif

if LINUX
dtsession_CFLAGS += -DUSE_X11SSEXT
dtsession_LDADD += $(TIRPCLIB) -lXss
endif

if BSD
dtsession_CFLAGS += -DUSE_X11SSEXT
dtsession_LDADD +=  -lXss
endif

# Honor the same X11 client directory as dtlogin and dtimsstart.
XRDB = $(if $(XBINDIR),$(XBINDIR)/xrdb,@XRDB@)

DTSM_CMD1 = $(CDE_INSTALLATION_TOP)/bin/dtaction OpenHomeDir
DTSM_CMD2 = $(CDE_INSTALLATION_TOP)/bin/dtfile -dir ~ -geometry +700+0
DTSM_CMD4 = $(CDE_INSTALLATION_TOP)/bin/dthelpview -helpVolume Intromgr
DTSM_CMD5 = $(CDE_INSTALLATION_TOP)/bin/dtaction Dthelpgen_delay

LOCAL_CPP_DEFINES = -DCDE_CONFIGURATION_TOP=$(CDE_CONFIGURATION_TOP) \
		    -DCDE_INSTALLATION_TOP=$(CDE_INSTALLATION_TOP) \
		    -DCDE_DATA_TOP=$(CDE_DATA_TOP) \
		    -DKORNSHELL=$(KSH) \
		    -DDTSM_CMD1="\"$(DTSM_CMD1)\"" \
		    -DDTSM_CMD2="\"$(DTSM_CMD2)\"" \
		    -DDTSM_CMD4="\"$(DTSM_CMD4)\"" \
		    -DDTSM_CMD5="\"$(DTSM_CMD5)\""

SUBDIRS = config

if LINUX
LOCAL_CPP_DEFINES += -Dlinux -D__linux__
endif

if FREEBSD
LOCAL_CPP_DEFINES += -DFREEBSD -D__FreeBSD__
endif

if SOLARIS
LOCAL_CPP_DEFINES += -Dsun
endif

if OPENBSD
LOCAL_CPP_DEFINES += -D__OpenBSD__
endif

if NETBSD
LOCAL_CPP_DEFINES += -D__NetBSD__
endif

if BSD
LOCAL_CPP_DEFINES += -DCSRG_BASED
endif


BUILT_SOURCES = Dtsession dtloadresources dtsession.msg sys.font	\
	sys.resources sys.resources.ive sys.session sys.session.ive
CLEANFILES = $(BUILT_SOURCES) dtloadresources.tmp dtloadresources.out \
	dtbrowsertheme

Dtsession: Dtsession.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

dtsession_res: dtloadresources
	$(RM) $@
	$(LN_S) $< $@

# Substitute the executable after preprocessing: directory components
# such as "linux" must not be expanded as preprocessor macros.
xrdb_replacement = $(subst |,\|,$(subst &,\&,$(XRDB)))

dtloadresources: dtloadresources.src
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@.tmp
	$(SED) -e 's|CDE_XRDB_PROGRAM|$(xrdb_replacement)|g' $@.tmp > $@.out
	chmod 755 $@.out
	mv $@.out $@
	$(RM) $@.tmp

dtsession.msg: dtsession.msg.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

sys.font: sys.font.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

sys.resources: sys.resources.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

sys.resources.ive: sys.resources.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) -DIVE $< > $@

sys.session: sys.session.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

sys.session.ive: sys.session.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) -DIVE $< > $@


if INSTALL_DTSESSION_SETUID
install-exec-hook:
if REQUIRE_DTSESSION_SETUID
	chown root "$(DESTDIR)$(bindir)/dtsession" && \
	    chmod 4755 "$(DESTDIR)$(bindir)/dtsession"
else
	-chown root "$(DESTDIR)$(bindir)/dtsession" && \
	    chmod 4755 "$(DESTDIR)$(bindir)/dtsession"
endif
endif

# Clanker: setuid / network program; PIE where the compiler isn't PIE by
# default (empty otherwise, see configure.ac)
dtsession_CFLAGS += $(PIE_CFLAGS)
dtsession_LDFLAGS = $(PIE_LDFLAGS)
