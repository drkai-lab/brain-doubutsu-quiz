CEGCC ?= $(HOME)/workspace/tools/cegcc/cegcc/bin/arm-mingw32ce-gcc

all: build/AppMain_.exe

build/AppMain_.exe: src/quiz.c src/glyphs.h src/sounds.h src/species.h
	mkdir -p build
	$(CEGCC) -Wall -Wextra -O2 -march=armv5tej -mcpu=arm926ej-s -static -s -o $@ src/quiz.c

preview: src/quiz.c src/glyphs.h src/species.h
	mkdir -p preview
	gcc -O2 -Wall -Wextra -DHOST_PREVIEW -o preview/quiz_host src/quiz.c
	./preview/quiz_host

assets:
	python3 tools/make_assets.py

package: build/AppMain_.exe
	rm -rf dist
	mkdir -p "dist/アプリ/どうぶつクイズ"
	cp third_party/exeopener.exe "dist/アプリ/どうぶつクイズ/AppMain.exe"
	cp build/AppMain_.exe "dist/アプリ/どうぶつクイズ/AppMain_.exe"
	cp photos/photos.bin "dist/アプリ/どうぶつクイズ/photos.bin"
	cp PHOTO_CREDITS.md dist/PHOTO_CREDITS.md
	cp docs/README.txt dist/README.txt
	touch "dist/アプリ/どうぶつクイズ/index.din" "dist/アプリ/どうぶつクイズ/AppMain.cfg" "dist/アプリ/どうぶつクイズ/AppMain_.cfg"

# ZIP must carry the UTF-8 filename flag or Japanese folder names mojibake
# on Windows; Info-ZIP here does not set it, so package via Python zipfile.
zip: package
	cp third_party/exeopener-LICENSE.txt dist/exeopener-LICENSE.txt
	python3 tools/make_zip.py
