#pragma once
#include <array>
#include <memory>

// #include "GameMode/Impl/Regular.hpp"
#include "GameMode/Impl/1v1.hpp"
#include "GameMode/Impl/3v3.hpp"
#include "GameMode/Impl/4v4.hpp"

#include "GameMode/Impl/HardCore.hpp"

#include "GameMode/Impl/Boss.hpp"
#include "GameMode/Impl/Clone.hpp"

#include "GameMode/Impl/Deathmatch.hpp"
#include "GameMode/Impl/RandomDeathmatch.hpp"

#include "GameMode/Impl/Duels.hpp"
#include "GameMode/Impl/Arcade.hpp"

#include "GameMode/Impl/Story.hpp"

extern GameMode s_GameMode;
extern std::array<std::unique_ptr<IGameModeHandler>, GameMode::__Internal_Max_Length> s_ModeHandlers;

inline GameMode getGameMode()
{
	return s_GameMode;
}

// True for the duel-style modes (Duels, Arcade and Story: shared chakra, tag team, no towers or flogs). They are open-ended runs
// rather than a normal timed team match, so checks like "fastest win" bonuses
// or per-hero story best times must not apply to them. Use this instead of
// comparing against a single mode.
inline bool isDuelMode()
{
	return s_GameMode == GameMode::Duels || s_GameMode == GameMode::Arcade || s_GameMode == GameMode::Story;
}

inline bool isStoryMode()
{
	return s_GameMode == GameMode::Story;
}

inline IGameModeHandler *getGameModeHandler()
{
	return s_ModeHandlers[static_cast<size_t>(s_GameMode)].get();
}

// The top right of the HUD holds one of two things, never both: the normal mode's minimap
// or the duel enemy status. Story uses the minimap (its handler hides the enemy status);
// Duels and Arcade show the enemy.
inline bool usesMinimap()
{
	return !isDuelMode() || (isStoryMode() && !getGameModeHandler()->showsEnemyHud());
}

// True when the stage's map is an arena (Maps/Duels, fixed camera) rather than a normal
// scrolling map. Duels and Arcade always play on arenas; Story picks per stage.
inline bool isArenaMap()
{
	if (s_GameMode == GameMode::Story)
		return getGameModeHandler()->getMapChoice().arena;
	return isDuelMode();
}
