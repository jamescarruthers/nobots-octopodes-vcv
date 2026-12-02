#pragma once
#include <rack.hpp>

using namespace rack;

extern Plugin* pluginInstance;

extern Model* modelCount;
extern Model* modelDivide;
extern Model* modelShift;
extern Model* modelAdc;
extern Model* modelDac;

/** Shared panel layout and signal conventions for all five modules.
Positions come from the print artwork (res-src/octopodes_PRINT.ai), in points
from the top left of the 20 mm panel. Rack's 4HP panel is 20.32 mm wide, so the
artwork is centred with a small x offset. */
namespace octo {

static constexpr float PT = 25.4f / 72.f;
static constexpr float X_OFF = (20.32f - 56.69f * PT) / 2.f;

// Columns
static constexpr float COL_L = 14.801f;   // CLK, ENBL, IN, UNI
static constexpr float COL_R = 41.583f;   // RST, LOOP, BI
static constexpr float LED_X = 14.730f;   // the eight LEDs
static constexpr float BIT_X = 38.937f;   // the eight jacks
// Rows
static constexpr float ROW_1 = 50.377f;
static constexpr float ROW_2 = 88.718f;

inline float bitY(int i) {
	return 130.013f + i * 27.7483f;
}

inline math::Vec at(float xPt, float yPt) {
	return mm2px(math::Vec(xPt * PT + X_OFF, yPt * PT));
}

/** Gate outputs are 0 V or 10 V. */
static constexpr float GATE_V = 10.f;
/** Gate and clock inputs read high at 1 V and low again at 0.1 V. */
static constexpr float HIGH_V = 1.f;
static constexpr float LOW_V = 0.1f;
/** After a reset, clocks are ignored for this long, so that a reset and a
clock that arrive together leave the module on its first step. */
static constexpr float RESET_HOLD = 1e-3f;

/** A level input that holds its state between the two thresholds. */
struct GateIn {
	bool high = false;
	bool process(float v) {
		if (v >= HIGH_V)
			high = true;
		else if (v <= LOW_V)
			high = false;
		return high;
	}
};

typedef LargeLight<GreenLight> Led;

/** ADC and DAC share one scale: code 0 is 0 V on UNI and -5 V on BI,
code 255 is +5 V on UNI and +5 V on BI. Bit 1 is the least significant. */
static constexpr float UNI_MAX = 5.f;
static constexpr float BI_MAX = 5.f;

} // namespace octo
