#include "plugin.hpp"

using namespace octo;

/** ADC: converts a voltage to an eight-bit number on eight gate outputs.
UNI reads 0 V to +5 V; BI reads -5 V to +5 V. Either maps its range onto
0-255. If both are patched their readings add. Output 1 is the least
significant bit (worth 1), output 8 the most significant (worth 128).
With CLK patched, the input is sampled on each rising clock and held;
with CLK unpatched, the outputs follow the input continuously. */
struct Adc : Module {
	enum ParamId { NUM_PARAMS };
	enum InputId { CLK_INPUT, UNI_INPUT, BI_INPUT, NUM_INPUTS };
	enum OutputId { ENUMS(BIT_OUTPUT, 8), NUM_OUTPUTS };
	enum LightId { ENUMS(BIT_LIGHT, 8), NUM_LIGHTS };

	dsp::SchmittTrigger clock;
	int code = 0;

	Adc() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configInput(CLK_INPUT, "Clock (sample and hold; unpatched: continuous)");
		configInput(UNI_INPUT, "Unipolar, 0 V to +5 V");
		configInput(BI_INPUT, "Bipolar, -5 V to +5 V");
		for (int i = 0; i < 8; i++)
			configOutput(BIT_OUTPUT + i, string::f("Bit %d (worth %d)", i + 1, 1 << i));
	}

	void onReset() override {
		code = 0;
	}

	int convert() {
		float x = 0.f;
		if (inputs[UNI_INPUT].isConnected())
			x += inputs[UNI_INPUT].getVoltage() / UNI_MAX;
		if (inputs[BI_INPUT].isConnected())
			x += (inputs[BI_INPUT].getVoltage() + BI_MAX) / (2.f * BI_MAX);
		return clamp((int) std::round(x * 255.f), 0, 255);
	}

	void process(const ProcessArgs& args) override {
		if (!inputs[CLK_INPUT].isConnected())
			code = convert();
		else if (clock.process(inputs[CLK_INPUT].getVoltage(), LOW_V, HIGH_V))
			code = convert();

		for (int i = 0; i < 8; i++) {
			bool b = (code >> i) & 1;
			outputs[BIT_OUTPUT + i].setVoltage(b ? GATE_V : 0.f);
			lights[BIT_LIGHT + i].setBrightness(b);
		}
	}
};

struct AdcWidget : ModuleWidget {
	AdcWidget(Adc* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Adc.svg")));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_1), module, Adc::CLK_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_L, ROW_2), module, Adc::UNI_INPUT));
		addInput(createInputCentered<PJ301MPort>(at(COL_R, ROW_2), module, Adc::BI_INPUT));
		for (int i = 0; i < 8; i++) {
			addChild(createLightCentered<Led>(at(LED_X, bitY(i)), module, Adc::BIT_LIGHT + i));
			addOutput(createOutputCentered<PJ301MPort>(at(BIT_X, bitY(i)), module, Adc::BIT_OUTPUT + i));
		}
	}
};

Model* modelAdc = createModel<Adc, AdcWidget>("Adc");
