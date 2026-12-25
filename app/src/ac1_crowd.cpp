// ac1-nx (2026-12-25): the crowd's size (ac1_crowd_size, percent of the game's own; the game menu's row "Crowd size"). A
// picture change, so 100 by default. Why: in Damascus each person costs about half a percent of a frame's CPU time (the PC
// version, all threads: 108 people 208 ms, 78 people 185 ms, 43 people 145 ms), and the console lacks a third there.
//
// The game's own two numbers are scaled, nothing else:
// - A region's density. The crowd herder keeps a number of people in every CrowdRegion: 0x825209A8 asks for the density
//   (vtable +0x30: 0x82521EB8, the region's DensityMultiplier, +4, times the herder's own factor, +8), multiplies it by the
//   region's size (+0x1C), stores the rounded product as the region's target (+0x24) beside the number it has (+0x20) and
//   adds one person while it has fewer. The mix of kinds stays.
// - The limit of the whole crowd, 120: the AI settings' +0x28 (0x82CB7E1C points to them). People above it are not added
//   (0x825230B0; passers-by stop at 90 % of it) and are taken away again only while out of sight and not part of a group
//   (0x82395FF8). What the game itself exempts from the limit (its "forced" adds) stays exempt.
// So a change in the menu acts while the game runs, by the game's own rules. 0x82521EB8 is reached by its vtable alone
// (0x820B830C), so its entry in the function table is enough: no code generation. It runs a few hundred times a second.
#include "game_menu.h"
#include "game_menu_text.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>

REXCVAR_DEFINE_INT32(ac1_crowd_size, 100, "Assassin's Creed",
                     "NOT exact unless 100: the people the game keeps in the streets, in percent of its own number (its "
                     "regions' densities and its limit for the whole crowd, 120 people). Fewer: less CPU and GPU work in "
                     "the towns. At once")
    .range(10, 100);
REXCVAR_DEFINE_BOOL(ac1_crowd_log, false, "Assassin's Creed",
                    "Diagnostic: every 10 s the crowd's regions, people, targets and limit");

REX_EXTERN(sub_82521EB8);

namespace {

constexpr uint32_t kGetDensity = 0x82521EB8;
constexpr uint32_t kSettings = 0x82CB7E1C;  // the pointer to the game's AI settings
constexpr uint32_t kLimit = 0x28;           // in them: the whole crowd's limit
std::mutex g_mutex;

uint32_t Load(const uint8_t* base, uint32_t address) {
  return rex::memory::load_and_swap<uint32_t>(base + address);
}

// The game's limit in percent, written where the game reads it. A value that is not the one written here is the game's
// own (its data loaded again).
uint32_t ScaleLimit(uint8_t* base, uint32_t percent) {
  static uint32_t at = 0, own = 0, written = 0;
  const uint32_t settings = Load(base, kSettings);
  if (!settings)
    return 0;
  const uint32_t now = Load(base, settings + kLimit);
  if (settings != at || now != written) {
    at = settings;
    own = now;
  }
  written = percent == 100 || int32_t(own) <= 0 ? own : std::max(1u, (own * percent + 50) / 100);
  if (written != now)
    rex::memory::store_and_swap<uint32_t>(base + settings + kLimit, written);
  return written;
}

// The regions seen in the current 10 s: their people and targets of the update before (the game writes both after asking
// for the density).
void Note(uint32_t percent, uint32_t region, uint32_t now, uint32_t target, uint32_t herder, uint32_t members,
          uint32_t limit) {
  static std::map<uint32_t, std::pair<uint32_t, uint32_t>> regions;
  static std::map<uint32_t, uint32_t> herders;  // each herder's people, all regions
  static uint64_t calls = 0;
  static auto last = std::chrono::steady_clock::now();
  ++calls;
  regions[region] = {now, target};
  herders[herder] = members;
  const auto t = std::chrono::steady_clock::now();
  if (t - last < std::chrono::seconds(10))
    return;
  uint64_t wanted = 0, all = 0;
  for (const auto& [key, value] : regions)
    wanted += value.second;
  for (const auto& [key, value] : herders)
    all += value;
  REXLOG_INFO("[ac1] crowd size {} %: {} regions, target {}; {} herders with {} people, limit {}; {} updates in {:.1f} s",
              percent, regions.size(), wanted, herders.size(), all, limit, calls,
              std::chrono::duration<double>(t - last).count());
  regions.clear();
  herders.clear();
  calls = 0;
  last = t;
}

REX_FUNC(Ac1CrowdDensity) {
  const uint32_t region = Load(base, ctx.r4.u32 + 0x54);
  const uint32_t herder = Load(base, ctx.r3.u32 + 0x24);
  sub_82521EB8(ctx, base);
  const uint32_t percent = uint32_t(REXCVAR_GET(ac1_crowd_size));
  {
    std::lock_guard lock(g_mutex);
    const uint32_t limit = ScaleLimit(base, percent);
    if (REXCVAR_GET(ac1_crowd_log))
      Note(percent, region, Load(base, region + 0x20), Load(base, region + 0x24), herder, Load(base, herder + 0x1C) >> 18,
           limit);
  }
  if (percent != 100)
    ctx.f1.f64 = double(float(ctx.f1.f64) * float(percent) / 100.0f);
}

// The game menu's row, in the menu's twelve languages (game_menu_text.h's order).
struct RowText {
  const char* label;
  const char* help;
};
const RowText kRowText[blur::kMenuLanguages] = {
    {"Crowd size",
     "How many people the game keeps in the streets, compared with the original. Fewer people: a higher frame rate in the "
     "towns. Takes effect at once; passers-by disappear only while they are out of sight."},
    {"Taille de la foule",
     "Le nombre de personnes que le jeu garde dans les rues, par rapport à l'original. Moins de monde : plus d'images par "
     "seconde dans les villes. Effet immédiat ; les passants ne disparaissent que hors de vue."},
    {"Menschenmenge",
     "Wie viele Menschen das Spiel in den Straßen hält, verglichen mit dem Original. Weniger Menschen: eine höhere "
     "Bildrate in den Städten. Wirkt sofort; Passanten verschwinden nur, wenn sie nicht zu sehen sind."},
    {"Dimensione della folla",
     "Quante persone il gioco mantiene nelle strade, rispetto all'originale. Meno persone: più fotogrammi al secondo nelle "
     "città. Ha effetto subito; i passanti spariscono solo quando non sono visibili."},
    {"Tamaño de la multitud",
     "Cuántas personas mantiene el juego en las calles, en comparación con el original. Menos gente: más fotogramas por "
     "segundo en las ciudades. Tiene efecto de inmediato; los transeúntes solo desaparecen cuando no se ven."},
    {"Wielkość tłumu",
     "Ilu ludzi gra utrzymuje na ulicach w porównaniu z oryginałem. Mniej ludzi: więcej klatek na sekundę w miastach. "
     "Działa od razu; przechodnie znikają tylko wtedy, gdy ich nie widać."},
    {"Размер толпы",
     "Сколько людей игра держит на улицах по сравнению с оригиналом. Меньше людей — выше частота кадров в городах. "
     "Действует сразу; прохожие исчезают, только когда их не видно."},
    {"Tamanho da multidão",
     "Quantas pessoas o jogo mantém nas ruas, em comparação com o original. Menos pessoas: mais fotogramas por segundo nas "
     "cidades. Tem efeito imediato; os transeuntes só desaparecem quando não estão à vista."},
    {"群衆の規模",
     "街にいる人の数を、元のゲームに対する割合で設定します。人が少ないほど、街でのフレームレートが上がります。すぐに反映され、通行人は画面に映っていない時だけ消えます。"},
    {"군중 규모",
     "거리에 있는 사람의 수를 원래 게임에 대한 비율로 정합니다. 사람이 적을수록 도시에서 프레임 속도가 올라갑니다. 바로 적용되며, 행인은 보이지 않을 때만 사라집니다."},
    {"人群规模", "街道上的人数，按原版游戏的比例设定。人越少，城镇中的帧率越高。立即生效；行人只会在看不到时消失。"},
    {"人群規模", "街道上的人數，按原版遊戲的比例設定。人越少，城鎮中的畫格率越高。立即生效；行人只會在看不到時消失。"},
};

void AddRows(std::vector<blur::GameMenuDialog::Setting>& settings, int language, const std::string&) {
  const RowText& text = kRowText[language >= 0 && language < blur::kMenuLanguages ? language : 0];
  blur::GameMenuDialog::Setting row;
  row.label = text.label;
  row.help = text.help;
  row.key = "ac1_crowd_size";
  for (const char* percent : {"25", "35", "50", "75", "100"})
    row.choices.push_back({std::string(percent) + " %", percent, percent});
  row.default_choice = 4;
  row.always_in_file = false;
  // under the resolutions, the other rows that trade picture for speed
  auto place = settings.end();
  for (auto i = settings.begin(); i != settings.end(); ++i)
    if (i->key == "banjo_renut_dynamic_resolution_docked")
      place = i + 1;
  settings.insert(place, std::move(row));
}

}  // namespace

namespace ac1 {

void AddMenuRows() { blur::SetGameMenuRows(AddRows); }

void RegisterCrowd() {
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory || !memory->SetFunction(kGetDensity, Ac1CrowdDensity)) {
    REXLOG_WARN("[ac1] ac1_crowd_size: the game's function could not be replaced, the crowd stays the game's");
    return;
  }
  REXLOG_INFO("[ac1] crowd size {} % (ac1_crowd_size)", REXCVAR_GET(ac1_crowd_size));
}

}  // namespace ac1
