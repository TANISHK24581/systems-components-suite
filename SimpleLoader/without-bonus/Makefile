subdir = loader test

all:
	for dir in $(subdir); do $(MAKE) -C $$dir; done

clean:
	for dir in $(subdir); do $(MAKE) -C $$dir clean; done
