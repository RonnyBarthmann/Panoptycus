CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 $(shell pkg-config --cflags sdl2 SDL2_image)
LDFLAGS = $(shell pkg-config --libs sdl2 SDL2_image) -lm

TARGET  = panoptycus
SRCS    = main.c sdl_wrapper.c config.c items.c game.c
OBJS    = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

%.o: %.c FORCE
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

# Test der Zwei-Finger-Zoom-Geste (ohne Display)
test-view:
	mkdir -p tests/bin
	$(CC) $(CFLAGS) -o tests/bin/test_view tests/test_view.c sdl_wrapper.c $(LDFLAGS)
	SDL_VIDEODRIVER=dummy PANOPTYCUS_SOFTWARE=1 tests/bin/test_view

# ---- Android (panoptycus.apk) ----
# make android-init   einmalig: JDK 17, Android SDK und NDK nach .toolchain/ laden (ca. 2 GB)
# make android        baut android/build/panoptycus.apk (richtet bei Bedarf zuerst die Toolchain ein)
#                     BUILD_TYPE=Debug make android  -> Debug-APK
android-init:
	./android/init.sh

android:
	@if [ -z "$$ANDROID_HOME" ] && [ ! -f .toolchain/.ready ]; then ./android/init.sh; fi
	./android/build.sh

.PHONY: all clean FORCE test-view android android-init
