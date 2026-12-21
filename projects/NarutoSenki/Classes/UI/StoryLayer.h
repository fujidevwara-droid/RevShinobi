#pragma once
#include "Defines.h"

// Test layer opened from the StartMenu login button.
// The layout lives in lua/ui/StoryLayer.lua (StoryLayer:init), like SelectLayer;
// this class only provides the C++ side (creation, Android back key).
class StoryLayer : public Layer
{
public:
	CREATE_FUNC(StoryLayer);

private:
	void onExitTransitionDidStart();
	void onEnterTransitionDidFinish();
	void keyBackClicked();
};
