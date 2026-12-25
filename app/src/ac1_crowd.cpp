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
#include <atomic>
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

std::atomic<bool> g_crowded{false};  // a herder has had 12 people: a town, not the few of a small scene

REX_FUNC(Ac1CrowdDensity) {
  const uint32_t region = Load(base, ctx.r4.u32 + 0x54);
  const uint32_t herder = Load(base, ctx.r3.u32 + 0x24);
  sub_82521EB8(ctx, base);
  if (!g_crowded.load(std::memory_order_relaxed) && Load(base, herder + 0x1C) >> 18 >= 12)
    g_crowded.store(true, std::memory_order_relaxed);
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

// The second row, under the crowd's: ac1_far_shadows_every (ac1_shadows.cpp).
struct ShadowText {
  const char* label;
  const char* help;
  const char* every;
  const char* second;
  const char* third;
};
const ShadowText kShadowText[blur::kMenuLanguages] = {
    {"Distant shadows",
     "How often the shadows more than 24 m away are drawn again. Less often: a higher frame rate in the towns; far "
     "away, the shadows of people walking are a frame or two behind. Takes effect at once.",
     "Every frame", "Every 2nd frame", "Every 3rd frame"},
    {"Ombres lointaines",
     "À quelle fréquence les ombres à plus de 24 m sont redessinées. Moins souvent : plus d'images par seconde dans "
     "les villes ; au loin, l'ombre des passants a une ou deux images de retard. Effet immédiat.",
     "Chaque image", "Une image sur deux", "Une image sur trois"},
    {"Ferne Schatten",
     "Wie oft Schatten in mehr als 24 m Entfernung neu gezeichnet werden. Seltener: eine höhere Bildrate in den "
     "Städten; in der Ferne liegen die Schatten gehender Menschen ein oder zwei Bilder zurück. Wirkt sofort.",
     "Jedes Bild", "Jedes zweite Bild", "Jedes dritte Bild"},
    {"Ombre lontane",
     "Quanto spesso vengono ridisegnate le ombre oltre i 24 m. Meno spesso: più fotogrammi al secondo nelle città; in "
     "lontananza le ombre di chi cammina sono in ritardo di uno o due fotogrammi. Ha effetto subito.",
     "Ogni fotogramma", "Un fotogramma su due", "Un fotogramma su tre"},
    {"Sombras lejanas",
     "Con qué frecuencia se vuelven a dibujar las sombras a más de 24 m. Menos a menudo: más fotogramas por segundo en "
     "las ciudades; a lo lejos, la sombra de quien camina va uno o dos fotogramas por detrás. Tiene efecto de "
     "inmediato.",
     "Cada fotograma", "Uno de cada dos", "Uno de cada tres"},
    {"Dalekie cienie",
     "Jak często rysowane są na nowo cienie dalsze niż 24 m. Rzadziej: więcej klatek na sekundę w miastach; w oddali "
     "cienie idących osób są opóźnione o jedną lub dwie klatki. Działa od razu.",
     "Co klatkę", "Co drugą klatkę", "Co trzecią klatkę"},
    {"Дальние тени",
     "Как часто заново рисуются тени дальше 24 м. Реже — выше частота кадров в городах; вдали тени идущих людей "
     "отстают на один-два кадра. Действует сразу.",
     "Каждый кадр", "Через кадр", "Раз в три кадра"},
    {"Sombras distantes",
     "Com que frequência são redesenhadas as sombras a mais de 24 m. Menos vezes: mais fotogramas por segundo nas "
     "cidades; ao longe, a sombra de quem caminha está um ou dois fotogramas atrasada. Tem efeito imediato.",
     "Cada fotograma", "Um em cada dois", "Um em cada três"},
    {"遠くの影",
     "24 mより遠くの影を描き直す頻度です。少なくすると、街でのフレームレートが上がります。遠くを歩く人の影は1～2フレーム遅れます。すぐに反映されます。",
     "毎フレーム", "2フレームごと", "3フレームごと"},
    {"먼 그림자",
     "24 m보다 먼 그림자를 다시 그리는 빈도입니다. 줄이면 도시에서 프레임 속도가 올라갑니다. 멀리서 걷는 사람의 그림자는 한두 프레임 늦습니다. 바로 적용됩니다.",
     "매 프레임", "2프레임마다", "3프레임마다"},
    {"远处阴影",
     "24 米以外的阴影多久重画一次。次数越少，城镇中的帧率越高；远处行走的人的影子会慢一到两帧。立即生效。",
     "每帧", "每两帧", "每三帧"},
    {"遠處陰影",
     "24 公尺以外的陰影多久重畫一次。次數越少，城鎮中的畫格率越高；遠處行走的人的影子會慢一到兩格。立即生效。",
     "每格", "每兩格", "每三格"},
};

void AddRows(std::vector<blur::GameMenuDialog::Setting>& settings, int language, const std::string&) {
  language = language >= 0 && language < blur::kMenuLanguages ? language : 0;
  const RowText& text = kRowText[language];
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
  place = settings.insert(place, std::move(row)) + 1;

  const ShadowText& shadow = kShadowText[language];
  blur::GameMenuDialog::Setting second;
  second.label = shadow.label;
  second.help = shadow.help;
  second.key = "ac1_far_shadows_every";
  second.choices = {{shadow.every, "1", "1"}, {shadow.second, "2", "2"}, {shadow.third, "3", "3"}};
  second.always_in_file = false;
  settings.insert(place, std::move(second));
}

}  // namespace

namespace ac1 {

void AddMenuRows() { blur::SetGameMenuRows(AddRows); }

bool Crowded() { return g_crowded.load(std::memory_order_relaxed); }

void RegisterCrowd() {
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory || !memory->SetFunction(kGetDensity, Ac1CrowdDensity)) {
    REXLOG_WARN("[ac1] ac1_crowd_size: the game's function could not be replaced, the crowd stays the game's");
    return;
  }
  REXLOG_INFO("[ac1] crowd size {} % (ac1_crowd_size)", REXCVAR_GET(ac1_crowd_size));
}

}  // namespace ac1
