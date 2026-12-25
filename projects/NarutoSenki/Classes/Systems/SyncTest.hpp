#pragma once

// Determinism test. Set kEnabled to true, play the same match twice without
// touching the controls, and compare the SYNC lines in the log.
// With kEnabled false the game behaves as before.

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "cocos2d.h"

// Defined in cocos2dx/CCDirector.cpp. 0 = use the real frame time.
extern CC_DLL float g_ccFixedDeltaTime;

namespace SyncTest
{
constexpr bool kEnabled = true;
constexpr unsigned kSeed = 12345;
constexpr int kReportEvery = 300; // frames, 5 s
constexpr int kLastFrame = 3600;  // 60 s

inline int s_frame = 0;

// Behind setRand(): reseeding from the clock mid-match would break the test.
inline void reseed()
{
	if (!kEnabled)
		std::srand(static_cast<uint32_t>(std::time(nullptr)));
}

// Called when a match is created (hero and map picks) and again when it starts.
inline void restart()
{
	if (!kEnabled)
		return;
	std::srand(kSeed);
	s_frame = 0;
	g_ccFixedDeltaTime = 1.0f / 60.0f;
}

inline void mix(uint64_t &hash, const void *data, size_t size)
{
	auto bytes = static_cast<const unsigned char *>(data);
	for (size_t i = 0; i < size; ++i)
		hash = (hash ^ bytes[i]) * 1099511628211ULL; // FNV-1a
}

// Once per frame: hashes every hero's name, position, HP and state.
template <class Layer>
inline void tick(Layer *layer)
{
	if (!kEnabled || !layer->_isStarted || s_frame >= kLastFrame)
		return;
	if (++s_frame % kReportEvery != 0)
		return;

	uint64_t hash = 14695981039346656037ULL;
	for (auto hero : layer->_CharacterArray)
	{
		const float x = hero->getPositionX(), y = hero->getPositionY();
		const uint32_t hp = hero->getHP();
		const int state = static_cast<int>(hero->getState());
		const char *name = hero->getName().c_str();
		mix(hash, name, std::strlen(name));
		mix(hash, &x, sizeof x);
		mix(hash, &y, sizeof y);
		mix(hash, &hp, sizeof hp);
		mix(hash, &state, sizeof state);
	}
	cocos2d::CCLog("SYNC frame=%d heroes=%d hash=%016llx%s", s_frame,
				   static_cast<int>(layer->_CharacterArray.size()), static_cast<unsigned long long>(hash),
				   s_frame == kLastFrame ? " END" : "");
}
} // namespace SyncTest
