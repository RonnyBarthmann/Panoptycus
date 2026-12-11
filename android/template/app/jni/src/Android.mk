LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := main

# Spiel-Quellen (build.sh kopiert sie hierher; game.c bindet die übrigen .c-Dateien selbst ein)
LOCAL_SRC_FILES := main.c sdl_wrapper.c sdl_wrapper_sw.c config.c items.c raster.c mapgen.c pngout.c export.c savegame-parser.c game.c
LOCAL_C_INCLUDES += $(LOCAL_PATH)

LOCAL_CFLAGS := -std=gnu11 -O2

LOCAL_SHARED_LIBRARIES := SDL2 SDL2_image
LOCAL_LDLIBS := -lGLESv1_CM -lGLESv2 -llog -landroid -lz -lm

include $(BUILD_SHARED_LIBRARY)
