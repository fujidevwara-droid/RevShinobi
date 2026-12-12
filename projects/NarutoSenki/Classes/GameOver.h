#pragma once
#include "Defines.h"
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID)
#include "../../../cocos2dx/platform/android/jni/JniHelper.h"
#endif

// A list of rows clipped to a rectangle. When there are more rows than fit it can be dragged up and down
// (touch or mouse) and shows a thin scroll bar; otherwise it lets every touch through.
// Rows go into `content`, in the coordinates of the parent layer.
class ResultListBox : public Layer
{
public:
	static ResultListBox *create(const Rect &view, float maxScroll);
	bool init(const Rect &view, float maxScroll);

	Node *content = nullptr;

protected:
	void onEnter();
	void onExit();
	bool ccTouchBegan(Touch *touch, Event *event);
	void ccTouchMoved(Touch *touch, Event *event);
	void ccTouchEnded(Touch *touch, Event *event);

private:
	void setScroll(float scroll);

	Rect _view;
	float _maxScroll = 0;
	float _scroll = 0;
	float _lastY = 0;
	LayerColor *_bar = nullptr;
};

class GameOver : public Layer
{
public:
	GameOver();
	~GameOver();

	bool init(RenderTexture *snapshoot);

	PROP(bool, _isWin, Win);

	Layer *exitLayer = nullptr;
	Layer *cheatLayer = nullptr;
	Layer *unlockedLayer = nullptr; // "<hero> has been unlocked!" popup
	Sprite *result_bg = nullptr;

	Sprite *refreshBtn = nullptr;
	MenuItem *upload_btn = nullptr;
	MenuItem *continue_btn = nullptr; // Arcade only: next stage / new run

	string detailRecord;
	float finnalScore;

	// isWin is known before init() builds the screen, so the editor's victory / defeat layouts can apply to every part.
	static GameOver *create(RenderTexture *snapshoot, bool isWin = false);

private:
	// An owned string: it used to point into a hero's own name buffer, which
	// is gone (or changed by a transformation) by the time it is read again.
	string resultChar;

	// Heroes unlocked by this match that still need their popup. Shown one at
	// a time so several unlocks at once do not stack on top of each other.
	std::vector<string> _unlockPopupQueue;

	void listResult();
	void onCancel(Ref *sender);
	void onLeft(Ref *sender);
	void onUPloadBtn(Ref *sender);

	// The four game-over actions. Exit is the old Close (same confirm-before-leaving
	// popup); Select and Gamemode leave straight away, no confirmation; Continue is
	// the old Start (Arcade only: next stage / new run with the same team).
	void onExitBtn(Ref *sender);
	void onSelectBtn(Ref *sender);
	void onGamemodeBtn(Ref *sender);
	void onContinueBtn(Ref *sender);

	// Builds one of the four buttons above from the editor's custom-sprite entry
	// named `name` (its per-mode/outcome position, scale and z order); returns
	// null and creates nothing when the editor has no entry for the current mode
	// and outcome (how Continue stays hidden outside Arcade).
	MenuItem *buildActionButton(const char *name, Ref *target, SEL_MenuHandler selector);

	// Duels/Arcade: one of the two bench-ally portraits beside the main one (see
	// addAllyPortrait() in GameOver.cpp). `z` picks which of the editor's two
	// "Asuma_half" rows to place it at - 5 for the front/bigger portrait, 4 for
	// the back/smaller one.
	void addAllyPortrait(const string &heroName, int z);

	void showNextUnlockedPopup();
	void onUnlockedPopupOK(Ref *sender);
};
