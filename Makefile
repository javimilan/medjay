# MedJay 2.0: shortcuts from the repository root.
# The real build lives in software/Makefile. On Windows run these from Git Bash
# with mingw32-make instead of make.
#
#   make test        build and run the 65 unit tests
#   make sim         run the 27 mission scenarios and print the summary table
#   make demo        tests, then the scenario table, then every event of one
#                    scenario (SCENARIO=hemorragia20 by default)
#   make links       check that every local link in web/ points to a file
#   make clean       remove build outputs
#
# QNX targets (need the QNX SDP 8.0 environment): see docs/CODELAB.md.

SCENARIO ?= hemorragia20

.PHONY: all test sim demo links clean

all:
	$(MAKE) -C software

test:
	$(MAKE) -C software prueba

sim:
	$(MAKE) -C software sim

demo: test sim
	cd software && ./bin/sim_mision $(SCENARIO)

links:
	node tools/check-links.mjs web

clean:
	$(MAKE) -C software clean
