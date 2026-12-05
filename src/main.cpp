#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <cstdint>

using namespace geode::prelude;

namespace {
	bool g_enabled = true;
	int64_t g_tps = 360;

	// below this the vanilla step splitting no longer gives the exact value
	constexpr double MIN_TPS = 240.0;
	// never try to catch up more than this many seconds in one frame
	constexpr double MAX_CATCHUP = 0.25;
}

class $modify(PhysicsFpsLayer, GJBaseGameLayer) {
	struct Fields {
		double m_accum = 0.0;   // wall time that has not been turned into steps yet
		double m_stepDt = 0.0;  // dt of one physics step
		bool m_inner = false;   // true while we are feeding our own steps
	};

	// while we feed our own steps, make the game use our dt instead of its own 1/240 rounding
	double getModifiedDelta(float dt) {
		double original = GJBaseGameLayer::getModifiedDelta(dt); // keep the game's internal state updated
		auto f = m_fields.self();
		if (f->m_inner) return f->m_stepDt;
		return original;
	}

	void update(float dt) {
		auto f = m_fields.self();
		PlayLayer* pl = PlayLayer::get();

		const float timewarp = std::min(1.0f, m_gameState.m_timeWarp);

		bool normal =
			!g_enabled
			|| !pl
			|| static_cast<GJBaseGameLayer*>(pl) != static_cast<GJBaseGameLayer*>(this)
			|| !m_started
			|| m_resumeTimer > 0
			|| timewarp <= 0.0f;

		if (normal) {
			f->m_accum = 0.0;
			GJBaseGameLayer::update(dt);
			return;
		}

		const double tps = std::max(MIN_TPS, static_cast<double>(g_tps));
		const double interval = 1.0 / tps;

		f->m_accum = std::min(f->m_accum + static_cast<double>(dt), MAX_CATCHUP);

		int steps = static_cast<int>(f->m_accum / interval + 1e-6);
		f->m_accum -= steps * interval;
		if (f->m_accum < 0.0) f->m_accum = 0.0;

		f->m_stepDt = interval * timewarp;
		f->m_inner = true;

		for (int i = 0; i < steps; i++) {
			GJBaseGameLayer::update(static_cast<float>(f->m_stepDt));

			// the game counts progress in 1/240 s units, keep it correct for other step rates
			m_gameState.m_currentProgress = static_cast<int>(m_gameState.m_levelTime * 240.0);

			if (!m_started) break;
		}

		f->m_inner = false;
	}
};

$on_mod(Loaded) {
	auto mod = Mod::get();

	g_enabled = mod->getSettingValue<std::string>("physics-enabled") == "yes";
	g_tps = mod->getSettingValue<int64_t>("fps-physics");

	listenForSettingChanges<std::string>("physics-enabled", +[](std::string value) {
		g_enabled = value == "yes";
	});
	listenForSettingChanges<int64_t>("fps-physics", +[](int64_t value) {
		g_tps = value;
	});
}
