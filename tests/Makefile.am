AUTOMAKE_OPTIONS = subdir-objects

noinst_PROGRAMS = test-seq test-path test-pac test-pathdb test-features \
		  test-nn4 test-events

test_seq_SOURCES = test-seq.c ../src/seq.c ../src/seq.h \
		   ../src/pavl.c ../src/pavl.h ../src/map.c ../src/map.h \
		   ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h

test_path_SOURCES = test-path.c ../src/path.c ../src/path.h \
		    ../src/timespec.c ../src/timespec.h \
		    ../src/dlist.c ../src/dlist.h \
		    ../src/pavl.c ../src/pavl.h ../src/map.c ../src/map.h \
		    ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h

test_pathdb_SOURCES = test-pathdb.c ../src/path.c ../src/path.h \
		      ../src/timespec.c ../src/timespec.h \
		      ../src/dlist.c ../src/dlist.h \
		      ../src/pavl.c ../src/pavl.h ../src/map.c ../src/map.h \
		      ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h

test_pac_SOURCES = test-pac.c ../src/prevcalc.c ../src/prevcalc.h \
		   ../src/sw.c ../src/sw.h \
		   ../src/timespec.c ../src/timespec.h \
		   ../src/dlist.c ../src/dlist.h \
		   ../src/pavl.c ../src/pavl.h ../src/map.c ../src/map.h \
		   ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h

test_features_SOURCES = test-features.c ../src/featcalc.c ../src/featcalc.h \
			../src/timespec.c ../src/timespec.h \
			../src/sw.c ../src/sw.h \
			../src/map.c ../src/map.h ../src/pavl.c ../src/pavl.h \
			../src/dlist.c ../src/dlist.h \
			../src/path.c ../src/path.h \
			../src/prevcalc.c ../src/prevcalc.h \
			../src/log.c ../src/log.h \
			../src/cyc.c ../src/cyc.h \
			../src/opts.c ../src/opts.h

test_nn4_SOURCES = test-nn4.c ../src/nn4.c ../src/nn4.h \
		   ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h \
		   ../src/opts.c ../src/opts.h \
		   ../src/timespec.c ../src/timespec.h

test_events_SOURCES = test-events.c ../src/path.c ../src/path.h \
		    ../src/timespec.c ../src/timespec.h \
		    ../src/dlist.c ../src/dlist.h \
		    ../src/pavl.c ../src/pavl.h ../src/map.c ../src/map.h \
		    ../src/log.c ../src/log.h ../src/cyc.c ../src/cyc.h \
		    ../src/events.c ../src/events.h


clean-local:
	-rm -rf test-pac.log.*
	-rm -rf test-path.log.*
	-rm -rf test-pathdb.log.*
	-rm -rf test-seq.log.*
	-rm -rf test-features.log.*
	-rm -rf test-nn4.log.*
	-rm -rf test-events.log.*

test:
	./test-path
	./test-pathdb
	./test-pac
	./test-features
	./test-nn4
	./test-seq
	./test-events

test-valgrind:
	valgrind --leak-check=full --show-reachable=yes ./test-path
	valgrind --leak-check=full --show-reachable=yes ./test-pathdb
	valgrind --leak-check=full --show-reachable=yes ./test-pac
	valgrind --leak-check=full --show-reachable=yes ./test-features
	valgrind --leak-check=full --show-reachable=yes ./test-nn4
	valgrind --leak-check=full --show-reachable=yes ./test-seq
	valgrind --leak-check=full --show-reachable=yes ./test-events
