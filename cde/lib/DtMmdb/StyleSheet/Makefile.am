MAINTAINERCLEANFILES = Makefile.in

noinst_LTLIBRARIES = libStyleSheet.la

libStyleSheet_la_CXXFLAGS = -DEXPAND_TEMPLATES -DCDE_NEXT -I..

libStyleSheet_la_SOURCES = Attribute.C \
			   AttributeList.C \
			   BitVector.C \
			   DocParser.C \
			   Element.C \
			   Expression.C \
			   Feature.C \
			   FeatureDefDictionary.C \
			   FeatureSet.C \
			   FeatureValue.C \
			   PathQualifier.C \
			   PathTable.C \
			   RendererHCV.C \
			   Resolver.C \
			   ResolverStack.C \
			   SSPath.C \
			   SSTemplates.C \
			   StyleSheet.C \
			   StyleSheetExceptions.C \
			   SymTab.C \
			   VariableTable.C \
			   defParser.C \
			   defToken.C \
			   style.C \
			   tokenStyle.C

AM_YFLAGS = -l -d
AM_LFLAGS = -8 -s

CLEANFILES = defParser.C \
	     defParser.tab.h \
	     defToken.C \
	     style.C \
	     style.tab.h \
	     tokenStyle.C

defParser.C: defParser.yy
	$(YACC) $(AM_YFLAGS) -p defParser -b defParser -o defParser.tab.c $<
	mv defParser.tab.c $@

defToken.C: defToken.ll
	$(LEX) $(AM_LFLAGS) -P defParser -o $@ $<

style.C: style.yy
	$(YACC) $(AM_YFLAGS) -p style -b style -o style.tab.c $<
	mv style.tab.c style.C

tokenStyle.C: tokenStyle.ll
	$(LEX) $(AM_LFLAGS) -P style -o $@ $<

# The scanners include the parsers' headers, which bison writes beside
# the parser source.  Built first, so that a parallel make (make -jN)
# never compiles a scanner before its header exists.
BUILT_SOURCES = defParser.tab.h style.tab.h

defParser.tab.h: defParser.C
	@test -f $@ || { rm -f defParser.C; $(MAKE) $(AM_MAKEFLAGS) defParser.C; }

style.tab.h: style.C
	@test -f $@ || { rm -f style.C; $(MAKE) $(AM_MAKEFLAGS) style.C; }

EXTRA_DIST = \
    defParser.yy \
    defToken.ll \
    style.yy \
    tokenStyle.ll

noinst_HEADERS = \
    Attribute.h \
    AttributeList.h \
    BitVector.h \
    Debug.h \
    Feature.h \
    FeatureDefDictionary.h \
    PathQualifier.h \
    PathTable.h \
    RendererHCV.h \
    ResolverStack.h \
    StyleSheet.h \
    StyleSheetExceptions.h \
    SymTab.h \
    Types.h
