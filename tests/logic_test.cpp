// Drives each module's process() with scripted inputs and checks the outputs.
// Run with: make test RACK_DIR=/path/to/Rack-SDK
#include "../src/plugin.hpp"
#include <cstdio>
#include <cassert>
#include "../src/Count.cpp"
#include "../src/Divide.cpp"
#include "../src/Shift.cpp"
#include "../src/Adc.cpp"
#include "../src/Dac.cpp"
Plugin* pluginInstance;
static Module::ProcessArgs A{48000.f, 1.f/48000.f, 0};
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
template <class M> void run(M& m, int n = 100) { for (int i = 0; i < n; i++) m.process(A); }
void conn(Input& in, float v) { in.channels = 1; in.setVoltage(v); }
template <class M> void pulse(M& m, int port) { conn(m.inputs[port], 10.f); run(m); m.inputs[port].setVoltage(0.f); run(m); }
template <class M> int gates(M& m, int first) { int v = 0; for (int i = 0; i < 8; i++) v |= (m.outputs[first + i].getVoltage() > 5.f) << i; return v; }

int main() {
	{ // COUNT
		Count m; run(m);
		CHECK(gates(m, 0) == 1, "count start %d", gates(m, 0));
		for (int i = 1; i <= 9; i++) { pulse(m, Count::CLK_INPUT); CHECK(gates(m, 0) == 1 << (i % 8), "count step %d -> %d", i, gates(m, 0)); }
		pulse(m, Count::RST_INPUT); CHECK(gates(m, 0) == 1, "count reset");
		conn(m.inputs[Count::ENBL_INPUT], 0.f); pulse(m, Count::CLK_INPUT); CHECK(gates(m, 0) == 1, "count disabled");
		m.inputs[Count::ENBL_INPUT].setVoltage(5.f); pulse(m, Count::CLK_INPUT); CHECK(gates(m, 0) == 2, "count enabled");
		// reset and clock together -> step 1
		conn(m.inputs[Count::RST_INPUT], 10.f); conn(m.inputs[Count::CLK_INPUT], 10.f); run(m);
		m.inputs[Count::RST_INPUT].setVoltage(0); m.inputs[Count::CLK_INPUT].setVoltage(0); run(m);
		CHECK(gates(m, 0) == 1, "count reset+clock %d", gates(m, 0));
	}
	{ // DIVIDE: record each output over 24 clocks, sampled while clock high and low
		Divide m; run(m);
		CHECK(gates(m, 0) == 0, "divide before first clock");
		std::string seq[8];
		for (int c = 0; c < 24; c++) {
			conn(m.inputs[Divide::CLK_INPUT], 10.f); run(m);
			for (int i = 0; i < 8; i++) seq[i] += m.outputs[i].getVoltage() > 5 ? '#' : '.';
			m.inputs[Divide::CLK_INPUT].setVoltage(0); run(m);
			for (int i = 0; i < 8; i++) seq[i] += m.outputs[i].getVoltage() > 5 ? '#' : '.';
		}
		for (int i = 0; i < 8; i++) {
			printf("/%d %s\n", i + 1, seq[i].c_str());
			// rising edges per 24 clocks must be 24/n (rounded up, first starts at 0)
			int rises = 0; char prev = '.';
			for (char ch : seq[i]) { if (ch == '#' && prev == '.') rises++; prev = ch; }
			int n = i + 1; CHECK(rises == (24 + n - 1) / n, "/%d rises %d", n, rises);
		}
		pulse(m, Divide::RST_INPUT); CHECK(gates(m, 0) == 0, "divide reset");
		pulse(m, Divide::CLK_INPUT); CHECK(gates(m, 0) == 0xFE, "divide after reset, clock low: %x", gates(m, 0));
	}
	{ // SHIFT
		Shift m; run(m);
		conn(m.inputs[Shift::IN_INPUT], 10.f); pulse(m, Shift::CLK_INPUT);
		m.inputs[Shift::IN_INPUT].setVoltage(0); pulse(m, Shift::CLK_INPUT); pulse(m, Shift::CLK_INPUT);
		CHECK(gates(m, 0) == 0x04, "shift 3 clocks %x", gates(m, 0));
		for (int i = 0; i < 5; i++) pulse(m, Shift::CLK_INPUT);
		CHECK(gates(m, 0) == 0x80, "shift to bit 8 %x", gates(m, 0));
		conn(m.inputs[Shift::LOOP_INPUT], 10.f); pulse(m, Shift::CLK_INPUT);
		CHECK(gates(m, 0) == 0x01, "shift loop %x", gates(m, 0));
		for (int i = 0; i < 8; i++) pulse(m, Shift::CLK_INPUT);
		CHECK(gates(m, 0) == 0x01, "shift loop full cycle %x", gates(m, 0));
		pulse(m, Shift::RST_INPUT); CHECK(gates(m, 0) == 0, "shift reset");
	}
	{ // ADC
		Adc m; run(m); CHECK(gates(m, 0) == 0, "adc empty");
		conn(m.inputs[Adc::UNI_INPUT], 5.f); run(m); CHECK(gates(m, 0) == 255, "uni 5V %d", gates(m, 0));
		m.inputs[Adc::UNI_INPUT].setVoltage(2.5f); run(m); CHECK(gates(m, 0) == 128, "uni 2.5V %d", gates(m, 0));
		m.inputs[Adc::UNI_INPUT].setVoltage(-1.f); run(m); CHECK(gates(m, 0) == 0, "uni clamp low");
		m.inputs[Adc::UNI_INPUT].channels = 0;
		conn(m.inputs[Adc::BI_INPUT], -5.f); run(m); CHECK(gates(m, 0) == 0, "bi -5V %d", gates(m, 0));
		m.inputs[Adc::BI_INPUT].setVoltage(5.f); run(m); CHECK(gates(m, 0) == 255, "bi +5V");
		m.inputs[Adc::BI_INPUT].setVoltage(0.f); run(m); CHECK(gates(m, 0) == 128, "bi 0V %d", gates(m, 0));
		conn(m.inputs[Adc::CLK_INPUT], 0.f); run(m);
		m.inputs[Adc::BI_INPUT].setVoltage(5.f); run(m); CHECK(gates(m, 0) == 128, "adc held %d", gates(m, 0));
		pulse(m, Adc::CLK_INPUT); CHECK(gates(m, 0) == 255, "adc sampled");
	}
	{ // DAC, and ADC -> DAC round trip for every code
		Dac d; run(d);
		CHECK(std::fabs(d.outputs[Dac::UNI_OUTPUT].getVoltage()) < 1e-6, "dac 0 uni");
		CHECK(std::fabs(d.outputs[Dac::BI_OUTPUT].getVoltage() + 5.f) < 1e-6, "dac 0 bi");
		Adc a; conn(a.inputs[Adc::UNI_INPUT], 0.f);
		int bad = 0;
		for (int code = 0; code < 256; code++) {
			for (int i = 0; i < 8; i++) conn(d.inputs[Dac::BIT_INPUT + i], (code >> i) & 1 ? 10.f : 0.f);
			d.process(A);
			float uni = d.outputs[Dac::UNI_OUTPUT].getVoltage(), bi = d.outputs[Dac::BI_OUTPUT].getVoltage();
			if (std::fabs(uni - code * 5.f / 255.f) > 1e-5 || std::fabs(bi - (code * 10.f / 255.f - 5.f)) > 1e-5) bad++;
			a.inputs[Adc::UNI_INPUT].setVoltage(uni); a.process(A);
			if (gates(a, 0) != code) bad++;
		}
		CHECK(bad == 0, "dac/adc round trip mismatches %d", bad);
		conn(d.inputs[Dac::CLK_INPUT], 0.f); d.process(A);
		for (int i = 0; i < 8; i++) d.inputs[Dac::BIT_INPUT + i].setVoltage(0.f);
		run(d); CHECK(d.outputs[Dac::UNI_OUTPUT].getVoltage() > 4.99f, "dac held");
		pulse(d, Dac::CLK_INPUT); CHECK(d.outputs[Dac::UNI_OUTPUT].getVoltage() < 1e-6, "dac sampled");
	}
	printf(fails ? "%d FAILURES\n" : "all passed\n", fails);
	return fails != 0;
}
