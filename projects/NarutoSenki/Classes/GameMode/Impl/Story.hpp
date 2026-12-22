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
//   - The stage picks its own map, and the map decides the camera: a normal map
//     (Maps/<id>.tmx) scrolls, an arena map (Maps/Duels/<id>.tmx) is fixed. See
//     setStoryMap(); nothing sets one yet, so a random normal map is used.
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

	// The map of the next stage. arena=false: Maps/<id>.tmx (scrolling camera),
	// arena=true: Maps/Duels/<id>.tmx (fixed camera). id 0: a random one of that folder.
	void setStoryMap(int id, bool arena)
	{
		_map = { id, arena };
	}

	MapChoice getMapChoice() override { return _map; }

	bool showsEnemyHud() const override { return false; }
	bool endsOnSideEliminated(bool playerSide) const override { return playerSide; }

	vector<int> getReservedArenaMaps() override { return {}; }

private:
	MapChoice _map;
};
