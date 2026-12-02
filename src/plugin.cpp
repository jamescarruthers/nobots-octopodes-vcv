#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelCount);
	p->addModel(modelDivide);
	p->addModel(modelShift);
	p->addModel(modelAdc);
	p->addModel(modelDac);
}
