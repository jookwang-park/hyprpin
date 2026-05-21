TARGET := hyprpin.so
SRC := src/main.cpp src/core.cpp src/match.cpp src/storage.cpp
TEST_TARGET := tests/test_core
TEST_SRC := tests/test_core.cpp src/core.cpp src/storage.cpp
MIN_HYPRLAND_VERSION := 0.55.0

CXX ?= g++
PKG_CONFIG ?= pkg-config
CXXFLAGS ?= -O2
CXXFLAGS += -shared -fPIC -std=c++2b -Wno-c++11-narrowing
LDFLAGS ?=
INCLUDES := $(shell $(PKG_CONFIG) --cflags pixman-1 libdrm hyprland libinput libudev wayland-server xkbcommon)

ifneq (,$(findstring g++,$(notdir $(CXX))))
CXXFLAGS += -fno-gnu-unique
endif

TEST_CXXFLAGS = $(filter-out -shared,$(CXXFLAGS)) -DHYPRPIN_TEST

all: check-hyprland-version $(TARGET)

check-hyprland-version:
	@$(PKG_CONFIG) --atleast-version=$(MIN_HYPRLAND_VERSION) hyprland || \
		(echo "hyprpin requires Hyprland >= $(MIN_HYPRLAND_VERSION) headers" >&2; exit 1)

$(TARGET): $(SRC) | check-hyprland-version
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(INCLUDES) $^ -o $@

clean:
	rm -f $(TARGET) $(TEST_TARGET)

reload:
	hyprctl plugin unload "$(realpath ./hyprpin.so)"
	hyprctl plugin load "$(realpath ./hyprpin.so)"

test: check-hyprland-version $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(TEST_SRC) | check-hyprland-version
	$(CXX) $(TEST_CXXFLAGS) $(LDFLAGS) $(INCLUDES) $^ -o $@


.PHONY: all check-hyprland-version clean reload test
