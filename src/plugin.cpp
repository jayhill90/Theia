#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	// The order here and in plugin.json is the order in Rack's module browser: one category after another.
	// System
	p->addModel(modelSync);
	p->addModel(modelOutput);

	// Generators
	p->addModel(modelRamps);
	p->addModel(modelVCO);
	p->addModel(modelDualVCO);
	p->addModel(modelQuad);
	p->addModel(modelDrift);
	p->addModel(modelPolar);
	p->addModel(modelShapes);
	p->addModel(modelColor);
	p->addModel(modelNoise);
	p->addModel(modelGrid);
	p->addModel(modelPattern);
	p->addModel(modelTrace);
	p->addModel(modelVector);
	p->addModel(modelTitles);
	p->addModel(modelImage);

	// Mixing and keying
	p->addModel(modelFader);
	p->addModel(modelProc);
	p->addModel(modelSum);
	p->addModel(modelCombine);
	p->addModel(modelMultiply);
	p->addModel(modelMatrix);
	p->addModel(modelKey);
	p->addModel(modelKeyer);
	p->addModel(modelSwitcher);
	p->addModel(modelWipe);
	p->addModel(modelLayers);

	// Shaping
	p->addModel(modelScale);
	p->addModel(modelCurves);
	p->addModel(modelFolds);
	p->addModel(modelRectify);
	p->addModel(modelNonlinear);
	p->addModel(modelCompare);
	p->addModel(modelSlices);
	p->addModel(modelPoster);
	p->addModel(modelBits);

	// Colour
	p->addModel(modelProcAmp);
	p->addModel(modelPalette);
	p->addModel(modelComponent);
	p->addModel(modelPower);

	// Spatial and memory
	p->addModel(modelRotate);
	p->addModel(modelWarp);
	p->addModel(modelMirror);
	p->addModel(modelPerspective);
	p->addModel(modelSoften);
	p->addModel(modelEdges);
	p->addModel(modelBent);
	p->addModel(modelFeedback);
	p->addModel(modelDelay);
	p->addModel(modelStore);

	// Digital logic
	p->addModel(modelLogic);
	p->addModel(modelCounter);
	p->addModel(modelShift);
	p->addModel(modelLatch);

	// Sound, rhythm and movement
	p->addModel(modelSpectrum);
	p->addModel(modelHits);
	p->addModel(modelEnvelopes);
	p->addModel(modelMotion);
	p->addModel(modelScanner);
}
