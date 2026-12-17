include ${BLDDIR}/Makefile.config

CPPFLAGS := -I${SRCDIR} -I${EXTDIR} ${CPPFLAGS}

.PHONY: all clean distclean echo

SRCS := ${EXTDIR}/mkfit-geom-cms-phase1/CMS-phase1.cc ${EXTDIR}/mkfit-geom-cms-phase2/CMS-phase2.cc
SRCB := $(notdir ${SRCS})
DEPS := $(SRCB:.cc=.d)
OBJS := $(SRCB:.cc=.o)

TGTS := $(basename ${OBJS})
TGTS := $(addprefix ../, $(addsuffix .so, ${TGTS}))

GEO_phase1_BIN = ../CMS-phase1.bin
GEO_phase2_BIN = ../CMS-phase2.bin
GEO_phase2_DUMP = CMS-phase2.bin-v9-Run4D121

vpath %.cc ${EXTDIR}/mkfit-geom-cms-phase1 ${EXTDIR}/mkfit-geom-cms-phase2

all: ${TGTS} ${GEO_phase1_BIN} ${GEO_phase2_BIN}

%.o: %.cc %.d
	${CXX} ${CPPFLAGS} ${CXXFLAGS} ${VEC_HOST} -c -o $@ $<

%.d: %.cc
	${MAKEDEPEND} -o $@ $<

../%.so: %.o
	${CXX} -shared -L.. -lMkFitCore -o $@ $<

${GEO_phase1_BIN}:
	curl http://xrd-cache-1.t2.ucsd.edu/matevz/PKF/CMS-phase1.bin -o $@

# The D121 geometry dump in format 6 (with the module pitch), CMSSW_20_1_0_pre6's material, 2026-12-15.
# CMS-phase2.bin links to it, so a build directory with an older dump switches at the next make.
../${GEO_phase2_DUMP}:
	curl -f http://xrd-cache-1.t2.ucsd.edu/matevz/PKF/${GEO_phase2_DUMP} -o $@

${GEO_phase2_BIN}: ../${GEO_phase2_DUMP}
	ln -sfn ${GEO_phase2_DUMP} $@

ifeq ($(filter clean distclean, ${MAKECMDGOALS}),)
include ${DEPS}
endif

clean:
	-rm -f *.so *.o *.om *.d *.optrpt

distclean: clean
	-rm -f ${TGTS}

echo:
	@echo SRCS = ${SRCS}
	@echo DEPS = ${DEPS}
	@echo OBJS = ${OBJS}
