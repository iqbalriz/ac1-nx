// ac1-nx (2026-12-26): app/src/ac1_crowd_rule.h, how ac1_crowd_auto picks the crowd's size.
//  - Without an argument: what the rule promises, on made-up windows and on a crowd that behaves as the game's does.
//  - With a console log of the rule of 2026-12-25 (ac1_crowd_auto with ac1_crowd_log = true, 25 to 100 %): that rule must give
//    the log's own steps; then the rule by the limit goes the same way, stretch by stretch of the log's ac1_set_at. Its people
//    and times are a MODEL (People below, and 0.155 ms a person), not a measurement. -v: every window.
//
// Build: clang++ -std=c++20 -O2 -I app/src tools/tests/ac1_crowd_rule_test.cpp -o crt && ./crt [log [-v]]  (exit 0: all pass)
#include "ac1_crowd_rule.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace ac1;

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

constexpr uint32_t kOwn = 120;          // the game's limit
constexpr float kGoal = 1000.0f / 30;
constexpr float kMsPerPerson = 0.155f;  // console, standing in Damascus: (36.1 - 28.5 ms) / (103 - 54 people)

uint32_t Limit(float percent) {  // as ac1_crowd.cpp writes it
  const uint32_t whole = uint32_t(percent + 0.5f);
  return whole == 100 ? kOwn : std::max(1u, (kOwn * whole + 50) / 100);
}

// The game's crowd: 'wanted' is what the place would have without a limit.
struct People {
  float now;
  uint32_t limit = kOwn;
  void Window(float wanted, uint32_t new_limit) {
    now = std::min(now, wanted);  // a place empties whatever the limit
    if (now > float(new_limit)) {
      // Out of sight only: a fifth at once after a step down, the others slowly (console, standing: 103 -> 81 people in 5 s,
      // 61 after 39 s).
      now = std::max(float(new_limit), now * (new_limit < limit ? 0.8f : 0.96f));
    } else {
      now = std::max(now, std::min({wanted, 0.9f * float(new_limit), now + 30.0f}));
    }
    limit = new_limit;
  }
};

int Way(float from, float to) { return to > from ? 1 : to < from ? -1 : 0; }

// A crowd in a place that takes 'base' ms a frame without people and would have 'wanted' of them; 5 s a window.
struct Run {
  float percent, people, slow = 0;
  int downs = 0, ups = 0, turns = 0;  // turns: a step up after a step down or the other way round
};
Run Live(int windows, float base, float wanted, float percent, float people, float noise) {
  CrowdByLimit s;
  People crowd{people};
  Run r{percent, people};
  int last = 0;
  for (int i = 0; i < windows; ++i) {
    crowd.Window(wanted, Limit(r.percent));
    r.people = crowd.now;
    r.slow = base + kMsPerPerson * r.people + noise * float(i * 7919 % 13 - 6) / 6.0f;
    const float next = CrowdStep(s, r.percent, {r.slow, kGoal, 5.0f, uint32_t(r.people + 0.5f), kOwn, 25, 100});
    Check(next >= 25.0f && next <= 100.0f, "within the range");
    const int way = Way(r.percent, next);
    r.downs += way < 0;
    r.ups += way > 0;
    r.turns += way && last && way != last;
    last = way ? way : last;
    r.percent = next;
  }
  return r;
}

void Rule() {
  CrowdWindow w{40.0f, kGoal, 5.0f, 101, kOwn, 25, 100};
  {  // the step that did nothing on the console: 95 -> 85 % put the limit at 102 with 101 people there
    CrowdByLimit s;
    const float next = CrowdStep(s, 95.0f, w);
    Check(next < 95.0f && Limit(next) < w.members && float(Limit(next)) > 0.88f * float(w.members),
          "a step down puts the limit below the people who are there, by a tenth at most");
    Check(std::fabs(CrowdTop(s, next, 100) - 100.0f * 101 / kOwn) < 0.01f, "and remembers how many they were");
    w.slow = 20.0f;
    w.members = Limit(next);
    float percent = next;
    for (int i = 0; i < 17; ++i)  // 85 s with room
      percent = CrowdStep(s, percent, w), w.members = std::max(w.members, uint32_t(0.9f * float(Limit(percent))));
    Check(percent > next && percent <= 100.0f * 101 / kOwn, "for 90 s not above that");
    for (int i = 0; i < 12; ++i)
      percent = CrowdStep(s, percent, w), w.members = std::max(w.members, uint32_t(0.9f * float(Limit(percent))));
    Check(percent == 100.0f, "afterwards it may");
  }
  {
    CrowdByLimit s;
    w.slow = 34.0f;
    w.members = 90;
    Check(CrowdStep(s, 80.0f, w) == 80.0f, "one window a little too slow: no step");
    const float next = CrowdStep(s, 80.0f, w);
    Check(next < 80.0f, "two in a row: a step down");
    w.members = Limit(next) - 1;
    Check(CrowdStep(s, next, w) == next, "5 s after it: none yet");
    Check(CrowdStep(s, next, w) < next, "10 s after it, the people down to the limit: the next");
    w.members = 80;
    Check(CrowdStep(s, 50.0f, w) == 50.0f && CrowdStep(s, 50.0f, w) == 50.0f && CrowdStep(s, 50.0f, w) == 50.0f,
          "20 people above the limit still: a lower one would do nothing");
  }
  {
    CrowdByLimit s;
    w.slow = 45.0f;
    w.members = 28;
    Check(CrowdStep(s, 80.0f, w) == 80.0f && CrowdStep(s, 80.0f, w) == 80.0f && s.held_s == 0.0f,
          "no more people than the smallest size allows: not the crowd's fault");
  }
  Run r = Live(60, 10.0f, 40.0f, 50.0f, 40.0f, 0.0f);
  Check(r.percent == 50.0f, "a place with few people: the size does not climb where nobody comes");
  r = Live(60, 5.0f, 200.0f, 50.0f, 54.0f, 0.0f);
  Check(r.percent == 100.0f && r.downs == 0, "room everywhere: the whole crowd");
  for (float base : {14.0f, 16.0f, 18.0f, 20.0f, 22.0f, 24.0f, 26.0f}) {
    r = Live(120, base, 200.0f, 100.0f, 108.0f, 1.0f);
    std::printf("  a full place, %.0f ms a frame without people, 10 minutes: %d steps down, %d up, %d turns; then %.0f %%, "
                "%.0f people, %.1f ms\n", base, r.downs, r.ups, r.turns, r.percent, r.people, r.slow);
    Check(r.turns <= 10, "no more than a turn a minute");
    Check(r.slow < kGoal + 0.5f, "the goal is reached");
  }
}

// ---- the log ----

struct Window {
  double at = 0;
  float from = 0, to = 0, slow = 0, goal = 0;
  uint32_t people = 0, target = 0;
};
struct Mark {
  double at;
  std::string text;
};

std::vector<double> Numbers(const std::string& line, size_t at, size_t end = std::string::npos) {
  std::vector<double> out;
  for (end = std::min(end, line.size()); at < end; ++at)
    if (std::isdigit(uint8_t(line[at]))) {
      char* after = nullptr;
      out.push_back(std::strtod(line.c_str() + at, &after));
      at = size_t(after - line.c_str());
    }
  return out;
}
double Clock(const std::string& line) {  // [2026-12-26 02:38:04.472]
  const std::vector<double> n = Numbers(line, 0, 25);
  return n.size() == 6 ? n[3] * 3600 + n[4] * 60 + n[5] : 0;
}

struct Sum {
  int n = 0, late = 0, downs = 0, ups = 0;
  double people = 0, slow = 0, over = 0;
  float percent = 0;
  void Add(float people_now, float slow_now, float goal, float from, float to) {
    ++n;
    late += slow_now > goal - 1.0f;
    over += std::max(0.0f, slow_now - (goal - 1.0f));
    downs += Way(from, to) < 0;
    ups += Way(from, to) > 0;
    people += people_now;
    slow += slow_now;
    percent = to;
  }
};

void Replay(const char* path, bool all) {
  static const std::string kStep = "[ac1] crowd by the frame rate: ", kMark = "[ac1] schedule, ";
  std::ifstream in(path);
  std::vector<Window> log;
  std::vector<Mark> marks;
  double town = 0;
  for (std::string line; std::getline(in, line);) {
    if (size_t at = line.find(kStep); at != std::string::npos) {
      const std::vector<double> n = Numbers(line, at + kStep.size());  // from, to, 19, 20, slow, goal, people, target
      if (n.size() == 8 && line.find(" people of ", at) != std::string::npos)
        log.push_back({Clock(line), float(n[0]), float(n[1]), float(n[4]), float(n[5]), uint32_t(n[6]), uint32_t(n[7])});
    } else if (line.find("[ac1] schedule: a town") != std::string::npos) {
      town = Clock(line);
    } else if (at = line.find(kMark); at != std::string::npos && line.find(" frames, ", at) != std::string::npos) {
      at += kMark.size();
      marks.push_back({Clock(line), line.substr(at, line.find(':', at) - at)});
    }
  }
  if (log.empty()) {
    Check(false, "the log has windows of the rule of 2026-12-25");
    return;
  }
  marks.push_back({log.back().at + 1, "to the end"});

  {
    CrowdByTargets s;
    float percent = 50, off = 0;
    for (const Window& w : log) {
      percent = CrowdStep(s, percent, w.slow, w.goal, w.people, w.target, 25, 100);
      off = std::max(off, std::fabs(percent - w.to));
    }
    std::printf("%zu windows; the rule of 2026-12-25 on them: %.1f %% off the log's size at most (its numbers are rounded)\n",
                log.size(), off);
    Check(off < 2.5f, "the rule of 2026-12-25 gives the log's steps");
  }

  CrowdByLimit s;
  float percent = 50;
  People crowd{float(log[0].people), Limit(percent)};
  std::vector<Sum> was(marks.size() + 1), is(marks.size() + 1);  // the last: all
  size_t part = 0;
  int turns = 0, last = 0;
  double last_down = 0, soonest_up = 1e9, soonest_down = 1e9;
  for (size_t i = 0; i < log.size(); ++i) {
    const Window& w = log[i];
    while (w.at > marks[part].at)
      ++part;
    if (i) {
      // Without a limit the place would have the log's number, or more where the log's limit held it down.
      const uint32_t limit_was = Limit(w.from), limit_is = Limit(percent);
      float wanted = float(w.people);
      if (limit_is > limit_was && wanted >= 0.9f * float(limit_was) - 2.0f)
        wanted *= float(limit_is) / float(limit_was);
      crowd.Window(wanted, limit_is);
    }
    const float slow = std::max(1.0f, w.slow + kMsPerPerson * (crowd.now - float(w.people)));
    const float next = CrowdStep(s, percent, {slow, w.goal, i ? float(w.at - log[i - 1].at) : 5.0f, uint32_t(crowd.now + 0.5f),
                                              kOwn, 25, 100});
    if (all)
      std::printf("%4.0f s  log %3.0f -> %3.0f %%, %4.1f ms, %3u people | %5.1f -> %5.1f %%, %4.1f ms, %3.0f people, limit %3u, "
                  "at most %3.0f %%\n", w.at - town, w.from, w.to, w.slow, w.people, percent, next, slow, crowd.now,
                  crowd.limit, CrowdTop(s, next, 100));
    const int way = Way(percent, next);
    turns += way && last && way != last;
    if (way > 0 && last < 0)
      soonest_up = std::min(soonest_up, w.at - last_down);
    if (way < 0) {
      if (last_down > 0)
        soonest_down = std::min(soonest_down, w.at - last_down);
      last_down = w.at;
    }
    last = way ? way : last;
    for (const size_t p : {part, marks.size()}) {
      was[p].Add(float(w.people), w.slow, w.goal, w.from, w.to);
      is[p].Add(crowd.now, slow, w.goal, percent, next);
    }
    percent = next;
  }
  std::printf("mean people, mean of the windows' 95th percentiles, windows above the goal less 1 ms, by how much in sum, steps "
              "down and up, the size at the end\n%-13s %3s | %-49s | the rule by the limit (model)\n", "town seconds", "win",
              "the log");
  for (size_t p = 0; p <= marks.size(); ++p) {
    if (!was[p].n)
      continue;
    std::printf("%-13s %3d", p < marks.size() ? marks[p].text.c_str() : "all", was[p].n);
    for (const Sum& x : {was[p], is[p]})
      std::printf(" | %5.1f, %4.1f ms, %2d late %5.1f ms, %2d- %2d+, %3.0f %%", x.people / x.n, x.slow / x.n, x.late, x.over,
                  x.downs, x.ups, x.percent);
    std::printf("\n");
  }
  std::printf("the rule by the limit: %d turns; the soonest step up %.0f s after one down, the soonest second one down %.0f s\n",
              turns, soonest_up, soonest_down);
}

}  // namespace

int main(int argc, char** argv) {
  Rule();
  if (argc > 1)
    Replay(argv[1], argc > 2 && !std::strcmp(argv[2], "-v"));
  std::printf("ac1_crowd_rule_test: %s\n", failures ? "FAILED" : "OK");
  return failures ? 1 : 0;
}
