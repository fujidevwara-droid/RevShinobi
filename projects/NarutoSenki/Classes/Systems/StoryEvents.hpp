#pragma once
#include "Core/Warrior/Flog.hpp"
#include "GameLayer.h"
#include "HudLayer.h"
#include "GameMode/GameModeImpl.h"
#include "LoadLayer.h"
#include "MyUtils/KTools.h"
#include <map>
#include <set>
#include "BGLayer.h"

// Story mode: runs the "events" object layer of a story map. Each object has the custom
// properties:
//   event_type    flog_spawn | barrier | interact_npc | enemy_spawn
//   triggered_by  "start" = on from the beginning, else the event name that turns it on
// flog_spawn: flog_type, spawn_count, spawn_radius, trigger_event (fired when they are all dead)
// barrier:    deactivate_on, barrier_sprite (optional, Resources/Story/<name>.png). The
//   player cannot pass its x; y does not matter.
//   trigger_event "winGame" wins the match.
// enemy_spawn: enemy_sprite, sight_radius, trigger_event (fired when it is defeated). It
//   stands still until the player is within sight_radius, then hunts for good.
// interact_npc: npc_sprite, interact_function (map_transfer | triggerEvent), and for
//   map_transfer map_name, map_type (Normal | Short). triggerEvent fires eventToTrigger.
//   The NPC only stands there; no triggered_by means it is always there.
// enemy_spawn also: onAggro (fired the first time the player is within sight_radius).
// quest_manager: quest_title, complete_on (event that finishes it). Counts 0/1.
// flog_spawn with quest_title: the quest starts when the flogs spawn and counts the dead.
// enemy_spawn with quest_title: startQuestOn "start" (on spawn, default) or "aggro".
// One quest is shown at a time, the oldest unfinished one.
// dialogue_opener: dialogue_location, dialogue_name, onDialogueEnd (event fired after it,
//   or "map_transfer", which uses this object's map_name and map_type).
class StoryEvents : public Node
{
public:
	static constexpr int kTag = 0x5701;
	static constexpr float kInteractRadius = 64.0f;

	// The interact button. True when it asks for a map transfer, filled into `next`.
	bool interact(IGameModeHandler::MapChoice& next)
	{
		auto player = _layer->currentPlayer;
		if (!player || player->getState() == State::DEAD || _fading)
			return false;

		const Event* nearest = nullptr;
		float best = kInteractRadius;
		for (const auto& e : _events)
		{
			if (e.type != "interact_npc" || !e.active)
				continue;
			const float distance = player->getPosition().getDistance(e.position);
			if (distance <= best)
			{
				best = distance;
				nearest = &e;
			}
		}
		if (!nearest)
			return false;

		if (nearest->function == "map_transfer")
		{
			if (mapChoice(*nearest, next))
				startTransfer(next);
			return false; // update() changes the map once the screen is black
		}

		if (nearest->function == "triggerEvent")
		{
			fire(nearest->eventToTrigger);
		}
		return false;
	}

	// Quest tracker: hidden until a quest is set. count is the progress text, such as "0/5".
	void setQuest(const string& title, const string& count)
	{
		auto hud = _layer->getHudLayer();
		if (!hud)
			return;
		if (!_questTitle)
		{
			// Offsets from the top left corner. Title is styled like the HP number,
			// count in the same font, a little smaller.
			_questTitle = CCLabelBMFont::create(title.c_str(), Fonts::Default);
			_questTitle->setScale(0.35f);
			_questTitle->setAnchorPoint(Vec2(0, 0));
			_questTitle->setPosition(Vec2(8, winSize.height - 143));
			hud->addChild(_questTitle, 5000);

			_questCount = CCLabelBMFont::create(count.c_str(), Fonts::Default);
			_questCount->setScale(0.3f); // arial.fnt has no "/"
			_questCount->setAnchorPoint(Vec2(0, 0));
			_questCount->setPosition(Vec2(14, winSize.height - 159));
			hud->addChild(_questCount, 5000);
		}
		_questTitle->setString(title.c_str());
		_questCount->setString(count.c_str());
		_questTitle->setVisible(true);
		_questCount->setVisible(true);
	}

	void hideQuest()
	{
		if (!_questTitle)
			return;
		_questTitle->setVisible(false);
		_questCount->setVisible(false);
	}

	// Takes this map's units off the field, before the map is changed.
	void clear()
	{
		unscheduleUpdate();
		removeIcons();
		// The labels are on the HUD, which outlives this map.
		if (_questTitle)
		{
			_questTitle->removeFromParent();
			_questCount->removeFromParent();
			_questTitle = _questCount = nullptr;
		}
		if (_layer->currentPlayer)
			_layer->currentPlayer->_mainTarget = nullptr;
		for (auto& e : _events)
		{
			removeProps(e);
			if (e.npc)
				e.npc->removeFromParent();
			for (auto flog : e.flogs)
			{
				for (auto group : { Group::Konoha, Group::Akatsuki })
				{
					auto& alive = flogsOf(group);
					auto at = std::find(alive.begin(), alive.end(), flog);
					if (at == alive.end())
						continue;
					alive.erase(at);
					CCNotificationCenter::sharedNotificationCenter()->removeAllObservers(flog);
					flog->unscheduleAllSelectors();
					flog->stopAllActions();
					flog->removeFromParent();
				}
			}
		}
		for (auto& e : _events)
		{
			if (e.enemy)
				removeEnemy(e.enemy);
		}
		_dialogues.clear();
		_quests.clear();
		_events.clear();
	}

	static StoryEvents* create(GameLayer* layer)
	{
		auto node = new StoryEvents();
		node->_layer = layer;
		node->init();
		node->autorelease();
		return node;
	}

	bool init() override
	{
		if (!Node::init())
			return false;
		load();
		scheduleUpdate();
		return true;
	}

	void update(float dt) override
	{
		if (_fading)
		{
			_fadeTime += dt;
			if (_fadeTime < kFadeTime)
				return;
			// changeStoryMap() removes this node, so keep it alive until we return.
			retain();
			autorelease();
			// Quests from a quest_manager follow the player to the next map.
			for (const auto& q : _quests)
			{
				if (q.source < 0 && !q.complete)
					_carried.push_back(q);
			}
			_layer->changeStoryMap(_next.name, _next.arena);
			return;
		}

		// Opened here, not in activate(), which can run before the match scene is up.
		// The match does not update under the dialogue, so the next call means it closed.
		if (!_dialogues.empty())
		{
			const Event& e = *_dialogues.front();
			if (!_dialogueShown && showDialogue(e))
			{
				_dialogueShown = true;
				return;
			}
			_dialogueShown = false;
			_dialogues.erase(_dialogues.begin());
			_layer->_isPause = false;
			if (e.onDialogueEnd != "map_transfer")
			{
				fire(e.onDialogueEnd);
				return;
			}
			IGameModeHandler::MapChoice next;
			if (mapChoice(e, next))
				startTransfer(next);
			return;
		}

		// Fired after the loop: fire() changes the events that are being walked.
		vector<string> fired;
		bool nearNpc = false;
		auto player = _layer->currentPlayer;
		for (auto& e : _events)
		{
			if (e.type == "interact_npc" && e.active && player &&
				player->getPosition().getDistance(e.position) <= kInteractRadius)
				nearNpc = true;
			if (!e.active || e.done)
				continue;
			if (e.type == "flog_spawn")
			{
				if (!anyAlive(e.flogs))
				{
					e.done = true;
					fired.push_back(e.trigger);
				}
			}
			else if (e.type == "barrier")
				hold(e);
			else if (e.type == "enemy_spawn")
			{
				const bool wasHunting = e.enemy && e.enemy->_storyHunter;
				if (updateEnemy(e, dt))
					fired.push_back(e.trigger);
				else if (!wasHunting && e.enemy && e.enemy->_storyHunter)
				{
					if (e.startQuestOn == "aggro")
						addQuest(e);
					fired.push_back(e.onAggro);
				}
			}
		}

		// The interact button is only there while there is someone to talk to.
		auto hud = _layer->getHudLayer();
		if (hud && hud->interact_button)
			hud->interact_button->setVisible(nearNpc && !hud->ougisLayer);

		for (const auto& name : fired)
			fire(name);
		updateQuest(dt);
		syncIcons();
	}

	// Minimap: guardian_icon for who can be talked to, barrier_icon for barriers still up,
	// enemyflog_icon for flogs. Enemy heroes get theirs in HudLayer::addStoryEnemyIcon().
	void syncIcons()
	{
		auto hud = _layer->getHudLayer();
		if (!hud)
			return;
		const bool mainShown = _layer->observerStage().id == kMainStage;

		for (auto& e : _events)
		{
			const bool barrier = e.type == "barrier" && e.active && !e.done;
			if (!e.npc && !barrier)
				continue;
			if (!e.icon)
				e.icon = barrier
				? hud->addStoryIcon("barrier_icon.png", Vec2(e.position.x, 0.0f))
				: hud->addStoryIcon("guardian_icon.png", e.position);
			if (e.icon)
				e.icon->setVisible(mainShown);
		}

		// Dead flogs have left the layer's arrays, so only living ones are read.
		std::set<Flog*> alive;
		for (const auto& e : _events)
		{
			for (auto flog : e.flogs)
			{
				for (auto group : { Group::Konoha, Group::Akatsuki })
				{
					const auto& list = flogsOf(group);
					if (std::find(list.begin(), list.end(), flog) != list.end())
						alive.insert(flog);
				}
			}
		}
		for (auto it = _flogIcons.begin(); it != _flogIcons.end();)
		{
			if (alive.count(it->first))
				++it;
			else
			{
				it->second->removeFromParent();
				it = _flogIcons.erase(it);
			}
		}
		for (auto flog : alive)
		{
			auto& icon = _flogIcons[flog];
			if (!icon)
				icon = hud->addStoryIcon("enemyflog_icon.png", flog->getPosition());
			if (!icon)
			{
				_flogIcons.erase(flog);
				continue;
			}
			icon->updatePosition(flog->getPosition());
			icon->setVisible(mainShown);
		}
	}

	void removeIcons()
	{
		for (auto& e : _events)
		{
			if (e.icon)
				e.icon->removeFromParent();
			e.icon = nullptr;
		}
		for (auto& entry : _flogIcons)
			entry.second->removeFromParent();
		_flogIcons.clear();
	}

	void fire(const string& name)
	{
		if (name.empty())
			return;
		CCLOG("Story event: %s", name.c_str());
		for (auto& q : _quests)
		{
			if (q.completeOn == name)
				q.complete = true;
		}
		if (name == "winGame")
		{
			unscheduleUpdate();
			_layer->onGameOver(true);
			return;
		}
		for (auto& e : _events)
		{
			if (e.done)
				continue;
			if (e.type == "quest_manager" && e.completeOn == name)
				e.done = true;
			else if (e.type == "barrier" && e.deactivateOn == name)
			{
				e.done = true;
				removeProps(e);
				if (e.icon)
					e.icon->removeFromParent();
				e.icon = nullptr;
			}
			else if (!e.active && e.triggeredBy == name)
				activate(e);
		}
	}

private:
	struct Quest
	{
		string title, completeOn;
		int source = -1; // index of the spawn that is counted, -1 for a quest_manager
		bool complete = false;
		float shownDone = 0; // seconds it has stayed on screen since completing
	};

	struct Event
	{
		string type, triggeredBy, trigger, deactivateOn, flogType;
		Vec2 position;
		int count = 0;
		float radius = 0;
		bool active = false;
		bool done = false;
		int side = 0; // barrier: -1 the player is kept left of it, 1 right of it
		vector<Flog*> flogs;
		string npcName, function, mapName, mapType;
		Sprite* npc = nullptr;
		MiniIcon* icon = nullptr; // the NPC's or barrier's, on the minimap
		string enemyName;
		float sight = 0;
		float deadFor = 0;
		Hero* enemy = nullptr;
		string barrierSprite;
		string questTitle, completeOn, startQuestOn;
		vector<Sprite*> props; // the barrier's pictures
		string eventToTrigger, onAggro, onDialogueEnd, dialogueLocation, dialogueName;
	};

	bool mapChoice(const Event& e, IGameModeHandler::MapChoice& next)
	{
		next.name = e.mapName;
		next.arena = e.mapType == "Short";
		if ((e.mapType != "Normal" && e.mapType != "Short") || next.name.empty() ||
			!FileUtils::sharedFileUtils()->isFileExist(next.tmxPath()))
		{
			CCLOG("Story transfer: bad map_type or missing map: %s", next.tmxPath().c_str());
			return false;
		}
		return true;
	}

	// Fades to black and back. The cover is on the scene, so it outlives this node.
	void startTransfer(const IGameModeHandler::MapChoice& next)
	{
		_next = next;
		_fading = true;
		_fadeTime = 0;
		auto cover = LayerColor::create(ccc4(0, 0, 0, 0), winSize.width, winSize.height);
		cover->runAction(Sequence::create(CCFadeTo::create(kFadeTime, 255), DelayTime::create(0.15f),
			CCFadeTo::create(kFadeTime, 0), CCRemoveSelf::create(), nullptr));
		Director::sharedDirector()->getRunningScene()->addChild(cover, 1000);
	}

	// Pushes a scene over the match, like the pause menu, and lets Lua put a DialogueLayer
	// on it. False if the dialogue file is missing or fails to load.
	bool showDialogue(const Event& e)
	{
		const string path = format("story/{}/{}", e.dialogueLocation, e.dialogueName);
		auto files = FileUtils::sharedFileUtils();
		if (!files->isFileExist(files->fullPathForFilename((path + ".lua").c_str())))
		{
			CCLOG("Story dialogue: missing lua/%s.lua", path.c_str());
			return false;
		}
		string module = path;
		std::replace(module.begin(), module.end(), '/', '.');

		auto running = Director::sharedDirector()->getRunningScene();
		auto bg = (BGLayer*)running->getChildren()->objectAtIndex(0);
		auto shot = RenderTexture::create(winSize.width, winSize.height);
		shot->begin();
		bg->visit();
		_layer->visit();
		shot->end();

		auto scene = Scene::create();
		auto back = Sprite::createWithTexture(shot->getSprite()->getTexture());
		back->setAnchorPoint(Vec2(0, 0));
		back->setFlipY(true);
		scene->addChild(back, -200);
		scene->addChild(LayerColor::create(ccc4(0, 0, 0, 150), winSize.width, winSize.height), -150);

		auto stack = LuaEngine::defaultEngine()->getLuaStack();
		lua_State* L = stack->getLuaState();
		lua_getglobal(L, "openStoryDialogue");
		stack->pushCCObject(scene, "CCScene");
		stack->pushString(module.c_str());
		if (!stack->executeFunction(2))
			return false;

		_layer->_isPause = true;
		Director::sharedDirector()->pushScene(scene);
		return true;
	}

	void load()
	{
		auto group = _layer->currentMap->objectGroupNamed("events");
		if (!group)
			return;

		Ref* object = nullptr;
		CCARRAY_FOREACH(group->getObjects(), object)
		{
			auto dict = (CCDictionary*)object;
			auto text = [dict](const char* key) { return string(dict->valueForKey(key)->getCString()); };

			Event e;
			e.type = text("event_type");
			e.triggeredBy = text("triggered_by");
			e.trigger = text("trigger_event");
			e.deactivateOn = text("deactivate_on");
			e.flogType = text("flog_type");
			e.count = dict->valueForKey("spawn_count")->intValue();
			e.radius = dict->valueForKey("spawn_radius")->floatValue();
			e.position = Vec2(dict->valueForKey("x")->floatValue(), dict->valueForKey("y")->floatValue());
			e.npcName = text("npc_sprite");
			e.function = text("interact_function");
			e.mapName = text("map_name");
			e.mapType = text("map_type");
			e.enemyName = text("enemy_sprite");
			e.sight = dict->valueForKey("sight_radius")->floatValue();
			e.eventToTrigger = text("eventToTrigger");
			e.barrierSprite = text("barrier_sprite");
			e.questTitle = text("quest_title");
			e.completeOn = text("complete_on");
			e.startQuestOn = text("startQuestOn");
			e.onAggro = text("onAggro");
			e.onDialogueEnd = text("onDialogueEnd");
			e.dialogueLocation = text("dialogue_location");
			e.dialogueName = text("dialogue_name");
			_events.push_back(e);
		}

		_quests = std::move(_carried);
		_carried.clear();

		for (auto& e : _events)
		{
			if (e.triggeredBy == "start" || (e.type == "interact_npc" && e.triggeredBy.empty()))
				activate(e);
		}
	}

	void activate(Event& e)
	{
		e.active = true;
		if (e.type == "barrier")
			spawnBarrier(e);
		if (e.type == "dialogue_opener")
		{
			e.done = true;
			_dialogues.push_back(&e);
		}
		if (e.type == "interact_npc")
			spawnNpc(e);
		if (e.type == "enemy_spawn")
		{
			spawnEnemy(e);
			if (e.enemy && e.startQuestOn != "aggro")
				addQuest(e);
		}
		if (e.type == "quest_manager" && !e.questTitle.empty())
			_quests.push_back({ e.questTitle, e.completeOn });
		if (e.type != "flog_spawn")
			return;

		// A missing or misspelled flog would crash while loading its data.
		if (!FileUtils::sharedFileUtils()->isFileExist(format("Unit/Flog/{}.xml", e.flogType)))
		{
			CCLOG("Story event: unknown flog_type '%s'", e.flogType.c_str());
			e.done = true;
			return;
		}

		addSprites("UI/hpBar/flogBar.plist");
		addSprites(format("Unit/Flog/{}.plist", e.flogType).c_str());
		const Group enemy = _layer->currentPlayer->getGroup() == Group::Konoha ? Group::Akatsuki : Group::Konoha;
		// Evenly spaced on one ring. It is kept small enough to fit the walkable lane
		// (y 16 to 176) and its centre is moved inside, so it stays round.
		const float ring = e.count > 1
			? (std::min)({ e.radius, 80.0f, (std::max)(24.0f, e.count * 8.0f) })
			: 0.0f;
		const float centreY = (std::min)(176.0f - ring, (std::max)(16.0f + ring, e.position.y));
		for (int i = 0; i < e.count; ++i)
		{
			const float angle = i * 2.0f * 3.14159265f / e.count;
			const float x = e.position.x + cosf(angle) * ring;
			const float y = centreY + sinf(angle) * ring;

			auto flog = Flog::create();
			flog->setID(e.flogType, Role::Flog, enemy);
			flog->_mainPosY = y;
			flog->_holdsGround = true;
			if (e.sight > 0) // optional sight_radius property
				flog->_sightRadius = e.sight;
			flog->setPosition(Vec2(x, y));
			flog->setHPbar();
			flog->idle();
			flog->doAI();
			flogsOf(enemy).push_back(flog);
			_layer->addChild(flog, -int(y));
			e.flogs.push_back(flog);
		}
		addQuest(e);
	}

	// Only the picture: hold() is what stops the player.
	void spawnBarrier(Event& e)
	{
		if (e.barrierSprite.empty())
			return;
		auto files = FileUtils::sharedFileUtils();
		const string path = files->fullPathForFilename(format("Story/{}.png", e.barrierSprite).c_str());
		if (!files->isFileExist(path))
		{
			CCLOG("Story event: missing barrier_sprite '%s'", e.barrierSprite.c_str());
			return;
		}
		// Heights as Tiled shows them (from the top of the map); the game counts from the bottom.
		const float mapHeight = _layer->currentMap->getMapSize().height * _layer->currentMap->getTileSize().height;
		for (float tiledY : { 192.0f, 256.0f, 320.0f })
		{
			const float y = mapHeight - tiledY;
			auto prop = Sprite::create(path.c_str());
			prop->setAnchorPoint(Vec2(0.5f, 0));
			prop->setPosition(Vec2(e.position.x, y));
			_layer->addChild(prop, -int(y));
			e.props.push_back(prop);
		}
	}

	void removeProps(Event& e)
	{
		for (auto prop : e.props)
			prop->removeFromParent();
		e.props.clear();
	}

	void addQuest(const Event& e)
	{
		if (!e.questTitle.empty())
			_quests.push_back({ e.questTitle, "", int(&e - _events.data()) });
	}

	int aliveCount(const vector<Flog*>& flogs)
	{
		int count = 0;
		for (auto flog : flogs)
		{
			if (anyAlive({ flog }))
				count++;
		}
		return count;
	}

	// Shows the oldest quest. A finished one stays for kQuestLinger before the next.
	void updateQuest(float dt)
	{
		for (auto& q : _quests)
		{
			if (q.complete || q.source < 0)
				continue;
			const Event& e = _events[q.source];
			q.complete = e.type == "flog_spawn" ? aliveCount(e.flogs) == 0
				: !e.enemy || e.enemy->getState() == State::DEAD;
		}

		// One that finished while waiting behind another is never shown.
		for (size_t i = _quests.size(); i > 1; --i)
		{
			if (_quests[i - 1].complete)
				_quests.erase(_quests.begin() + (i - 1));
		}

		if (!_quests.empty() && _quests.front().complete)
		{
			_quests.front().shownDone += dt;
			if (_quests.front().shownDone >= kQuestLinger)
				_quests.erase(_quests.begin());
		}

		if (_quests.empty())
		{
			hideQuest();
			return;
		}

		const Quest& q = _quests.front();
		int total = 1;
		int done = q.complete ? 1 : 0;
		if (q.source >= 0 && _events[q.source].type == "flog_spawn")
		{
			const auto& flogs = _events[q.source].flogs;
			total = int(flogs.size());
			done = q.complete ? total : total - aliveCount(flogs);
		}
		setQuest("\"" + q.title + "\"", format("{}/{}{}", done, total, q.complete ? " Quest Complete" : "").c_str());
	}

	// A plain sprite playing the hero's idle frames: not a unit, so it has no HP bar, no
	// side, and nothing can target or hit it.
	void spawnNpc(Event& e)
	{
		const string& name = e.npcName;
		const string xml = format("Unit/Ninja/{}/{}.xml", name, name);
		if (name.empty() || !FileUtils::sharedFileUtils()->isFileExist(xml))
		{
			CCLOG("Story event: unknown npc_sprite '%s'", name.c_str());
			e.active = false;
			return;
		}
		LoadLayer::perloadCharIMG(name);

		// The first action of a unit file is Idle: [data, frames], each frame {"f": name}.
		CCArray* actions = CCArray::create();
		KTools::readXMLToArray(xml, actions);
		auto idle = (CCArray*)((CCArray*)actions->objectAtIndex(0))->objectAtIndex(1);
		Vector<SpriteFrame*> frames;
		Ref* object = nullptr;
		CCARRAY_FOREACH(idle, object)
		{
			const string frameName = ((CCDictionary*)object)->valueForKey("f")->getCString();
			if (auto frame = getSpriteFrame(frameName))
				frames.pushBack(frame);
		}
		if (frames.empty())
		{
			e.active = false;
			return;
		}

		e.npc = Sprite::createWithSpriteFrame(frames.at(0));
		e.npc->setAnchorPoint(Vec2(0.5f, 0));
		e.npc->setPosition(e.position);
		if (frames.size() > 1)
			e.npc->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 1.0f / 5))));
		_layer->addChild(e.npc, -int(e.position.y));
	}

	static bool isHeroName(const string& name)
	{
		for (size_t i = 0; i < kHeroNum; i++)
		{
			if (is_same(name.c_str(), kHeroList[i]))
				return true;
		}
		return false;
	}

	// A real hero without AI (so it stands there) until updateEnemy() wakes it.
	void spawnEnemy(Event& e)
	{
		if (!isHeroName(e.enemyName) || !_layer->currentPlayer)
		{
			CCLOG("Story event: unknown enemy_sprite '%s'", e.enemyName.c_str());
			e.done = true;
			return;
		}
		LoadLayer::perloadCharIMG(e.enemyName);

		static int nextCharId = 200; // apart from the duelists' ids
		const Group group = _layer->currentPlayer->getGroup() == Group::Konoha ? Group::Akatsuki : Group::Konoha;
		e.enemy = _layer->addHero(e.enemyName, Role::Com, group, e.position, nextCharId++);
		getGameModeHandler()->equipStageEnemy(e.enemy);
		// Should read level 6 and twice the normal HP.
		CCLOG("Story enemy %s: level %d, max HP %d", e.enemyName.c_str(), (int)e.enemy->getLV(), (int)e.enemy->getMaxHP());

		if (auto hud = _layer->getHudLayer())
			hud->addStoryEnemyIcon(e.enemy);
	}

	// True once, a moment after the enemy was defeated.
	bool updateEnemy(Event& e, float dt)
	{
		auto enemy = e.enemy;
		auto player = _layer->currentPlayer;
		if (!enemy || !player)
			return false;

		if (enemy->getState() == State::DEAD)
		{
			e.deadFor += dt;
			if (e.deadFor < (e.trigger == "winGame" ? 0.8f : 2.5f)) // let it fall first
				return false;
			// It stays dead: no respawn countdown, no body.
			enemy->unscheduleAllSelectors();
			enemy->setVisible(false);
			if (enemy->_shadow)
				enemy->_shadow->setVisible(false);
			e.done = true;
			return true;
		}

		// Not in the duel roster, so the pool does not ready her ultimates by itself.
		_layer->duel().syncFlags(enemy, false);

		if (!enemy->_storyHunter && enemy->getPosition().getDistance(player->getPosition()) <= e.sight)
		{
			enemy->_storyHunter = true; // never unset: it does not lose the player again
			enemy->setWalkSpeed(enemy->_originSpeed);
			enemy->doAI();
		}
		return false;
	}

	void removeEnemy(Hero* enemy)
	{
		if (auto hud = _layer->getHudLayer())
			hud->removeStoryEnemyIcon(enemy->getCharId());
		CCNotificationCenter::sharedNotificationCenter()->removeAllObservers(enemy);
		enemy->unscheduleAllSelectors();
		enemy->stopAllActions();
		_layer->clearAllFlogsMainTarget(enemy);
		if (enemy->_shadow)
			enemy->_shadow->removeFromParent();
		std::erase(_layer->_CharacterArray, enemy);
		enemy->removeFromParent();
	}

	vector<Flog*>& flogsOf(Group group)
	{
		return group == Group::Konoha ? _layer->_KonohaFlogArray : _layer->_AkatsukiFlogArray;
	}

	// A dead flog removes itself from the layer's array.
	bool anyAlive(const vector<Flog*>& flogs)
	{
		for (auto flog : flogs)
		{
			for (auto group : { Group::Konoha, Group::Akatsuki })
			{
				const auto& alive = flogsOf(group);
				if (std::find(alive.begin(), alive.end(), flog) != alive.end())
					return true;
			}
		}
		return false;
	}

	void hold(Event& e)
	{
		auto player = _layer->currentPlayer;
		if (!player)
			return;
		const float x = player->getPositionX();
		if (e.side == 0)
			e.side = x <= e.position.x ? -1 : 1;
		if ((e.side < 0 && x > e.position.x) || (e.side > 0 && x < e.position.x))
			player->setPositionX(e.position.x);
	}

	GameLayer* _layer = nullptr;
	vector<Event> _events;
	std::map<Flog*, MiniIcon*> _flogIcons;
	CCLabelBMFont* _questTitle = nullptr;
	CCLabelBMFont* _questCount = nullptr;
	static constexpr float kQuestLinger = 0.9f;
	vector<Quest> _quests;
	static inline vector<Quest> _carried; // only filled during a map change
	vector<const Event*> _dialogues;
	bool _dialogueShown = false;
	static constexpr float kFadeTime = 0.35f;
	IGameModeHandler::MapChoice _next;
	bool _fading = false;
	float _fadeTime = 0;
};