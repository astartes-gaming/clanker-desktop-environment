MAINTAINERCLEANFILES = Makefile.in

bin_PROGRAMS = dtstyle dttouchpad dtaccess dtappfind dticontheme

dtstyle_CPPFLAGS = -DCDE_CONFIGURATION_TOP=\"$(CDE_CONFIGURATION_TOP)\"	\
	-DCDE_INSTALLATION_TOP=\"$(CDE_INSTALLATION_TOP)\" -I../dthelp	\
	-DCDE_DATA_TOP=\"$(CDE_DATA_TOP)\" \
	$(DT_INCDIR)

dtstyle_LDADD = $(DTCLIENTLIBS) $(XILIB) $(XTOOLLIB)

dtstyle_SOURCES = Main.c MainWin.c Font.c Audio.c Startup.c Mouse.c	\
		  Laptop.c Laptop.h \
		  SaveRestore.c Backdrop.c Screen.c Keyboard.c		\
		  ColorMain.c ColorPalette.c ColorFile.c ColorEdit.c	\
		  Resource.c Protocol.c Dtwm.c Help.c HelpCB.c		\
		  I18nMain.c I18nEnv.c I18nUtil.c Audio.h ColorMain.h	\
		  Help.h Keyboard.h OWsync.h Screen.h Backdrop.h	\
		  ColorPalette.h I18nEnv.h Main.h Protocol.h		\
		  Startup.h ColorEdit.h Dtwm.h I18nMain.h MainWin.h	\
		  Resource.h ColorFile.h Font.h I18nUtil.h Mouse.h	\
		  SaveRestore.h ExtTheme.c ExtTheme.h Touchpad.c Touchpad.h Access.c Access.h \
		  SysCmd.c SysCmd.h SysPanels.c SysPanels.h search.c search.h

EXTRA_DIST = SysPanelsMore.c PanelApps.c

# Applies the touchpad settings at login (Xsession.d/0070.dtmodern).
dttouchpad_SOURCES = dttouchpad.c Touchpad.c Touchpad.h
dttouchpad_LDADD = $(XILIB) $(XTOOLLIB)

# Applies Settings > Accessibility at login (XKB AccessX)
dtaccess_SOURCES = dtaccess.c Access.c Access.h
dtaccess_LDADD = $(XTOOLLIB)

# CDE's icons as an icon theme for GTK and Qt (Settings > Session > Icons)
dticontheme_SOURCES = dticontheme.c
dticontheme_CPPFLAGS = -DCDE_INSTALLATION_TOP=\"$(CDE_INSTALLATION_TOP)\"
dticontheme_LDADD = $(PNGLIB) $(XTOOLLIB)

# Find and start an application by typing (Workspace menu, Front Panel)
dtappfind_SOURCES = dtappfind.c applist.c applist.h search.c search.h
dtappfind_CPPFLAGS = -DCDE_LOGFILES_TOP=\"$(CDE_LOGFILES_TOP)\" \
	-DCDE_INSTALLATION_TOP=\"$(CDE_INSTALLATION_TOP)\" $(DT_INCDIR)
dtappfind_LDADD = $(DTCLIENTLIBS) $(PNGLIB) $(XTOOLLIB)

if SOLARIS
dtstyle_SOURCES += OWsync.c
endif

LOCAL_CPP_DEFINES = -DCDE_INSTALLATION_TOP=${prefix} \
-DCDE_DATA_TOP=${prefix}

CPP_TARGETS = Dtstyle Backdrops Palettes

BUILT_SOURCES = $(CPP_TARGETS)
CLEANFILES = $(CPP_TARGETS)

Dtstyle: Dtstyle.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

Backdrops: Backdrops.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

Palettes: Palettes.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@


