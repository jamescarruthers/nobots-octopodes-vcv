#include "plugin.hpp"

using namespace octo;

/** DIVIDE: output /n completes one cycle for every n clocks.
Each output changes state every n clock edges (rising and falling both count),
so even divisions give a square wave and odd ones stay close to it.
/1 copies the clock. After RST, the next rising clock sets every output high. */
struct Divide : Module {
	enum ParamId { NUM_PARAMS };
	enum InputId { CLK_INPUT, RST_INPUT, NUM_INPUTS };
	enum OutputId { ENUMS(DIV_OUTPUT, 8), NUM_OUTPUTS };
	enum LightId { ENUMS(DIV_LIGHT, 8), NUM_LIGHTS };

	// 2 * lcm(1..8): every output's cycle of 2n edges divides it evenly.
	static constexpr int WRAP = 1680;

	dsp::SchmittTrigger clock, reset;
	dsp::PulseGenerator resetHold;
	/** Clock edges since the first rising edge after reset; -1 before it. */
	int edges = -1;

	Divide() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(CLK_INPUT, "Clock");
		configInput(RST_INPUT, "Reset");
		for (int i = 0; i < 8; i++)
			configOutput(DIV_OUTPUT + i, string::f("Clock divided by %d", i + 1));
	}

	void onReset() override {
		edges = -1;
	}

	void process(const ProcessArgs& args) override {
		if (reset.process(inputs[RST_INPUT].getVoltage(), LOW_V, HIGH_V)) {
			edges = -1;
			resetHold.trigger(RESET_HOLD);
		}
		bool holding = resetHold.process(args.sampleTime);
		auto event = clock.processEvent(inputs[CLK_INPUT].getVoltage(), LOW_V, HIGH_V);
		if (!holding) {
			if (event == dsp::SchmittTrigger::TRIGGERED)
				edges = (edges + 1) % WRAP;
			else if (event == dsp::SchmittTrigger::UNTRIGGERED && edges >= 0)
				edges = (edges + 1) % WRAP;
		}

		for (int i = 0; i < 8; i++) {
			int n = i + 1;
			bool high = edges >= 0 && (edges / n) % 2 == 0;
			outputs[DIV_OUTPUT + i].setVoltage(high ? GATE_V : 0.f);
			lights[DIV_LIGHT + i].setBrightness(high);
		}
	}
};

struct DivideWidget : ModuleWidget {
	DivideWidget(Divide* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Divide.svg")));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_1), module, Divide::CLK_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_R, ROW_1), module, Divide::RST_INPUT));
		for (int i = 0; i < 8; i++) {
			addChild(createLightCentered<Led>(at(LED_X, bitY(i)), module, Divide::DIV_LIGHT + i));
			addOutput(createOutputCentered<PJ301MPort>(at(BIT_X, bitY(i)), module, Divide::DIV_OUTPUT + i));
		}
	}
};

Model* modelDivide = createModel<Divide, DivideWidget>("Divide");
