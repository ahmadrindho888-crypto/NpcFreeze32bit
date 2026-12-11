LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := KaysNPCFreeze

AML_LOGGER_SRC := $(shell find $(LOCAL_PATH)/AML-src -name logger.cpp -type f | head -n 1)
AML_CONFIG_SRC := $(shell find $(LOCAL_PATH)/AML-src -name config.cpp -type f | head -n 1)

ifeq ($(AML_LOGGER_SRC),)
    $(error logger.cpp tidak ditemukan di AML-src)
endif

ifeq ($(AML_CONFIG_SRC),)
    $(error config.cpp tidak ditemukan di AML-src)
endif

LOCAL_SRC_FILES := \
    main.cpp \
    $(patsubst $(LOCAL_PATH)/%,%,$(AML_LOGGER_SRC)) \
    $(patsubst $(LOCAL_PATH)/%,%,$(AML_CONFIG_SRC))

LOCAL_C_INCLUDES += \
    $(LOCAL_PATH) \
    $(LOCAL_PATH)/AML-src

LOCAL_CPPFLAGS += -std=c++17
LOCAL_CXXFLAGS += -O2 -DNDEBUG -std=c++17
LOCAL_LDLIBS += -llog

include $(BUILD_SHARED_LIBRARY)
