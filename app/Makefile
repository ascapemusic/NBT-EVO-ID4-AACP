# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# The sources of nbt-aad: tools/nosdk/build-daemon.sh reads the list and builds it for the head unit (../BUILDING.md).
# make check: the tests on a PC.

SRCS = src/main.cpp \
       src/video_manager.cpp \
       src/video/dce_player.cpp \
       src/volume_osd.cpp \
       src/aa_session.cpp \
       src/aa_cryptor.cpp \
       src/sdr_builder.cpp \
       src/tcp_server.cpp \
       src/wireless_setup.cpp \
       src/usb_accessory.cpp \
       src/usb_direct.cpp \
       src/gcf_client.cpp \
       src/id4_bt.cpp \
       src/id4_cluster.cpp \
       src/cluster/screen_nav.cpp \
       src/carplay_link.cpp \
       src/dsi_client.cpp \
       src/most/client.cpp \
       src/most/trace.cpp \
       src/car/ccs_input.cpp \
       src/car/volume_input.cpp \
       src/car/input_activity.cpp \
       src/car/gps.cpp \
       src/car/geoid.cpp \
       src/car/vehicle.cpp \
       src/aa_mic.cpp \
       src/screenshot.cpp \
       src/crash_handler.cpp \
       src/compat_stdcxx.cpp

.PHONY: check clean

check:
	$(MAKE) -C tests check

clean:
	$(MAKE) -C tests clean
