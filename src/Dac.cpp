#include "plugin.hpp"

using namespace octo;

/** DAC: the reverse of ADC. Eight gate inputs form an eight-bit number,
which comes out as a voltage: 0 V to +5 V on UNI, -5 V to +5 V on BI.
Input 1 is the least significant bit (worth 1), input 8 the most
significant (worth 128); an unpatched input reads 0. With CLK patched, the
inputs are read on each rising clock and the output held; with CLK
unpatched, the output follows the inputs continuously. */
struct Dac : Module {
	enum ParamId { NUM_PARAMS };
	enum InputId { CLK_INPUT, ENUMS(BIT_INPUT, 8), NUM_INPUTS };
	enum OutputId { UNI_OUTPUT, BI_OUTPUT, NUM_OUTPUTS };
	enum LightId { ENUMS(BIT_LIGHT, 8), NUM_LIGHTS };

	dsp::SchmittTrigger clock;
	GateIn bits[8];
	int code = 0;

	Dac() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(CLK_INPUT, "Clock (sample and hold; unpatched: continuous)");
		for (int i = 0; i < 8; i++)
			configInput(BIT_INPUT + i, string::f("Bit %d (worth %d)", i + 1, 1 << i));
		configOutput(UNI_OUTPUT, "Unipolar, 0 V to +5 V");
		configOutput(BI_OUTPUT, "Bipolar, -5 V to +5 V");
	}

	void onReset() override {
		code = 0;
	}

	void process(const ProcessArgs& args) override {
		int now = 0;
		for (int i = 0; i < 8; i++)
			now |= bits[i].process(inputs[BIT_INPUT + i].getVoltage()) << i;

		if (!inputs[CLK_INPUT].isConnected())
			code = now;
		else if (clock.process(inputs[CLK_INPUT].getVoltage(), LOW_V, HIGH_V))
			code = now;

		float x = code / 255.f;
		outputs[UNI_OUTPUT].setVoltage(x * UNI_MAX);
		outputs[BI_OUTPUT].setVoltage((2.f * x - 1.f) * BI_MAX);
		for (int i = 0; i < 8; i++)
			lights[BIT_LIGHT + i].setBrightness((code >> i) & 1);
	}
};

struct DacWidget : ModuleWidget {
	DacWidget(Dac* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Dac.svg")));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_1), module, Dac::CLK_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(at(COL_L, ROW_2), module, Dac::UNI_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(at(COL_R, ROW_2), module, Dac::BI_OUTPUT));
		for (int i = 0; i < 8; i++) {
			addChild(createLightCentered<Led>(at(LED_X, bitY(i)), module, Dac::BIT_LIGHT + i));
			addInput(createInputCentered<PJ301MPort>(at(BIT_X, bitY(i)), module, Dac::BIT_INPUT + i));
		}
	}
};

Model* modelDac = createModel<Dac, DacWidget>("Dac");
