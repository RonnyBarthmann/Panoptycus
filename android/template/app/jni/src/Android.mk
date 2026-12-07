LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := main

# Spiel-Quellen (build.sh kopiert sie hierher; game.c bindet die übrigen .c-Dateien selbst ein)
LOCAL_SRC_FILES := main.c sdl_wrapper.c config.c items.c game.c
LOCAL_C_INCLUDES += $(LOCAL_PATH)

# Overlay-Ebenen (xxxTop.png) werden unter Android nicht geladen/gezeichnet
LOCAL_CFLAGS := -std=gnu11 -O2 -DPANOPTYCUS_NO_OVERLAY

LOCAL_SHARED_LIBRARIES := SDL2 SDL2_image
LOCAL_LDLIBS := -lGLESv1_CM -lGLESv2 -llog -landroid -lm

include $(BUILD_SHARED_LIBRARY)
