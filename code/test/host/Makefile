CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g -O1
CJSON ?= vendor/cJSON.c

CODE := ../..
INCLUDES := \
	-I stubs \
	-I vendor \
	-I $(CODE)/include \
	-I $(CODE)/components/joshu_state/include \
	-I $(CODE)/components/joshu_notifications/include \
	-I $(CODE)/components/joshu_storage/include \
	-I $(CODE)/components/joshu_input/include \
	-I $(CODE)/components/joshu_audio/include \
	-I $(CODE)/components/joshu_ui/include \
	-I $(CODE)/components/joshu_character/include \
	-I $(CODE)/components/joshu_cloud_client/include \
	-I $(CODE)/components/joshu_groq/include

SOURCES := \
	test_main.c \
	$(CJSON) \
	$(CODE)/components/joshu_state/joshu_state.c \
	$(CODE)/components/joshu_notifications/notification_queue.c \
	$(CODE)/components/joshu_storage/settings_model.c \
	$(CODE)/components/joshu_input/encoder_math.c \
	$(CODE)/components/joshu_audio/audio_convert.c \
	$(CODE)/components/joshu_ui/ui_navigation.c \
	$(CODE)/components/joshu_character/character_assets.c \
	$(CODE)/components/joshu_character/character_state.c \
	$(CODE)/components/joshu_cloud_client/cloud_protocol.c \
	$(CODE)/components/joshu_groq/groq_codec.c

.PHONY: all test clean

all: build/joshu_host_tests

build/joshu_host_tests: $(SOURCES)
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(SOURCES) -lm -o $@

test: build/joshu_host_tests
	./build/joshu_host_tests

clean:
	rm -rf build
