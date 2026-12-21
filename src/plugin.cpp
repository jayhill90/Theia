#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelSync);
	p->addModel(modelOutput);
	p->addModel(modelRamps);
	p->addModel(modelVCO);
	p->addModel(modelQuad);
	p->addModel(modelFader);
	p->addModel(modelProc);
	p->addModel(modelKey);
	p->addModel(modelMultiply);
	p->addModel(modelScale);
	p->addModel(modelMatrix);
	p->addModel(modelCombine);
	p->addModel(modelFolds);
	p->addModel(modelCurves);
	p->addModel(modelCompare);
	p->addModel(modelPoster);
	p->addModel(modelRectify);
	p->addModel(modelProcAmp);
	p->addModel(modelComponent);
	p->addModel(modelSoften);
	p->addModel(modelBent);
	p->addModel(modelFeedback);
	p->addModel(modelImage);
	p->addModel(modelPolar);
	p->addModel(modelShapes);
	p->addModel(modelDrift);
	p->addModel(modelRotate);
	p->addModel(modelEdges);
	p->addModel(modelColor);
	p->addModel(modelKeyer);
	p->addModel(modelNoise);
	p->addModel(modelBits);
	p->addModel(modelTrace);
	p->addModel(modelSlices);
	p->addModel(modelSpectrum);
	p->addModel(modelLogic);
	p->addModel(modelCounter);
	p->addModel(modelShift);
	p->addModel(modelLatch);
	p->addModel(modelGrid);
	p->addModel(modelStore);
	p->addModel(modelDualVCO);
	p->addModel(modelSum);
	p->addModel(modelNonlinear);
}
