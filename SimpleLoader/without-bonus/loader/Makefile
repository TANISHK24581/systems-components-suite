bindir = ../bin
src = loader.c
out = $(bindir)/loader

all: $(out)

$(out): $(src) loader.h
	mkdir -p $(bindir)
	gcc -m32 -o $(out) $(src)

clean:
	rm -f $(out)
