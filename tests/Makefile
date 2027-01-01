#---------------------------------------------------------------------------------
# Tests of the plugin on a simulated console, for a PC
#   make             all of them
#   make FILTER=Cpu  only those with that in their name
#---------------------------------------------------------------------------------
BUILD		?=	build
FILTER		?=
SEEDS		?=	10
PLUGIN		:=	../plugin/src

# console.cpp takes the place of these
SOURCES		:=	$(wildcard *.cpp) $(filter-out $(addprefix $(PLUGIN)/,board.cpp regulator.cpp sd_card.cpp gpu_load.cpp fuel_gauge.cpp),$(wildcard $(PLUGIN)/*.cpp))
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o)))
CXXFLAGS	:=	-std=gnu++20 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -fno-sanitize-recover=undefined \
				-pthread -MMD -MP -Ifake -I. -I$(PLUGIN) -I../common/include -DTARGET='"Ounce-clk"' -DTARGET_VERSION='"test"'
VPATH		:=	. $(PLUGIN)

run: $(BUILD)/tests
	@$< "$(FILTER)" $(SEEDS)

$(BUILD)/tests: $(OBJECTS)
	@$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(BUILD)
	@echo $(notdir $<)
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/main.o: CXXFLAGS += -Dmain=PluginMain

clean:
	@rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

.PHONY: run clean
