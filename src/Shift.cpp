#include "plugin.hpp"

using namespace octo;

/** SHIFT: an eight-bit shift register.
On each clock every bit moves down one place (1 to 2, ... 7 to 8) and bit 1
takes the state of IN. While LOOP is high, bit 1 takes the old bit 8 instead,
so the pattern circulates and IN is ignored. RST clears all eight bits. */
struct Shift : Module {
	enum ParamId { NUM_PARAMS };
	enum InputId { CLK_INPUT, RST_INPUT, IN_INPUT, LOOP_INPUT, NUM_INPUTS };
	enum OutputId { ENUMS(BIT_OUTPUT, 8), NUM_OUTPUTS };
	enum LightId { ENUMS(BIT_LIGHT, 8), NUM_LIGHTS };

	dsp::SchmittTrigger clock, reset;
	dsp::PulseGenerator resetHold;
	GateIn data, loop;
	bool bits[8] = {};

	Shift() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(CLK_INPUT, "Clock");
		configInput(RST_INPUT, "Reset (clears all bits)");
		configInput(IN_INPUT, "Data");
		configInput(LOOP_INPUT, "Loop (while high, bit 8 feeds back to bit 1)");
		for (int i = 0; i < 8; i++)
			configOutput(BIT_OUTPUT + i, string::f("Bit %d", i + 1));
	}

	void onReset() override {
		for (bool& b : bits)
			b = false;
	}

	void process(const ProcessArgs& args) override {
		if (reset.process(inputs[RST_INPUT].getVoltage(), LOW_V, HIGH_V)) {
			onReset();
			resetHold.trigger(RESET_HOLD);
		}
		bool holding = resetHold.process(args.sampleTime);
		// Read the levels every sample so their hysteresis tracks the signal.
		bool in = data.process(inputs[IN_INPUT].getVoltage());
		bool looping = loop.process(inputs[LOOP_INPUT].getVoltage());
		if (clock.process(inputs[CLK_INPUT].getVoltage(), LOW_V, HIGH_V) && !holding) {
			bool next = looping ? bits[7] : in;
			for (int i = 7; i > 0; i--)
				bits[i] = bits[i - 1];
			bits[0] = next;
		}

		for (int i = 0; i < 8; i++) {
			outputs[BIT_OUTPUT + i].setVoltage(bits[i] ? GATE_V : 0.f);
			lights[BIT_LIGHT + i].setBrightness(bits[i]);
		}
	}

	json_t* dataToJson() override {
		int v = 0;
		for (int i = 0; i < 8; i++)
			v |= bits[i] << i;
		json_t* root = json_object();
		json_object_set_new(root, "bits", json_integer(v));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "bits");
		if (j) {
			int v = json_integer_value(j);
			for (int i = 0; i < 8; i++)
				bits[i] = (v >> i) & 1;
		}
	}
};

struct ShiftWidget : ModuleWidget {
	ShiftWidget(Shift* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Shift.svg")));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_1), module, Shift::CLK_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_R, ROW_1), module, Shift::RST_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_2), module, Shift::IN_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_R, ROW_2), module, Shift::LOOP_INPUT));
		for (int i = 0; i < 8; i++) {
			addChild(createLightCentered<Led>(at(LED_X, bitY(i)), module, Shift::BIT_LIGHT + i));
			addOutput(createOutputCentered<PJ301MPort>(at(BIT_X, bitY(i)), module, Shift::BIT_OUTPUT + i));
		}
	}
};

Model* modelShift = createModel<Shift, ShiftWidget>("Shift");
