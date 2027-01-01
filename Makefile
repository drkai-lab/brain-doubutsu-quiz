CEGCC ?= $(HOME)/workspace/tools/cegcc/cegcc/bin/arm-mingw32ce-gcc

all: build/AppMain_.exe

build/AppMain_.exe: src/quiz.c src/glyphs.h src/sounds.h src/species.h src/species_fish.h
	mkdir -p build
	$(CEGCC) -Wall -Wextra -O2 -march=armv5tej -mcpu=arm926ej-s -static -s -o $@ src/quiz.c

preview: src/quiz.c src/glyphs.h src/species.h src/species_fish.h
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
	cp photos/photos_fish.bin "dist/アプリ/どうぶつクイズ/photos_fish.bin"
	cp PHOTO_CREDITS_FISH.md dist/PHOTO_CREDITS_FISH.md
	cp PHOTO_CREDITS.md dist/PHOTO_CREDITS.md
	cp docs/README.txt dist/README.txt
	touch "dist/アプリ/どうぶつクイズ/index.din" "dist/アプリ/どうぶつクイズ/AppMain.cfg" "dist/アプリ/どうぶつクイズ/AppMain_.cfg"

# ZIP must carry the UTF-8 filename flag or Japanese folder names mojibake
# on Windows; Info-ZIP here does not set it, so package via Python zipfile.
zip: package
	cp third_party/exeopener-LICENSE.txt dist/exeopener-LICENSE.txt
	python3 tools/make_zip.py

fish: build/AppMain_fish.exe

build/AppMain_fish.exe: src/quiz.c src/glyphs.h src/sounds.h src/species_fish.h
	mkdir -p build
	$(CEGCC) -Wall -Wextra -O2 -march=armv5tej -mcpu=arm926ej-s -static -s -DAPP_FISH -o $@ src/quiz.c

fish-preview: src/quiz.c src/glyphs.h src/species_fish.h
	mkdir -p preview
	gcc -O2 -Wall -Wextra -DHOST_PREVIEW -DAPP_FISH -o preview/quiz_fish_host src/quiz.c
	./preview/quiz_fish_host

fish-zip: fish
	rm -rf dist_fish
	mkdir -p "dist_fish/アプリ/おさかなクイズ"
	cp third_party/exeopener.exe "dist_fish/アプリ/おさかなクイズ/AppMain.exe"
	cp build/AppMain_fish.exe "dist_fish/アプリ/おさかなクイズ/AppMain_.exe"
	cp photos/photos_fish.bin "dist_fish/アプリ/おさかなクイズ/photos.bin"
	cp PHOTO_CREDITS_FISH.md dist_fish/PHOTO_CREDITS.md
	cp docs/README_FISH.txt dist_fish/README.txt
	touch "dist_fish/アプリ/おさかなクイズ/index.din" "dist_fish/アプリ/おさかなクイズ/AppMain.cfg" "dist_fish/アプリ/おさかなクイズ/AppMain_.cfg"
	cp third_party/exeopener-LICENSE.txt dist_fish/exeopener-LICENSE.txt
	python3 tools/make_zip.py dist_fish brain-osakana-quiz-pwsh5.zip
