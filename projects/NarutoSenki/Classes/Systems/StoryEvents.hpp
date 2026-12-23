#pragma once
#include "Core/Warrior/Flog.hpp"
#include "GameLayer.h"
#include "HudLayer.h"
#include "GameMode/GameModeImpl.h"
#include "LoadLayer.h"
#include "MyUtils/KTools.h"

// Story mode: runs the "events" object layer of a story map. Each object has the custom
// properties:
//   event_type    flog_spawn | barrier | interact_npc | enemy_spawn
//   triggered_by  "start" = on from the beginning, else the event name that turns it on
// flog_spawn: flog_type, spawn_count, spawn_radius, trigger_event (fired when they are all dead)
// barrier:    deactivate_on. The player cannot pass its x; y does not matter.
//   trigger_event "winGame" wins the match.
// enemy_spawn: enemy_sprite, sight_radius, trigger_event (fired when it is defeated). It
//   stands still until the player is within sight_radius, then hunts for good.
// interact_npc: npc_sprite, interact_function, and for map_transfer map_name, map_type
//   (Normal | Short). The NPC only stands there; no triggered_by means it is always there.
class StoryEvents : public Node
{
public:
	static constexpr int kTag = 0x5701;
	static constexpr float kInteractRadius = 64.0f;

	// The interact button. True when it asks for a map transfer, filled into `next`.
	bool interact(IGameModeHandler::MapChoice &next)
	{
		auto player = _layer->currentPlayer;
		if (!player || player->getState() == State::DEAD)
			return false;

		const Event *nearest = nullptr;
		float best = kInteractRadius;
		for (const auto &e : _events)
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
		if (!nearest || nearest->function != "map_transfer")
			return false;

		next.name = nearest->mapName;
		next.arena = nearest->mapType == "Short";
		if ((nearest->mapType != "Normal" && nearest->mapType != "Short") || next.name.empty() ||
			!FileUtils::sharedFileUtils()->isFileExist(next.tmxPath()))
		{
			CCLOG("Story transfer: bad map_type or missing map: %s", next.tmxPath().c_str());
			return false;
		}
		return true;
	}

	// Takes this map's units off the field, before the map is changed.
	void clear()
	{
		unscheduleUpdate();
		if (_layer->currentPlayer)
			_layer->currentPlayer->_mainTarget = nullptr;
		for (auto &e : _events)
		{
			if (e.npc)
				e.npc->removeFromParent();
			for (auto flog : e.flogs)
			{
				for (auto group : { Group::Konoha, Group::Akatsuki })
				{
					auto &alive = flogsOf(group);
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
		for (auto &e : _events)
		{
			if (e.enemy)
				removeEnemy(e.enemy);
		}
		_events.clear();
	}

	static StoryEvents *create(GameLayer *layer)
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
		// Fired after the loop: fire() changes the events that are being walked.
		vector<string> fired;
		bool nearNpc = false;
		auto player = _layer->currentPlayer;
		for (auto &e : _events)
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
			else if (e.type == "enemy_spawn" && updateEnemy(e, dt))
				fired.push_back(e.trigger);
		}

		// The interact button is only there while there is someone to talk to.
		auto hud = _layer->getHudLayer();
		if (hud && hud->interact_button)
			hud->interact_button->setVisible(nearNpc && !hud->ougisLayer);

		for (const auto &name : fired)
			fire(name);
	}

	void fire(const string &name)
	{
		if (name.empty())
			return;
		CCLOG("Story event: %s", name.c_str());
		if (name == "winGame")
		{
			unscheduleUpdate();
			_layer->onGameOver(true);
			return;
		}
		for (auto &e : _events)
		{
			if (e.done)
				continue;
			if (e.type == "barrier" && e.deactivateOn == name)
				e.done = true;
			else if (!e.active && e.triggeredBy == name)
				activate(e);
		}
	}

private:
	struct Event
	{
		string type, triggeredBy, trigger, deactivateOn, flogType;
		Vec2 position;
		int count = 0;
		float radius = 0;
		bool active = false;
		bool done = false;
		int side = 0; // barrier: -1 the player is kept left of it, 1 right of it
		vector<Flog *> flogs;
		string npcName, function, mapName, mapType;
		Sprite *npc = nullptr;
		string enemyName;
		float sight = 0;
		float deadFor = 0;
		Hero *enemy = nullptr;
	};

	void load()
	{
		auto group = _layer->currentMap->objectGroupNamed("events");
		if (!group)
			return;

		Ref *object = nullptr;
		CCARRAY_FOREACH(group->getObjects(), object)
		{
			auto dict = (CCDictionary *)object;
			auto text = [dict](const char *key) { return string(dict->valueForKey(key)->getCString()); };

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
			_events.push_back(e);
		}

		for (auto &e : _events)
		{
			if (e.triggeredBy == "start" || (e.type == "interact_npc" && e.triggeredBy.empty()))
				activate(e);
		}
	}

	void activate(Event &e)
	{
		e.active = true;
		if (e.type == "interact_npc")
			spawnNpc(e);
		if (e.type == "enemy_spawn")
			spawnEnemy(e);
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
		const Group enemy = _layer->currentPlayer->getGroup() == Group::Konoha ? Group::Akatsuki : Group::Konoha;
		for (int i = 0; i < e.count; ++i)
		{
			// A random point of the circle, kept inside the walkable lane.
			const float angle = (rand() % 360) * 3.14159265f / 180.0f;
			const float distance = e.radius * sqrtf((rand() % 1001) / 1000.0f);
			const float x = e.position.x + cosf(angle) * distance;
			const float y = (std::min)(176.0f, (std::max)(16.0f, e.position.y + sinf(angle) * distance));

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
	}

	// A plain sprite playing the hero's idle frames: not a unit, so it has no HP bar, no
	// side, and nothing can target or hit it.
	void spawnNpc(Event &e)
	{
		const string &name = e.npcName;
		const string xml = format("Unit/Ninja/{}/{}.xml", name, name);
		if (name.empty() || !FileUtils::sharedFileUtils()->isFileExist(xml))
		{
			CCLOG("Story event: unknown npc_sprite '%s'", name.c_str());
			e.active = false;
			return;
		}
		LoadLayer::perloadCharIMG(name);

		// The first action of a unit file is Idle: [data, frames], each frame {"f": name}.
		CCArray *actions = CCArray::create();
		KTools::readXMLToArray(xml, actions);
		auto idle = (CCArray *)((CCArray *)actions->objectAtIndex(0))->objectAtIndex(1);
		Vector<SpriteFrame *> frames;
		Ref *object = nullptr;
		CCARRAY_FOREACH(idle, object)
		{
			const string frameName = ((CCDictionary *)object)->valueForKey("f")->getCString();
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

	static bool isHeroName(const string &name)
	{
		for (size_t i = 0; i < kHeroNum; i++)
		{
			if (is_same(name.c_str(), kHeroList[i]))
				return true;
		}
		return false;
	}

	// A real hero without AI (so it stands there) until updateEnemy() wakes it.
	void spawnEnemy(Event &e)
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

		if (auto hud = _layer->getHudLayer())
			hud->addStoryEnemyIcon(e.enemy);
	}

	// True once, a moment after the enemy was defeated.
	bool updateEnemy(Event &e, float dt)
	{
		auto enemy = e.enemy;
		auto player = _layer->currentPlayer;
		if (!enemy || !player)
			return false;

		if (enemy->getState() == State::DEAD)
		{
			e.deadFor += dt;
			if (e.deadFor < 2.5f) // let it fall first
				return false;
			// It stays dead: no respawn countdown, no body.
			enemy->unscheduleAllSelectors();
			enemy->setVisible(false);
			if (enemy->_shadow)
				enemy->_shadow->setVisible(false);
			e.done = true;
			return true;
		}

		if (!enemy->_storyHunter && enemy->getPosition().getDistance(player->getPosition()) <= e.sight)
		{
			enemy->_storyHunter = true; // never unset: it does not lose the player again
			enemy->setWalkSpeed(enemy->_originSpeed);
			enemy->doAI();
		}
		return false;
	}

	void removeEnemy(Hero *enemy)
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

	vector<Flog *> &flogsOf(Group group)
	{
		return group == Group::Konoha ? _layer->_KonohaFlogArray : _layer->_AkatsukiFlogArray;
	}

	// A dead flog removes itself from the layer's array.
	bool anyAlive(const vector<Flog *> &flogs)
	{
		for (auto flog : flogs)
		{
			for (auto group : { Group::Konoha, Group::Akatsuki })
			{
				const auto &alive = flogsOf(group);
				if (std::find(alive.begin(), alive.end(), flog) != alive.end())
					return true;
			}
		}
		return false;
	}

	void hold(Event &e)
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

	GameLayer *_layer = nullptr;
	vector<Event> _events;
};
