# make -> launchd (a Mach-O x86_64 program; needs llvm21 with ld64.lld)
LD=/usr/local/llvm21/bin/ld64.lld
CC=cc
# the one launchd: the Mach bootstrap (launchd.c) with the duties of process 1 (pid1/)
SUP_CFLAGS=--target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-incompatible-library-redeclaration
launchd: launchd.o pid1.o plist.o libSystem.tbd
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ launchd.o pid1.o plist.o -L. -lSystem
pid1.o: pid1/pid1.c pid1/darwin.h pid1/plist.h sup.h caltime.h
	$(CC) $(SUP_CFLAGS) -c pid1/pid1.c -o $@
plist.o: pid1/plist.c pid1/darwin.h pid1/plist.h
	$(CC) $(SUP_CFLAGS) -c pid1/plist.c -o $@
launchd.o: launchd.c sup.h caltime.h
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c launchd.c -o $@
clean:
	rm -f launchd launchd.o lookuptest bsexec domjob demand *.o
lookuptest: lookuptest.o libSystem.tbd
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ lookuptest.o -L. -lSystem
lookuptest.o: lookuptest.c
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c lookuptest.c -o $@
xpcmulti: test/xpcmulti.c test/libSystem.tbd
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c test/xpcmulti.c -o test/xpcmulti.o
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ test/xpcmulti.o -Ltest -lSystem
bsexec: bsexec.o libSystem.tbd
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ bsexec.o -L. -lSystem
bsexec.o: bsexec.c
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c bsexec.c -o $@
domjob: domjob.o libSystem.tbd
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ domjob.o -L. -lSystem
domjob.o: domjob.c
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c domjob.c -o $@
all: launchd lookuptest bsexec domjob demand
demand: test/demand.c libSystem.tbd
	$(CC) --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c test/demand.c -o demand.o
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ demand.o -L. -lSystem
