#pragma once
#include "CharacterBase.h"

class HPBar : public Sprite
{
public:
	bool init(const char *szImage);

	void changeBar(const char *szImage);
	void loseHP(float percent);
	// Sets the fill only, with none of loseHP's death handling.
	void setFill(float fraction) { getHPBAR()->setScaleX(fraction); }

	PROP(CharacterBase *, _delegate, Delegate);
	PROP_PTR(Sprite, hpBottom, HPBottom);
	PROP_PTR(Sprite, hpBar, HPBAR);

	static HPBar *create(const char *szImage);
};
