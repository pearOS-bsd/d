# make -> launchd (a Mach-O x86_64 program; needs llvm21 with ld64.lld)
LD=/usr/local/llvm21/bin/ld64.lld
CC=cc
launchd: launchd.o libSystem.tbd
	$(LD) -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o $@ launchd.o -L. -lSystem
launchd.o: launchd.c caltime.h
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
