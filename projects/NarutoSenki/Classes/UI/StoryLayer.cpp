#include "UI/StoryLayer.h"
#include "StartMenu.h"
#include "Constants/UiFlowKeys.hpp"
#include "GameMode/GameModeImpl.h"
#include "LoadLayer.h"
#include "SelectLayer.h"
#include "Utils/Cocos2dxHelper.hpp"

namespace
{
bool isHeroName(const string &name)
{
	for (size_t i = 0; i < kHeroNum; i++)
		if (is_same(name.c_str(), kHeroList[i]))
			return true;
	return false;
}

// heroes[0] is the player, [1] and [2] (optional) are the tag team bench.
bool startStoryGame(const string &map, const string &mapType, const vector<string> &heroes)
{
	IGameModeHandler::MapChoice choice;
	choice.name = map;
	choice.arena = mapType == "Short";

	if (mapType != "Normal" && mapType != "Short")
	{
		CCLOG("startStoryGame: maptype must be Normal or Short, got '%s'", mapType.c_str());
		return false;
	}
	if (map.empty() || !FileUtils::sharedFileUtils()->isFileExist(choice.tmxPath()))
	{
		CCLOG("startStoryGame: map not found: %s", choice.tmxPath().c_str());
		return false;
	}
	if (heroes.empty() || heroes.size() > 3)
	{
		CCLOG("startStoryGame: give 1 to 3 characters");
		return false;
	}
	for (const auto &hero : heroes)
	{
		if (!isHeroName(hero))
		{
			CCLOG("startStoryGame: unknown character '%s'", hero.c_str());
			return false;
		}
	}

	s_GameMode = GameMode::Story;
	auto handler = static_cast<ModeStory *>(getGameModeHandler());
	handler->setOldCheats(Cheats);
	handler->init();
	handler->setStoryMap(choice);

	// The select screen is skipped, but it is also what loads these atlases.
	for (const char *plist : { "Record.plist", "Record2.plist", "Select.plist", "UI.plist", "Report.plist",
							   "Ougis.plist", "Ougis2.plist", "Map.plist", "Gears.plist" })
		addSprites(plist);

	// onInitHeros() copies the names, so this layer and `heroes` only have to outlive it.
	auto select = SelectLayer::create();
	select->setSelectHero(heroes[0].c_str());
	if (heroes.size() > 1)
		select->setCom1Select(heroes[1].c_str());
	if (heroes.size() > 2)
		select->setCom2Select(heroes[2].c_str());
	handler->setSelectLayer(select);
	handler->onInitHeros();

	SimpleAudioEngine::sharedEngine()->stopBackgroundMusic(true);

	auto loadScene = Scene::create();
	auto loadLayer = LoadLayer::create();
	loadLayer->preloadAudio();
	loadScene->addChild(loadLayer);
	Director::sharedDirector()->replaceScene(TransitionFade::create(1.25f, loadScene));
	return true;
}

// Lua: startStoryGame(map, maptype, { "Naruto", "Sasuke", "Sakura" }) -> true if it started
int luaStartStoryGame(lua_State *L)
{
	const char *map = lua_tostring(L, 1);
	const char *mapType = lua_tostring(L, 2);
	vector<string> heroes;
	if (lua_istable(L, 3))
	{
		const int count = static_cast<int>(lua_objlen(L, 3));
		for (int i = 1; i <= count; ++i)
		{
			lua_rawgeti(L, 3, i);
			const char *hero = lua_tostring(L, -1);
			heroes.push_back(hero ? hero : "");
			lua_pop(L, 1);
		}
	}
	lua_pushboolean(L, startStoryGame(map ? map : "", mapType ? mapType : "", heroes));
	return 1;
}
} // namespace

void StoryLayer::onExitTransitionDidStart()
{
	Layer::onExitTransitionDidStart();
	setKeypadEnabled(false);
}

void StoryLayer::onEnterTransitionDidFinish()
{
	Layer::onEnterTransitionDidFinish();
	setKeypadEnabled(true);

	lua_getL;
	lua_register(L, "startStoryGame", luaStartStoryGame);
}

void StoryLayer::keyBackClicked()
{
	setKeypadEnabled(false);

	lua_call_func(UiFlowKeys::kStoryBackToStartMenu);
}
