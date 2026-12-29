#pragma once
#include "GameMode/Impl/Duels.hpp"

// Story mode.
//
// A technical mode: it has no button in the game mode menu (GameModeLayer), it is
// entered from the story screens. It is built on Duels, so the player gets the duel
// controls: the shared chakra pool, the tag team swap buttons (a main hero plus two
// bench heroes), no towers, no flogs, no passive regeneration.
//
// What differs from Duels:
//   - Enemies are not always there. The match starts with the player's side only,
//     and the enemy duelist status in the HUD is never drawn.
//   - Only the player's side running out of heroes ends the match. Beating every
//     enemy that is on the field does not.
//   - The maps are the story's own (Story/Normal scrolls, Story/Duels is a fixed
//     arena), chosen by name. The story script starts a stage with
//     startStoryGame() (see UI/DialogueLayer.cpp).
class ModeStory : public ModeDuels
{
public:
	void init() override
	{
		CCLOG("Enter Story mode.");

		hudHooked = false;

		gd.isHardCore = true;
		gd.enableGear = false;
		setSkipFlogInit(true);
	}

	void onInitHeros() override
	{
		// Only the player's duelist; the enemies join the stage later.
		initHeros(1, 0, nullptr, Group::Konoha);

		playerBench.clear();
		enemyBench.clear();

		if (selectLayer->_com1Select)
			playerBench.push_back(selectLayer->_com1Select);
		if (selectLayer->_com2Select)
			playerBench.push_back(selectLayer->_com2Select);
	}

	// The map of the next stage (see MapChoice).
	void setStoryMap(const MapChoice &map) { _map = map; }

	MapChoice getMapChoice() override { return _map; }

	// Level, coins and HP like any duelist. Chakra is the enemy side's pool.
	void equipStageEnemy(Hero *hero) override { equip(hero, false); }

	bool showsEnemyHud() const override { return false; }
	bool endsOnSideEliminated(bool playerSide) const override { return playerSide; }

	vector<int> getReservedArenaMaps() override { return {}; }

private:
	MapChoice _map;
};
