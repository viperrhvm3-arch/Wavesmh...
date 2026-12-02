// Wave Smoother
// Evens out uneven click rhythm while spamming in the wave. FOR FUN ONLY.
//
// How it works:
//  * Every jump press/release goes through GJBaseGameLayer::handleButton.
//  * While the player is a wave we remember the last few press times.
//  * If they look like a spam rhythm (similar intervals) we predict where the
//    next click "should" land and delay the real click a little (never earlier
//    than it was made) so it lands on that rhythm. Releases are moved the same
//    way so the hold length stays steady too.
//  * Delayed events wait in a tiny queue and are fed to the game at the start
//    of the next frame they are due in.
//
// The mod only looks at YOUR click timing. It never looks at the level, so it
// cannot "play" for you.

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <vector>

using namespace geode::prelude;

namespace {
	constexpr double kEps = 0.002; // minimum gap between two scheduled events (s)

	struct Pending {
		double at;
		bool down;
		bool p1;
	};

	struct Channel {
		std::deque<double> presses; // real press times
		double period = 0.0;        // smoothed spam period (s)
		double holdAvg = 0.0;       // smoothed hold length (s)
		double lastIdeal = -1.0;    // ideal (grid) time of the last press
		double lastFire = -1.0;     // time the last press was/will be delivered
		double lastRealPress = -1.0;
		double lastScheduled = -1.0; // latest scheduled event of any kind
		bool engaged = false;        // did the last press get smoothed?
	};

	struct State {
		double clock = 0.0; // our own clock, advanced in update()
		std::array<Channel, 2> ch;
		std::vector<Pending> queue;
		bool injecting = false;
		bool usedThisAttempt = false;
	};

	State g;

	bool optEnabled() {
		return Mod::get()->getSettingValue<bool>("enabled");
	}

	bool inWave(GJBaseGameLayer* layer, bool p1) {
		auto* p = p1 ? layer->m_player1 : layer->m_player2;
		return p && p->m_isDart;
	}

	double median(std::vector<double> v) {
		std::sort(v.begin(), v.end());
		return v[v.size() / 2];
	}

	// Decide when a real press should be delivered.
	double planPress(Channel& c, double now, bool wave) {
		auto* mod = Mod::get();
		double s = std::clamp(mod->getSettingValue<double>("strength"), 0.0, 1.0);
		size_t window = static_cast<size_t>(mod->getSettingValue<int64_t>("window"));
		double tol = mod->getSettingValue<int64_t>("tolerance") / 100.0;
		double maxInterval = mod->getSettingValue<int64_t>("max-interval") / 1000.0;
		double maxShift = mod->getSettingValue<int64_t>("max-shift") / 1000.0;

		double at = now;
		c.engaged = false;

		if (!wave) {
			c.presses.clear();
			c.period = 0.0;
			c.lastIdeal = -1.0;
		} else {
			if (!c.presses.empty() && now - c.presses.back() > maxInterval * 2.0) {
				c.presses.clear();
				c.period = 0.0;
				c.lastIdeal = -1.0;
			}
			c.presses.push_back(now);
			while (c.presses.size() > window + 1) c.presses.pop_front();

			bool spam = false;
			if (c.presses.size() >= 4) { // at least 3 intervals
				std::vector<double> iv;
				for (size_t i = 1; i < c.presses.size(); ++i) {
					iv.push_back(c.presses[i] - c.presses[i - 1]);
				}
				double m = median(iv);
				double dev = 0.0;
				for (double x : iv) dev += std::abs(x - m);
				dev /= static_cast<double>(iv.size());

				if (m >= 0.03 && m <= maxInterval && dev <= tol * m) {
					spam = true;
					c.period = c.period > 0.0 ? c.period + (m - c.period) * 0.5 : m;

					if (c.lastIdeal >= 0.0) {
						double predicted = c.lastIdeal + c.period;
						double err = now - predicted; // < 0: clicked early, > 0: late
						if (std::abs(err) <= tol * c.period) {
							double ideal = predicted + err * (1.0 - s);
							at = std::clamp(ideal, now, now + maxShift);
							c.lastIdeal = ideal;
							c.engaged = true;
						} else {
							c.lastIdeal = now; // rhythm changed, re-anchor
						}
					} else {
						c.lastIdeal = now;
					}
				}
			}
			if (!spam) {
				c.period = 0.0;
				c.lastIdeal = now;
			}
		}

		at = std::max(at, c.lastScheduled + kEps);
		if (c.engaged && at > now + 0.001) g.usedThisAttempt = true;

		c.lastRealPress = now;
		c.lastFire = at;
		c.lastScheduled = at;
		return at;
	}

	// Decide when a real release should be delivered.
	double planRelease(Channel& c, double now) {
		auto* mod = Mod::get();
		double s = std::clamp(mod->getSettingValue<double>("strength"), 0.0, 1.0);
		double maxShift = mod->getSettingValue<int64_t>("max-shift") / 1000.0;

		double realHold = c.lastRealPress >= 0.0 ? now - c.lastRealPress : 0.0;
		double at = now;

		if (c.engaged && c.lastFire >= 0.0) {
			double hold = c.holdAvg > 0.0 ? c.holdAvg : realHold;
			if (c.period > 0.0) hold = std::min(hold, c.period * 0.8);
			double desired = c.lastFire + hold * s + realHold * (1.0 - s);
			at = std::clamp(desired, now, now + maxShift);
		}

		if (realHold > 0.0) {
			c.holdAvg = c.holdAvg > 0.0 ? c.holdAvg + (realHold - c.holdAvg) * 0.4 : realHold;
		}

		at = std::max(at, c.lastScheduled + kEps);
		c.lastScheduled = at;
		return at;
	}

	void deliver(GJBaseGameLayer* layer, bool down, bool p1) {
		g.injecting = true;
		layer->handleButton(down, 1, p1);
		g.injecting = false;
	}

	void flush(GJBaseGameLayer* layer) {
		if (g.queue.empty()) return;
		std::stable_sort(g.queue.begin(), g.queue.end(), [](Pending const& a, Pending const& b) {
			return a.at < b.at;
		});
		size_t n = 0;
		while (n < g.queue.size() && g.queue[n].at <= g.clock) ++n;
		if (n == 0) return;

		std::vector<Pending> due(g.queue.begin(), g.queue.begin() + n);
		g.queue.erase(g.queue.begin(), g.queue.begin() + n);
		for (auto const& e : due) deliver(layer, e.down, e.p1);
	}

	void resetState() {
		g = State{};
	}
}

class $modify(WaveSmootherLayer, GJBaseGameLayer) {
	void handleButton(bool down, int button, bool isPlayer1) {
		bool inPlay = typeinfo_cast<PlayLayer*>(this) != nullptr;
		if (g.injecting || button != 1 || !inPlay || (!optEnabled() && g.queue.empty())) {
			GJBaseGameLayer::handleButton(down, button, isPlayer1);
			return;
		}

		auto& c = g.ch[isPlayer1 ? 0 : 1];
		double now = g.clock;
		double at;

		if (down) {
			at = planPress(c, now, inWave(this, isPlayer1));
		} else {
			at = planRelease(c, now);
		}

		if (at <= now) {
			GJBaseGameLayer::handleButton(down, button, isPlayer1);
		} else {
			g.queue.push_back({at, down, isPlayer1});
		}
	}

	void update(float dt) {
		if (auto* pl = typeinfo_cast<PlayLayer*>(this)) {
			g.clock += dt;
			flush(this);

			// Watermark follows the "enabled" setting.
			if (pl->m_uiLayer) {
				if (auto* w = pl->m_uiLayer->getChildByID("watermark"_spr)) {
					w->setVisible(optEnabled());
				}
			}
		}
		GJBaseGameLayer::update(dt);
	}
};

class $modify(WaveSmootherPlay, PlayLayer) {
	void setupHasCompleted() {
		PlayLayer::setupHasCompleted();
		resetState();

		if (!m_uiLayer) return;
		auto win = CCDirector::get()->getWinSize();
		auto* label = CCLabelBMFont::create("Wave Smoother - fun only, not legit", "bigFont.fnt");
		label->setScale(0.3f);
		label->setOpacity(120);
		label->setAnchorPoint({0.5f, 0.f});
		label->setPosition({win.width / 2.f, 3.f});
		label->setID("watermark"_spr);
		label->setZOrder(1000);
		m_uiLayer->addChild(label);
	}

	void resetLevel() {
		resetState();
		PlayLayer::resetLevel();
	}

	void levelComplete() {
		// If the smoothing changed the timing of any click in this attempt,
		// mark the run as a test run so it is not saved as a legit completion.
		if (g.usedThisAttempt) {
			m_isTestMode = true;
		}
		PlayLayer::levelComplete();
	}
};
