MAINTAINERCLEANFILES = Makefile.in

dist_bin_SCRIPTS = dtopen dtpkgfind dtrunapp dtappadd

LOCAL_CPP_DEFINES = -DCDE_INSTALLATION_TOP=$(CDE_INSTALLATION_TOP) \
-DCDE_DATA_TOP=$(CDE_DATA_TOP) \
		-DCDE_CONFIGURATION_TOP=$(CDE_CONFIGURATION_TOP) \
		-DKORNSHELL=$(KSH)

BUILT_SOURCES = dtopen dtpkgfind dtrunapp dtappadd
CLEANFILES = $(BUILT_SOURCES)

dtopen: dtopen.src
	$(RM) $@
	$(GENCPP) -P -DXCOMM=# $(LOCAL_CPP_DEFINES) $< > $@

# Not through cpp: the shell patterns (image/*) look like C comments to it.
dtpkgfind: dtpkgfind.src
	$(RM) $@
	sed -e 's|^XCOMM|#|' \
	    -e 's|CDE_INSTALLATION_TOP|$(CDE_INSTALLATION_TOP)|g' $< > $@
	chmod +x $@

dtrunapp: dtrunapp.src
	$(RM) $@
	sed -e 's|^XCOMM|#|' \
	    -e 's|CDE_INSTALLATION_TOP|$(CDE_INSTALLATION_TOP)|g' $< > $@
	chmod +x $@

dtappadd: dtappadd.src
	$(RM) $@
	sed -e 's|^XCOMM|#|' \
	    -e 's|CDE_INSTALLATION_TOP|$(CDE_INSTALLATION_TOP)|g' $< > $@
	chmod +x $@

install-data-hook:
	$(RM) $(DESTDIR)$(bindir)/dtopen_*
	cd $(DESTDIR)$(bindir) && $(LN_S) dtopen dtopen_video
	cd $(DESTDIR)$(bindir) && $(LN_S) dtopen dtopen_image
	cd $(DESTDIR)$(bindir) && $(LN_S) dtopen dtopen_ps
	cd $(DESTDIR)$(bindir) && $(LN_S) dtopen dtopen_pdf
