// graw2 - the campaign's pause menu, drawn by the port (SDK rex/ui/overlay/pause_menu.h) in place of the game's
// (switch graw2_pause_menu; owner 2026-12-21, contract: _shared/PAUSE-MENU.md, the game's side: NOTES 44).
//
// The game still pauses, resumes, fills its rows and does what a pick does; graw2_ai_pause.cpp and graw2_pause.cpp hide
// its page and hand it the picks. Here, on the game's thread once a frame:
// - the pause list is up (graw2_pause_list_tick counts) -> our menu opens, with the rows the game offers now;
// - a row is chosen -> its pick (graw2_pause_pick). Where the game would ask first (restart, last save, quit), our menu
//   has asked already: graw2_pause_yes makes the game's own question answer Yes unseen;
// - Options and Headquarters are the game's own pages: our menu stays until the page is drawn and is back as soon as the
//   game draws its list again, so the bare game doesn't flash in between;
// - while ours is up nothing of the game's menus is drawn (PauseMenuCovers), nor the objective's square.
// The rows' names and questions are the game's own texts, so they are in its language.

#include "graw2_pause_menu.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/overlay/pause_menu.h>

#include "generated/default/graw2_campaign_init.h"

#include "../../src/graw2_pc_rows.h"

REXCVAR_DEFINE_INT32(graw2_pause_menu_up, 0, "GRAW2/Debug", "Internal: 1 while the port's pause menu is open");
// For test scripts (`require`):
REXCVAR_DEFINE_INT32(graw2_pause_handed, 0, "GRAW2/Debug", "Internal: how often a page of the game's took over from our menu");
REXCVAR_DEFINE_INT32(graw2_pause_back, 0, "GRAW2/Debug", "Internal: how often our menu came back when the game drew its list again");
// Off until a run has shown it working (NOTES 61).
REXCVAR_DEFINE_BOOL(graw2_pause_menu, false, "GRAW 2",
                    "Campaign: the port's pause menu, with PC Settings and Quit to Desktop. Off: the console's");
// Seen: the crosshair goes, the weapon stays (NOTES 69).
REXCVAR_DEFINE_BOOL(graw2_pause_hide_marks, true, "GRAW 2",
                    "Hide the crosshair and whatever else the game draws over the world as objects behind the port's "
                    "pause menu. Off: they stay, as behind the console's");
REXCVAR_DECLARE(bool, graw2_pause_own);
REXCVAR_DECLARE(bool, graw2_pause_yes);
REXCVAR_DECLARE(uint32_t, graw2_pause_page);
REXCVAR_DECLARE(uint32_t, graw2_pause_list_tick);
REXCVAR_DECLARE(std::string, graw2_pause_rows_on);
REXCVAR_DECLARE(int32_t, graw2_play_tick);

namespace graw2 {

void NotePauseRows(PPCContext& ctx, uint8_t* base);                         // graw2_pause.cpp
uint32_t CallGuest2(PPCContext& ctx, uint8_t* base, PPCFunc* fn, uint32_t a, uint32_t b);  // graw2_menu_point.cpp

namespace {

using rex::ui::PauseMenuRow;
using Clock = std::chrono::steady_clock;
using Place = PauseMenuRow::Place;

// Guards the pointer, not the menu (it has locks of its own). Recursive: a row's action runs under it.
std::recursive_mutex g_mutex;
std::unique_ptr<rex::ui::PauseMenu> g_menu;
std::atomic<bool> g_have_menu{false};
std::atomic<bool> g_covers{false};

// The port's own words; everything else is the game's text.
struct Words {
  const char *select, *back, *resume, *change, *page, *defaults, *cancel, *clear;
  const char *play_help, *savepoint_help, *restart_help, *skip_help, *hq_help, *options_help, *quit_help;
  const char *settings, *settings_help, *desktop, *desktop_help, *desktop_ask;
};

const Words& Text() {
  static const Words english = {
      "Select", "Back", "Resume", "Change", "Page", "Defaults", "Cancel", "Clear",
      "Back to the mission.", "Go back to the last save of this mission.", "Start this mission from the beginning.",
      "Go on without the rest of the training.", "Go to the Ghosts' headquarters.",
      "Brightness, sound, subtitles and controller setup.", "Leave this mission for the single player menu.",
      "PC Settings", "Picture, sound, controls and keys.", "Quit to Desktop", "Close the game.",
      "You will lose your progress since the last save. Quit to desktop?"};
  static const Words french = {
      "Choisir", "Retour", "Reprendre", "Modifier", "Page", "Par défaut", "Annuler", "Effacer",
      "Retour à la mission.", "Revenir à la dernière sauvegarde de cette mission.",
      "Reprendre cette mission depuis le début.", "Continuer sans le reste de l'entraînement.",
      "Aller au quartier général des Ghosts.", "Luminosité, son, sous-titres et manette.",
      "Quitter cette mission pour le menu solo.", "Paramètres PC", "Image, son, commandes et touches.",
      "Quitter vers le bureau", "Fermer le jeu.",
      "Vous perdrez votre progression depuis la dernière sauvegarde. Quitter vers le bureau ?"};
  static const Words german = {
      "Auswählen", "Zurück", "Weiter", "Ändern", "Seite", "Standard", "Abbrechen", "Löschen",
      "Zurück zur Mission.", "Zum letzten Spielstand dieser Mission zurückkehren.",
      "Diese Mission von vorn beginnen.", "Ohne den Rest des Trainings weiterspielen.",
      "Zum Hauptquartier der Ghosts gehen.", "Helligkeit, Ton, Untertitel und Controller.",
      "Diese Mission verlassen und zum Einzelspielermenü gehen.", "PC-Einstellungen",
      "Bild, Ton, Steuerung und Tasten.", "Zum Desktop beenden", "Das Spiel schließen.",
      "Der Fortschritt seit dem letzten Speichern geht verloren. Zum Desktop beenden?"};
  static const Words spanish = {
      "Elegir", "Atrás", "Seguir", "Cambiar", "Página", "Por defecto", "Cancelar", "Borrar",
      "Volver a la misión.", "Volver al último guardado de esta misión.", "Empezar esta misión desde el principio.",
      "Seguir sin el resto de la instrucción.", "Ir al cuartel general de los Ghosts.",
      "Brillo, sonido, subtítulos y mando.", "Dejar esta misión e ir al menú de un jugador.", "Ajustes de PC",
      "Imagen, sonido, controles y teclas.", "Salir al escritorio", "Cerrar el juego.",
      "Perderás el progreso desde el último guardado. ¿Salir al escritorio?"};
  static const Words italian = {
      "Scegli", "Indietro", "Riprendi", "Cambia", "Pagina", "Predefiniti", "Annulla", "Cancella",
      "Torna alla missione.", "Torna all'ultimo salvataggio di questa missione.",
      "Ricomincia questa missione dall'inizio.", "Continua senza il resto dell'addestramento.",
      "Vai al quartier generale dei Ghost.", "Luminosità, audio, sottotitoli e controller.",
      "Lascia questa missione e vai al menu giocatore singolo.", "Impostazioni PC",
      "Immagine, audio, comandi e tasti.", "Esci al desktop", "Chiudi il gioco.",
      "Perderai i progressi dall'ultimo salvataggio. Uscire al desktop?"};
  switch (rex::cvar::Query<uint32_t>("user_language")) {
    case 3: return german;
    case 4: return french;
    case 5: return spanish;
    case 6: return italian;
    default: return english;
  }
}

// A text of the game's language file by its number (sub_82336448: the text itself, UTF-16LE), on one line.
std::string GameText(PPCContext& ctx, uint8_t* base, uint32_t id, const char* fallback) {
  const uint32_t table = REX_LOAD_U32(0x828674D0);
  const uint32_t text = table ? CallGuest2(ctx, base, sub_82336448, table, id) : 0;
  std::string out;
  bool space = false;
  for (uint32_t i = 0; text && i < 512; ++i) {
    const uint32_t c = base[text + i * 2] | uint32_t(base[text + i * 2 + 1]) << 8;
    if (!c) break;
    if (c <= 0x20 || c == 0xA0) {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    if (c < 0x80) {
      out += char(c);
    } else if (c < 0x800) {
      out += char(0xC0 | c >> 6), out += char(0x80 | (c & 0x3F));
    } else {
      out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 0x3F)), out += char(0x80 | (c & 0x3F));
    }
  }
  return out.empty() ? fallback : out;
}

// The game's thread only.
struct State {
  uint32_t tick = 0;       // the pause list's last count
  int stalled = 1000;      // frames since it last moved
  int32_t play = 0;        // the play camera's last count
  int playing = 0;         // how often it moved in this pause since the list was last up
  uint32_t page = 0;       // the pause list's page a frame ago
  bool set_own = false;    // graw2_pause_own is on because of us
  bool open = false;       // our menu is up for this pause
  std::string rows;        // the rows it shows
  std::string back_to;     // the row whose page the game shows: has the focus when the list is back
  bool chosen = false;     // a row was: wait until the game has left the list
  Clock::time_point since; // since when
  int uncover = 0;         // frames the game's pages stay hidden after its answered question
  bool handing = false;    // a row with a page of the game's was chosen: ours stays up until that page is on the screen
  int page_frames = 0;     // frames since that page came
  bool returning = false;  // ours was opened again behind the game's pages: they show until it is painted
  uint32_t draws = 0;      // g_list_draws a frame ago
  int undrawn = 0;         // frames since the game last wanted to draw its list
} g;

// The rows that open a page of the game's.
bool HasPage(std::string_view id) { return id == "options" || id == "hq"; }

// What the game's drawing thread sees (NotePageDraw).
enum class Watch { kOff, kList, kPage };
std::atomic<Watch> g_watch{Watch::kOff};
std::atomic<uint32_t> g_frame{0};      // PauseMenuFrame's count, and that of the last pick
std::atomic<uint32_t> g_picked_at{0};
std::atomic<uint32_t> g_pauses{0};
std::atomic<bool> g_page_came{false};
std::atomic<bool> g_game_shows{false};  // the game's own pages are drawn: from that page on until ours is back
std::atomic<uint32_t> g_list_draws{0};

void Pick(const char* id, bool yes) {
  REXLOG_INFO("graw2 pause menu: {}{}", id, yes ? " (yes)" : "");
  REXCVAR_SET(graw2_pause_yes, yes);
  rex::cvar::SetFlagByName("graw2_pause_pick", id);
  g.back_to = id;
  g.chosen = true;
  g.since = Clock::now();
  g.handing = HasPage(id);
  if (g.handing) {
    g_picked_at = g_frame.load();
    g_page_came = false;
    g_watch = Watch::kPage;
  }
}

std::vector<PauseMenuRow> Rows(PPCContext& ctx, uint8_t* base, const std::string& on) {
  struct GameRow {
    const char* id;
    Place place;
    uint32_t label;
    const char* fallback;
    const char* help;
    uint32_t question;  // the game would ask this next
  };
  const Words& t = Text();
  const GameRow game[] = {
      {"play", Place::kResume, 3010, "Play game", t.play_help, 0},
      {"savepoint", Place::kGame, 3013, "Load last save", t.savepoint_help, 3205},
      {"restart", Place::kGame, 3014, "Restart mission", t.restart_help, 3204},
      {"skip", Place::kGame, 3018, "Skip the training", t.skip_help, 0},
      {"hq", Place::kGame, 2304, "Ghosts' Headquarters", t.hq_help, 0},
      {"options", Place::kGame, 3017, "Options", t.options_help, 0},
      {"quit", Place::kLeave, 3016, "Quit game", t.quit_help, 3203},
  };
  std::vector<PauseMenuRow> rows;
  const std::string offered = " " + on + " ";
  for (const GameRow& from : game) {
    if (offered.find(" " + std::string(from.id) + " ") == std::string::npos) continue;
    PauseMenuRow& row = rows.emplace_back();
    row.id = from.id;
    row.place = from.place;
    row.label = GameText(ctx, base, from.label, from.fallback);
    row.help = from.help;
    if (from.question) row.confirm = GameText(ctx, base, from.question, from.fallback);
    row.stay_open = HasPage(from.id);
    row.action = [id = from.id, yes = from.question != 0] { Pick(id, yes); };
  }
  PauseMenuRow& settings = rows.emplace_back();
  settings.id = "settings";
  settings.place = Place::kSettings;
  settings.label = t.settings;
  settings.help = t.settings_help;
  PauseMenuRow& desktop = rows.emplace_back();
  desktop.id = "desktop";
  desktop.place = Place::kQuit;
  desktop.label = t.desktop;
  desktop.help = t.desktop_help;
  desktop.confirm = t.desktop_ask;
  desktop.stay_open = true;
  desktop.action = [] {
    REXLOG_INFO("graw2 pause menu: quit to desktop");
    rex::cvar::SetFlagByName("graw2_exit_now", "true");  // graw2_campaign_app.h closes the window
  };
  return rows;
}

// A key change keeps the action's other keys (Enter beside E, say), as the pages the game draws do.
class PcSettings : public rex::ui::PauseMenuSettings {
 public:
  explicit PcSettings(std::unique_ptr<rex::ui::PauseMenuSettings> from) : from_(std::move(from)) {}
  std::vector<Row> Rows() override { return from_->Rows(); }
  void Hold(bool hold) override { from_->Hold(hold); }
  void Choose(std::string_view key, int index) override { from_->Choose(key, index); }
  void ChooseKey(std::string_view key, std::string_view bind) override {
    std::string keys(bind), k;
    std::stringstream old(rex::cvar::GetFlagByName(std::string(key)));
    std::getline(old, k, ',');  // the first key is the one that changes
    while (std::getline(old, k, ',')) {
      if (!k.empty() && k != bind) keys += (keys.empty() ? "" : ",") + k;
    }
    from_->ChooseKey(key, keys);
  }
  bool HasPendingChanges() override { return from_->HasPendingChanges(); }
  void Apply() override { from_->Apply(); }
  void Revert() override { from_->Revert(); }
  bool HasDefaults() override { return from_->HasDefaults(); }
  void RestoreDefaults() override { from_->RestoreDefaults(); }

 private:
  std::unique_ptr<rex::ui::PauseMenuSettings> from_;
};

}  // namespace

void SetPauseMenu(std::unique_ptr<rex::ui::PauseMenu> menu) {
  std::lock_guard lock(g_mutex);
  g_menu = std::move(menu);
  g_have_menu = g_menu != nullptr;
}

std::unique_ptr<rex::ui::PauseMenu> TakePauseMenu() {
  std::lock_guard lock(g_mutex);
  g_have_menu = false;
  g_covers = false;
  g_watch = Watch::kOff;
  g_game_shows = false;
  REXCVAR_SET(graw2_pause_own, false);
  return std::move(g_menu);
}

rex::ui::PauseMenuTexts PauseMenuWords() {
  const Words& t = Text();
  struct YesNo { const char *title, *yes, *no; };
  const uint32_t language = rex::cvar::Query<uint32_t>("user_language");
  const YesNo w = language == 3   ? YesNo{"Pause-Menü", "Ja", "Nein"}
                  : language == 4 ? YesNo{"Menu pause", "Oui", "Non"}
                  : language == 5 ? YesNo{"Menú de pausa", "Sí", "No"}
                  : language == 6 ? YesNo{"Menu di pausa", "Sì", "No"}
                                  : YesNo{"Pause menu", "Yes", "No"};
  rex::ui::PauseMenuTexts texts;
  texts.title = w.title;
  texts.yes = w.yes;
  texts.no = w.no;
  texts.select = t.select;
  texts.back = t.back;
  texts.resume = t.resume;
  texts.change = t.change;
  texts.page = t.page;
  texts.defaults = t.defaults;
  texts.cancel = t.cancel;
  texts.clear = t.clear;
  return texts;
}

std::unique_ptr<rex::ui::PauseMenuSettings> PauseMenuPcSettings(rex::ui::SettingsModel* model) {
  rex::ui::PauseMenuExtras extras;
  for (const pc::CvarRow& from : pc::CvarRows()) {
    auto& row = extras.rows.emplace_back();
    row.cvar = from.cvar;
    row.page = from.page;
    row.label = from.label;
    row.help = from.help;
    for (const auto& [shown, value] : from.choices) {
      row.choices.push_back(shown);
      row.values.push_back(value);
    }
  }
  for (const pc::KeyRow& key : pc::kKeyRows) extras.keys.push_back({key.label, key.cvar});
  extras.keys_page = "Keys";
  extras.settings_path = pc::SettingsPath();
  extras.defaults_path = rex::filesystem::GetExecutableFolder() / "graw2_campaign.toml";
  return std::make_unique<PcSettings>(rex::ui::MakePauseMenuSettings(model, std::move(extras)));
}

// Whether nothing of the game's menus is to be drawn now (its drawing thread asks).
bool PauseMenuCovers() { return g_covers.load(std::memory_order_relaxed); }
// From a page of the game's that one of our rows opened until our menu is back: the game draws all of its own.
bool GamePagesShow() { return g_game_shows.load(std::memory_order_relaxed); }

// The game is about to draw a page of its menus, or its pause list (graw2_pause.cpp; its drawing thread). After a pick the page
// that wasn't drawn while the list was up is the one the row opens.
void NotePageDraw(uint32_t page, bool list) {
  if (list) {
    ++g_list_draws;
    return;
  }
  const Watch watch = g_watch.load();
  if (watch == Watch::kOff) return;
  static std::vector<std::pair<uint32_t, uint32_t>> seen;  // in this pause while the list was up, and the last frame
  static uint32_t pause = 0;
  if (pause != g_pauses) pause = g_pauses, seen.clear();
  const auto it = std::find_if(seen.begin(), seen.end(), [&](const auto& s) { return s.first == page; });
  if (watch == Watch::kList) {
    if (it != seen.end()) {
      it->second = g_frame;
    } else if (seen.size() < 64) {
      seen.emplace_back(page, g_frame);
      REXLOG_INFO("graw2 pause menu: page {:08X} is drawn beside the list", page);
    }
  } else if (it == seen.end() || it->second + 10 < g_picked_at) {  // a page of the last time doesn't count
    g_game_shows = true;
    g_page_came = true;
  }
}

// Once a frame on the game's thread, paused or not (graw2_menu_point.cpp).
void PauseMenuFrame(PPCContext& ctx, uint8_t* base) {
  const uint32_t page = REXCVAR_GET(graw2_pause_page);
  if (page) NotePauseRows(ctx, base);
  if (!g_have_menu.load(std::memory_order_relaxed)) return;
  std::lock_guard lock(g_mutex);
  if (!g_menu) return;
  // The switch counts from one pause to the next.
  if (!page && !g.open && REXCVAR_GET(graw2_pause_menu) != g.set_own) {
    g.set_own = REXCVAR_GET(graw2_pause_menu);
    REXCVAR_SET(graw2_pause_own, g.set_own);
    if (g.set_own) g_menu->Prepare();  // the game's font, read ahead
  }
  if (!g.set_own) return;

  const uint32_t tick = REXCVAR_GET(graw2_pause_list_tick);
  g.stalled = tick != g.tick ? 0 : g.stalled + 1;
  g.tick = tick;
  // After Quit and Restart the game doesn't say that the pause is over: play that goes on does.
  if (const int32_t play = REXCVAR_GET(graw2_play_tick); play != g.play) g.play = play, ++g.playing;
  ++g_frame;
  if (page && !g.page) ++g_pauses;
  // Counted from the pause's start: the page is there a frame before the list first ticks, after minutes of play.
  if (!page) g.back_to.clear(), g.returning = false, g_game_shows = false;
  if (!g.stalled || page != g.page) g.playing = 0;
  g.page = page;
  if (page && g.playing > 30) {
    REXLOG_INFO("graw2 pause menu: play goes on, the pause is over");
    REXCVAR_SET(graw2_pause_page, 0);
  }
  // Asked before the actions run: a menu that closes in between has an action waiting, not a pause without a menu.
  const bool was_open = g_menu->IsOpen();
  g_menu->RunActions();
  if (g.chosen && (g.stalled > 5 || Clock::now() - g.since > std::chrono::seconds(2))) g.chosen = false;
  const std::string on = REXCVAR_GET(graw2_pause_rows_on);
  if (g.handing) {
    // That page needs a moment from the game's draw to the screen: ours fades out over it then. Without one ours must not stay,
    // it takes no more input; and whatever the game shows then is to be seen.
    g.page_frames = g_page_came ? g.page_frames + 1 : 0;
    const bool late = Clock::now() - g.since > std::chrono::seconds(1);
    if (g.page_frames > 3 || !page || late) {
      if (g_page_came) {
        REXLOG_INFO("graw2 pause menu: the game's page is there");
        REXCVAR_SET(graw2_pause_handed, REXCVAR_GET(graw2_pause_handed) + 1);
      } else if (page) {
        REXLOG_ERROR("graw2 pause menu: no page of the game's came");
      }
      g.handing = false;
      g_game_shows = page != 0;
      g_menu->Close();
    }
  }
  const bool listed = page && g.stalled == 0 && !g.chosen && !g.handing && !on.empty();

  // Back from that page: the game draws its list a frame before it ticks. Ours is there with the rows it had.
  const uint32_t draws = g_list_draws;
  const bool drawn_again = draws != g.draws && g.undrawn >= 5;
  g.undrawn = draws != g.draws ? 0 : g.undrawn + 1;
  g.draws = draws;
  if (drawn_again && page && !g.chosen && !g.back_to.empty() && !g.rows.empty() && !g_menu->HidesGameMenu()) {
    REXLOG_INFO("graw2 pause menu: back with {}", g.rows);
    REXCVAR_SET(graw2_pause_back, REXCVAR_GET(graw2_pause_back) + 1);
    g_menu->Open(Rows(ctx, base, g.rows), g.back_to);
    g.returning = true;
    g.open = true;
    g.stalled = 0;
  }
  if (listed && (was_open ? on != g.rows && g_menu->IsOpen() : !g_menu->IsOpen())) {
    REXLOG_INFO("graw2 pause menu: {} with {}", g_menu->IsOpen() ? "new rows" : "open", on);
    g_menu->Open(Rows(ctx, base, on), g.back_to);
    g.returning = true;
    g.open = true;
    g.rows = on;
  }
  if (g.open && !g.chosen && !g.handing && g.stalled > 20 && g_menu->IsOpen()) {
    // The game left its list by itself (a message of the system's, a relaunch).
    REXLOG_INFO("graw2 pause menu: the game left the pause list, closed");
    g_menu->Close();
  }
  if (g.open && !g_menu->IsOpen()) g.open = false;

  // A question of the game's that is being answered stays hidden, and the frames that may still show it.
  if (REXCVAR_GET(graw2_pause_yes)) {
    g.uncover = 3;
    if (Clock::now() - g.since > std::chrono::seconds(2)) {
      REXLOG_WARN("graw2 pause menu: no question came to answer");
      REXCVAR_SET(graw2_pause_yes, false);
    }
  } else if (g.uncover) {
    --g.uncover;
  }
  if (const int32_t up = g_menu->IsOpen() ? 1 : 0; up != REXCVAR_GET(graw2_pause_menu_up)) {
    REXCVAR_SET(graw2_pause_menu_up, up);
  }
  if (g.returning && (g_menu->IsPainted() || !g_menu->IsOpen())) g.returning = false, g_game_shows = false;
  if (!g.handing) g_watch = g_menu->IsOpen() && !g_game_shows && g.stalled == 0 ? Watch::kList : Watch::kOff;
  g_covers.store(g_menu->HidesGameMenu() || g.uncover > 0, std::memory_order_relaxed);
}

}  // namespace graw2

// The view's objects drawn over the finished world (list at + 752, count at + 758), the crosshair among them. Without a count
// it also leaves out the 2D shapes after them.
REX_HOOK_RAW(sub_8235FC78) {
  const uint32_t view = ctx.r3.u32;
  const bool hide = view && graw2::PauseMenuCovers() && REXCVAR_GET(graw2_pause_hide_marks);
  const uint16_t count = view ? REX_LOAD_U16(view + 758) : 0;
  static uint32_t logged = 0;  // a frame draws several views, the others without objects
  if (count && graw2::PauseMenuCovers() && logged != count) {
    logged = count;
    REXLOG_INFO("graw2 pause menu: {} objects over the world{}", count, hide ? ", hidden" : "");
  }
  if (hide) REX_STORE_U16(view + 758, 0);
  __imp__sub_8235FC78(ctx, base);
  if (hide) REX_STORE_U16(view + 758, count);
}
