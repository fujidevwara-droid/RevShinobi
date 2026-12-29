#pragma once
#include "ActionButton.h"
#include "JoyStick.h"

#define DESKTOP_UI_SCALE 0.8f
#define DESKTOP_UI_MASK_SCALE 0.8f + 0.04f

class MiniIcon : public Sprite
{
public:
	MiniIcon();
	~MiniIcon();

	bool init(const char *szImage, bool isNotification);

	PROP(int, _charId, CharId);

	void updateMap(Ref *sender);
	void updateState();
	void updatePosition(Vec2 location);

	static MiniIcon *create(const char *szImage, bool isNotification);

	Layer *_delegate = nullptr;
};

struct ReportData
{
	string slayer;
	string dead;
	int char1Id = 0;
	uint32_t num = 0;
	uint32_t kills = 0;

	bool isDisplay = false;
};

class HudLayer : public Layer
{
public:
	HudLayer();

	Sprite *status_bar;
	Sprite *status_hpbar;
	Sprite *status_hpMark;
	ProgressTimer *status_expbar;

	// Duels / Arcade: the enemy duelist's status bar (top right, mirrored).
	Sprite *enemy_status_bar = nullptr;
	Sprite *enemy_status_hpbar = nullptr;
	Sprite *enemy_status_hpMark = nullptr;
	Menu *enemy_gearMenu = nullptr; // holds the enemy's avatar
	CCLabelBMFont *enemy_hpLabel = nullptr;
	// The arena shows each side's shared chakra pool where the level EXP bar
	// normally is; these two are the enemy's half (the player's are
	// status_expbar and expLabel).
	ProgressTimer *enemy_status_expbar = nullptr;
	CCLabelBMFont *enemyExpLabel = nullptr;
	// The enemy's two benched heroes, mirroring the player's switch buttons.
	// Display only: the AI swaps on its own timer.
	Sprite *enemyAllyIcon1 = nullptr;
	Sprite *enemyAllyIcon2 = nullptr;
	Sprite *allyIcon1 = nullptr; // player bench, mobile Duels / Arcade
	Sprite *allyIcon2 = nullptr;
	// The player's swap buttons, one per bench slot.
	ActionButton *allySwitch1Button = nullptr;
	ActionButton *allySwitch2Button = nullptr;
	bool _allySwitchTouchPriorityFixed = false;

	ActionButton *nAttackButton;
	ActionButton *skill1Button;
	ActionButton *skill2Button;
	ActionButton *skill3Button;
	ActionButton *skill4Button;
	ActionButton *skill5Button;

	ActionButton *item1Button;
	PROP_PTR(ActionButton, item2Button, Item2Button);
	// Story mode: the item2 button reused as the interact button (null in other modes).
	ActionButton *interact_button = nullptr;
	PROP_PTR(ActionButton, item3Button, Item3Button);
	PROP_PTR(ActionButton, item4Button, Item4Button);

	MenuItemSprite *gearMenuSprite;
	ActionButton *gear1Button;
	ActionButton *gear2Button;
	ActionButton *gear3Button;
	Sprite *reportSprite;
	Sprite *reportSPCSprite;

	int _buffCount = 0;

	CCLabelBMFont *hpLabel;
	CCLabelBMFont *expLabel;

	CCLabelBMFont *coinLabel;
	CCLabelBMFont *killLabel;
	CCLabelBMFont *deadLabel;

	CCLabelBMFont *KonoLabel;
	CCLabelBMFont *AkaLabel;

	CCLabelBMFont *gameClock;
	CCLabelBMFont *heroNameLabel = nullptr;
	CCLabelBMFont *enemyNameLabel = nullptr;
	Menu *pauseNenu;
	Menu *gearMenu;

	Layer *miniLayer;
	JoyStick *_joyStick;

	Texture2D *texUI;
	SpriteBatchNode *uiBatch;

	void setHPLose(float percent);
	void setEnemyHPLose(float percent);
	// Redraws one side's chakra bar and its "N BARS" text from the pool.
	void setDuelChakraBarUI(bool playerSide);

	// Duels / Arcade (called by DuelSystem)
	// A player swap or forced switch happened on `slot`: that button now shows
	// the hero that just left the field. startCooldown is false for a forced
	// switch (death), where the slot is locked out instead.
	void shortenAllyCooldown(int slot, uint32_t ms);
	void onDuelPlayerSwapped(int slot, const string &benchedKey, bool startCooldown);
	// The enemy duelist changed: new avatar, the slot icon, and its HP.
	void onDuelEnemySwapped(int slot, const string &nowOnField, const string &benchedKey, float hpPercent);
	void refreshEnemyAvatar(const string &charName);
	void updateAllySwitchButtons(float dt);
	void setCKRLose(bool isCRK2);
	void setEXPLose();

	void initHeroInterface();
	void updateHeroNames(float dt);
	void updateBlockButton(float dt);
	void attackButtonClick(ABType type);
	void gearButtonClick(GearType type);
	void attackButtonRelease();
	void pauseButtonClick(Ref *sender);
	void gearButtonClick(Ref *sender);
	void setReport(const string &slayer, const string &dead, uint32_t killNum);
	void setReportCache();
	void setBuffDisplay(const char *buffName, float buffStayTime);
	void clearSPCReport();
	void clearBuffDisplay(Sprite *bs);

	void updateBuffDisplay(float dt);
	void updateBuffDisplay2(float dt);
	void stopSPCReport();
	void updateSPCReprot(float dt);
	void setTowerState(int charId);
	void playGameOpeningAnimation();

	CCLabelBMFont *bcdLabel1;
	CCLabelBMFont *bcdLabel2;

	void JoyStickRelease();
	void JoyStickUpdate(Vec2 direction);
	Sprite *openingSprite;

	Sprite *createReport(const string &slayer, const string &dead, float &length);
	Sprite *createSPCReport(uint32_t killNum, int num);

	bool getSkillFinish();
	bool getOugisEnable(bool isCKR2);

	Layer *ougisLayer;
	void setOugis(const string &name, Group group);
	void removeOugis();

	bool _isAllButtonLocked;

	void addMapIcon();
	// Story: minimap icons of enemies that are spawned (and removed) during the match.
	void addStoryEnemyIcon(CharacterBase *enemy);
	void removeStoryEnemyIcon(int charId);
	// Story: a minimap icon its owner places itself (flogs, interact NPCs). May be null.
	MiniIcon *addStoryIcon(const char *frameName, Vec2 position);

	void costCKR(uint32_t value, bool isCKR2);
	void setCoin(const char *value);
	bool offCoin(const char *value);

	bool init();

	void updateGears();
	void initGearButton(const string &charName);

	void initSkillButtons();
	void setSkillButtons(bool isVisable);
	void updateSkillButtons();
	void updateSpecialSkillButtons();
	void resetSkillButtons();

	CREATE_FUNC(HudLayer);

private:
	void onEnter();
	void onExit();

	bool _isInitPlayerHud = false;
	vector<ReportData> _reportListArray;
	vector<MiniIcon *> _towerIconArray;
};
