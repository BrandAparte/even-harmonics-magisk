LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libevenharmonics
LOCAL_SRC_FILES := even_harmonics_effect.cpp
LOCAL_CPPFLAGS := -std=c++17 -O3 -fvisibility=hidden -Wall -Wextra
LOCAL_LDLIBS := -llog -lm
include $(BUILD_SHARED_LIBRARY)
