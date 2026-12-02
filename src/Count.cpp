#include "plugin.hpp"

using namespace octo;

/** COUNT: an eight-step counter. Exactly one of the eight outputs is high.
Each clock moves the high output on by one, from 8 back round to 1.
RST returns to output 1. While ENBL is patched and low, clocks are ignored. */
struct Count : Module {
	enum ParamId { NUM_PARAMS };
	enum InputId { CLK_INPUT, RST_INPUT, ENBL_INPUT, NUM_INPUTS };
	enum OutputId { ENUMS(STEP_OUTPUT, 8), NUM_OUTPUTS };
	enum LightId { ENUMS(STEP_LIGHT, 8), NUM_LIGHTS };

	dsp::SchmittTrigger clock, reset;
	dsp::PulseGenerator resetHold;
	GateIn enable;
	int step = 0;

	Count() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(CLK_INPUT, "Clock");
		configInput(RST_INPUT, "Reset");
		configInput(ENBL_INPUT, "Enable (counts while high or unpatched)");
		for (int i = 0; i < 8; i++)
			configOutput(STEP_OUTPUT + i, string::f("Step %d", i + 1));
	}

	void onReset() override {
		step = 0;
	}

	void process(const ProcessArgs& args) override {
		if (reset.process(inputs[RST_INPUT].getVoltage(), LOW_V, HIGH_V)) {
			step = 0;
			resetHold.trigger(RESET_HOLD);
		}
		bool holding = resetHold.process(args.sampleTime);
		bool enabled = !inputs[ENBL_INPUT].isConnected()
			|| enable.process(inputs[ENBL_INPUT].getVoltage());
		if (clock.process(inputs[CLK_INPUT].getVoltage(), LOW_V, HIGH_V) && !holding && enabled)
			step = (step + 1) % 8;

		for (int i = 0; i < 8; i++) {
			outputs[STEP_OUTPUT + i].setVoltage(i == step ? GATE_V : 0.f);
			lights[STEP_LIGHT + i].setBrightness(i == step);
		}
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "step", json_integer(step));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "step");
		if (j)
			step = clamp((int) json_integer_value(j), 0, 7);
	}
};

struct CountWidget : ModuleWidget {
	CountWidget(Count* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Count.svg")));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_1), module, Count::CLK_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_R, ROW_1), module, Count::RST_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_2), module, Count::ENBL_INPUT));
		for (int i = 0; i < 8; i++) {
			addChild(createLightCentered<Led>(at(LED_X, bitY(i)), module, Count::STEP_LIGHT + i));
			addOutput(createOutputCentered<PJ301MPort>(at(BIT_X, bitY(i)), module, Count::STEP_OUTPUT + i));
		}
	}
};

Model* modelCount = createModel<Count, CountWidget>("Count");
