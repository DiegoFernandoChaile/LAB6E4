MODULES = hal freertos
BOARD ?= edu-ciaa-nxp
VERBOSE=n
MUJU ?= ./muju
DOC_DIR = ./build/doc

include $(MUJU)/module/base/makefile

CFLAGS += -I$(MUJU)/external/freertos/include
CFLAGS += -I$(MUJU)/external/freertos/portable/GCC/ARM_CM4F
CFLAGS += -I$(MUJU)/module/freertos/inc
CFLAGS += -I$(MUJU)/module/freertos/hal/inc
CFLAGS += -I$(MUJU)/module/freertos/template
CFLAGS += -Iinc

doc:
	@mkdir -p $(DOC_DIR)
	doxygen Doxyfile