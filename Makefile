CC      := gcc
CFLAGS  := -g -O0 -w -I.
LDFLAGS := -lm

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/marshal_test_demo
UI_TARGET := $(BUILD_DIR)/marshal_raylib_ui
APP_SO    := $(BUILD_DIR)/libmarshal_app.so

CORE_SRCS := \
	f_math.c f_noise.c f_path.c f_sort.c f_text.c f_types.c \
	marshal_access.c marshal_allocations.c \
	marshal_api_access.c marshal_api_allocation.c marshal_api_enum.c \
	marshal_api_generated.c marshal_api_pointer.c marshal_api_struct.c \
	marshal_api_text.c marshal_api_types.c marshal_api_union.c \
	marshal_buffer.c \
	marshal_code_gen.c marshal_code_gen_access.c \
	marshal_code_gen_convert.c marshal_code_gen_test.c \
	marshal_convert.c marshal_convert_enum.c marshal_convert_text.c \
	marshal_debug_print.c marshal_enum.c \
	marshal_generated_access_api.c marshal_generated_convert.c marshal_generated_convert2.c \
	marshal_handle.c marshal_micro.c \
	marshal_pack_allocation.c marshal_pack_enum.c marshal_pack_struct.c marshal_pack_union.c \
	marshal_parser.c marshal_parser_create_marshal.c marshal_parser_create_memory_layout.c \
	marshal_parser_expression.c marshal_parser_layout.c \
	marshal_section.c marshal_structure.c \
	marshal_transform_allocation.c marshal_transform_compile.c marshal_transform_compiler.c \
	marshal_transform_execute.c marshal_transform_free.c marshal_transform_type_match.c \
	marshal_transform_union.c marshal_transform_work_order.c \
	marshal_traverse_enum.c marshal_traverse_struct.c \
	marshal_units.c marshal_verify.c

DEMO_SRCS := marshal_test_demo.c marshal_test_demo_micro.c marshal_test_micro_marshal.c

CORE_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(CORE_SRCS))
DEMO_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(DEMO_SRCS))
HOST_OBJ  := $(BUILD_DIR)/marshal_hot_host.o

.PHONY: all ui hot run run-ui clean

all: $(TARGET) ui

ui: $(UI_TARGET) $(APP_SO)

hot: $(APP_SO)

$(TARGET): $(CORE_OBJS) $(DEMO_OBJS)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(UI_TARGET): $(CORE_OBJS) $(HOST_OBJ)
	$(CC) $(CFLAGS) -rdynamic $^ -o $@ -lraylib -ldl $(LDFLAGS)

$(APP_SO): marshal_raylib_demo.c marshal_raylib_ui.h marshal_hot_api.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fPIC -shared marshal_raylib_demo.c -o $(APP_SO).tmp -lm && mv $(APP_SO).tmp $(APP_SO)

$(HOST_OBJ): marshal_hot_host.c marshal_hot_api.h marshal_raylib_ui.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c marshal_hot_host.c -o $@

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

run: $(TARGET)
	cd $(BUILD_DIR) && ./marshal_test_demo

run-ui: ui
	cd $(BUILD_DIR) && ./marshal_raylib_ui

clean:
	rm -rf $(BUILD_DIR)
