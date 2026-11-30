# Host simulator: compiles the SAME robot_logic + robot_ui sources as the firmware against the
# real U8g2 C library, so rendered frames are exactly what the SH1106 will show.
#
#   make            build ./build/robot_sim
#   make gallery    render every expression/screen to ../../docs/media (PNG + GIF)
#   make hq         render the colour 480x320 screens (games, controller check) to ../../docs/media/hq
#
# Requires the U8g2 and ArduinoJson sources that PlatformIO downloads:
#   cd firmware && pio pkg install -e robot
LIBDEPS ?= ../.pio/libdeps/robot
U8G2    := $(LIBDEPS)/U8g2/src/clib
AJSON   := $(LIBDEPS)/ArduinoJson/src
BUILD   := build

CXX ?= g++
CC  ?= gcc
CFLAGS   := -O2 -ffunction-sections -fdata-sections -I$(U8G2)
CXXFLAGS := -O2 -std=gnu++17 -Wall -Wextra -ffunction-sections -fdata-sections -I$(LIBDEPS)/U8g2/src \
            -I$(U8G2) -I$(AJSON) -I../lib/robot_logic/src -I../lib/robot_ui/src -DROBOT_NATIVE=1

U8G2_SRC := $(wildcard $(U8G2)/*.c)
U8G2_OBJ := $(patsubst $(U8G2)/%.c,$(BUILD)/u8g2/%.o,$(U8G2_SRC))
APP_SRC  := $(wildcard ../lib/robot_logic/src/*.cpp) $(wildcard ../lib/robot_ui/src/*.cpp) sim_main.cpp
APP_OBJ  := $(patsubst %.cpp,$(BUILD)/app/%.o,$(notdir $(APP_SRC)))

vpath %.cpp ../lib/robot_logic/src ../lib/robot_ui/src .

all: $(BUILD)/robot_sim

$(BUILD)/robot_sim: $(U8G2_OBJ) $(APP_OBJ)
	$(CXX) -o $@ $^ -Wl,--gc-sections

$(BUILD)/u8g2/%.o: $(U8G2)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/app/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

gallery: $(BUILD)/robot_sim
	./$(BUILD)/robot_sim --gallery $(BUILD)/frames
	python3 render_media.py $(BUILD)/frames ../../docs/media
	./$(BUILD)/robot_sim --pad-shots $(BUILD)/padframes
	python3 render_media.py --pad $(BUILD)/padframes ../../docs/media

# Colour screens for the 3.5" ILI9488 (480x320): the firmware's own drawing code + game logic.
HQ_SRC := $(wildcard ../lib/robot_gfx/src/*.cpp) $(wildcard ../lib/robot_games/src/*.cpp) hq_preview.cpp
HQ_INC := -I../lib/robot_gfx/src -I../lib/robot_games/src -I../lib/robot_logic/src

$(BUILD)/hq_preview: $(HQ_SRC) $(wildcard ../lib/robot_gfx/src/*.h) $(wildcard ../lib/robot_games/src/*.h)
	@mkdir -p $(BUILD)
	$(CXX) -O2 -std=gnu++17 -Wall -Wextra $(HQ_INC) $(HQ_SRC) -o $@

hq: $(BUILD)/hq_preview
	@mkdir -p $(BUILD)/hq
	./$(BUILD)/hq_preview $(BUILD)/hq
	python3 render_hq.py $(BUILD)/hq ../../docs/media

# The arcade on the 1.3" OLED (real U8g2 + arcade_oled.cpp + the game logic).
ARC_SRC := $(wildcard ../lib/robot_games/src/*.cpp) ../lib/robot_ui/src/arcade_oled.cpp arcade_oled_preview.cpp

$(BUILD)/arcade_oled: $(U8G2_OBJ) $(ARC_SRC) ../lib/robot_ui/src/arcade_oled.h
	$(CXX) -O2 -std=gnu++17 -Wall -Wextra -I$(LIBDEPS)/U8g2/src -I$(U8G2) -I../lib/robot_games/src -I../lib/robot_ui/src \
	    $(ARC_SRC) $(U8G2_OBJ) -o $@

arcade-oled: $(BUILD)/arcade_oled
	@mkdir -p $(BUILD)/arcade_oled_frames
	./$(BUILD)/arcade_oled $(BUILD)/arcade_oled_frames
	python3 render_oled_arcade.py $(BUILD)/arcade_oled_frames ../../docs/media

# Approved-face table for test_face_model (run only after a face change is approved).
golden: face_golden.cpp
	@mkdir -p $(BUILD)
	$(CXX) -O1 -std=gnu++17 -I../lib/robot_logic/src face_golden.cpp ../lib/robot_logic/src/face_canvas.cpp \
	    ../lib/robot_logic/src/face_model.cpp ../lib/robot_logic/src/robot_types.cpp -o $(BUILD)/face_golden
	./$(BUILD)/face_golden

clean:
	rm -rf $(BUILD)

.PHONY: all gallery hq arcade-oled clean
