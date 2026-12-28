CC = gcc
WINDRES = windres
CFLAGS = -O2 -Wall -Wextra -municode -mwindows
LDLIBS = -lcomctl32 -lcomdlg32 -lgdi32 -luser32

all: jhf2shx.exe

res/jhf2shx.res: res/jhf2shx.rc res/jhf2shx.manifest
	$(WINDRES) res/jhf2shx.rc -O coff -o $@

jhf2shx.exe: src/jhf2shx.c res/jhf2shx.res
	$(CC) $(CFLAGS) src/jhf2shx.c res/jhf2shx.res -o $@ $(LDLIBS)

clean:
	rm -f jhf2shx.exe res/jhf2shx.res

.PHONY: all clean
