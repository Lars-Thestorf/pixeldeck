#include "os_apps.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "pd/context.h"
#include "pd/hal/display.h"
#include "pd/hal/net.h"
#include "pd/os/runtime.h"
#include "lang_impl.h"
#include "qrcode.h"
#include "runtime_impl.h"
#include "score_table.h"
#include "synth.h"

namespace pd::os {

namespace {
constexpr uint16_t DIM = rgb(60, 60, 60);
constexpr uint16_t TXT = rgb(200, 200, 200);
constexpr uint16_t SEL = rgb(255, 210, 0);
constexpr uint16_t BG = rgb(0, 0, 20);
constexpr uint16_t FRAME = rgb(50, 50, 110);
constexpr uint16_t SILVER = DIM;                // Platz 2: das bisherige Grau wirkt am Panel silbern
constexpr uint16_t BRONZE = rgb(180, 90, 30);   // Platz 3 [Annahme], am Gerät prüfen

ScoreTable g_scores;  // Launcher und Systemmenü, nie gleichzeitig aktiv
QrCode g_qr;          // WebPad-QR-Ansicht, ca. 1,1 KB

const char* deviceTag(hal::input::DeviceType t) {
  switch (t) {
    case hal::input::DeviceType::Builtin: return tr("CON", "KON");
    case hal::input::DeviceType::Keyboard: return tr("KEY", "TAS");
    case hal::input::DeviceType::Gamepad: return "PAD";
    case hal::input::DeviceType::WebPad: return "WEB";
  }
  return "?";
}

void center(Gfx& g, int y, const char* s, uint16_t c, Font f = Font::Small) {
  g.text((Gfx::W - g.textWidth(s, f)) / 2, y, s, c, f);
}

// Nächstes Profil für einen Slot: Gast und alle Profile, die kein anderer Slot nutzt.
uint8_t cycleProfile(Runtime& rt, int slot, int dir) {
  InputSystem& is = rt.inputSys();
  Profiles& pr = rt.profiles();
  uint8_t ids[1 + Profiles::MAX];
  int n = 0, cur = 0;
  ids[n++] = kGuest;
  for (int i = 0; i < pr.count(); ++i) {
    const uint8_t id = pr.at(i).id;
    if (is.profileInUse(id, slot)) continue;
    if (id == is.slot(slot).profileId) cur = n;
    ids[n++] = id;
  }
  return ids[(cur + dir + n) % n];
}

bool hasScores(const GameMeta& m) { return m.scoreMode != ScoreMode::None; }

// Namenskopie eines Highscores; Gast-Einträge in der eingestellten Sprache
const char* scoreName(const ScoreEntry& e) { return e.profileId == kGuest ? tr("GUEST", "GAST") : e.name; }

const char* yesNo() { return tr("A YES  B NO", "A JA  B NEIN"); }

// Töne der Oberfläche (SPEC 10) [Annahme], leise, damit sie nicht nerven
constexpr Sfx kSfxMove{Wave::Square, 1320, 1320, 18, 70, 64, 0, 6};
constexpr Sfx kSfxOk{Wave::Square, 880, 1320, 60, 110, 128, 0, 20};
constexpr Sfx kSfxBack{Wave::Square, 1100, 700, 60, 100, 128, 0, 20};
constexpr Sfx kSfxStart{Wave::Square, 523, 1568, 180, 120, 96, 5, 60};
constexpr Sfx kSfxVolume{Wave::Triangle, 880, 880, 120, 255, 128, 5, 40};
}  // namespace

void deviceLabel(const InputSystem& is, uint32_t deviceId, hal::input::DeviceType type, char* out,
                 size_t n) {
  const char* hal = is.deviceName(deviceId);
  if (type == hal::input::DeviceType::Builtin) {
    std::snprintf(out, n, "%s", tr("CONSOLE", "KONSOLE"));
  } else if (type == hal::input::DeviceType::Keyboard) {
    const char* num = std::strrchr(hal, ' ');  // HAL-Name "TASTATUR 1": Nummer übernehmen
    std::snprintf(out, n, "%s%s", tr("KEYBOARD", "TASTATUR"), num ? num : "");
  } else {
    std::snprintf(out, n, "%s", hal);
  }
}

// --- Launcher (SPEC 12.1) -------------------------------------------------------

void Launcher::enter() {
  sel_ = 0;
  slide_ = 0;
  recFor_ = -1;
  const char* last = rt_.settings().lastGame;
  for (size_t i = 0; i < gameCount(); ++i)
    if (pd::detail::streq(game(i).meta.id, last)) sel_ = int(i);
}

void Launcher::loadRecord() {
  if (recFor_ == sel_) return;
  recFor_ = sel_;
  recValid_ = false;
  const GameMeta& m = game(size_t(sel_)).meta;
  if (!hasScores(m) || !g_scores.load(m.id) || g_scores.count == 0) return;
  recValid_ = true;
  recScore_ = g_scores.e[0].score;
  std::snprintf(recName_, sizeof recName_, "%s", scoreName(g_scores.e[0]));
}

void Launcher::tick(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  g.clear();

  if (in.pressed(Button::Start)) {
    rt_.requestMenu(true);
    ctx.audio.play(kSfxOk);
  }

  // Statuszeile: WebPad, Akku, belegte Slots als farbige Punkte
  if (recFor_ >= 0 && recLang_ != g_lang) recFor_ = -1;  // Gastname nach Sprachwechsel
  recLang_ = g_lang;
  if (rt_.webpad().running())
    g.text(39, 0, "W", rt_.webpad().clientCount() > 0 ? rgb(0, 220, 255) : rgb(40, 80, 200));
  const hal::power::PowerState& pw = rt_.power();
  if (pw.available) {
    // Batteriesymbol 7x3 + Pol, Füllung 0-5 px
    const int fill = (pw.percent * 5 + 50) / 100;
    const uint16_t c = pw.charging ? rgb(255, 210, 0)
                       : pw.percent < 10 ? rgb(255, 40, 30) : rgb(60, 200, 60);
    g.rect(45, 0, 7, 5, DIM);
    g.fillRect(52, 1, 1, 3, DIM);
    if (fill > 0) g.fillRect(46, 1, fill, 3, c);
  }
  const InputSystem& is = rt_.inputSys();
  for (int s = 0; s < InputSystem::SLOTS; ++s) {
    const InputSystem::Slot& sl = is.slot(s);
    uint16_t c = DIM;
    if (sl.used && (sl.present || (ctx.tick() / 15) % 2)) c = is.slotColor(s);
    g.fillRect(56 + 2 * s, 1, 1, 3, c);
  }

  const int n = int(gameCount());
  if (n == 0) {
    center(g, 12, tr("NO GAMES", "KEINE SPIELE"), TXT);
    return;
  }

  if (in.pressed(Button::Left)) { sel_ = (sel_ + n - 1) % n; slide_ = -20; ctx.audio.play(kSfxMove); }
  if (in.pressed(Button::Right)) { sel_ = (sel_ + 1) % n; slide_ = 20; ctx.audio.play(kSfxMove); }
  if (in.pressed(Button::A)) {
    rt_.requestStart(&game(size_t(sel_)));
    ctx.audio.play(kSfxStart);
  }

  char buf[24];
  std::snprintf(buf, sizeof buf, "%d/%d", sel_ + 1, n);
  g.text(0, 0, buf, DIM);

  const GameMeta& m = game(size_t(sel_)).meta;
  const int ox = slide_;
  slide_ = slide_ * 2 / 3;

  if (n > 1) {
    g.text(0, 15, "<", in.held(Button::Left) ? SEL : DIM);
    g.text(61, 15, ">", in.held(Button::Right) ? SEL : DIM);
  }
  g.blit(m.icon, 5 + ox, 9);

  const int tx = 24 + ox;
  const char* name = gameName(m);
  if (g.textWidth(name, Font::Large) <= 38) g.text(tx, 9, name, color::WHITE, Font::Large);
  else g.text(tx, 10, name, color::WHITE);

  // Spielerzahl: "1-4P" bzw. "1-4 SP"
  const char* pl = tr("P", " SP");
  if (m.minPlayers == m.maxPlayers) std::snprintf(buf, sizeof buf, "%u%s", unsigned(m.maxPlayers), pl);
  else std::snprintf(buf, sizeof buf, "%u-%u%s", unsigned(m.minPlayers), unsigned(m.maxPlayers), pl);
  g.text(tx, 19, buf, TXT);

  if (hasScores(m)) {
    loadRecord();
    if (!recValid_) {
      g.text(tx, 25, tr("BEST ---", "REK ---"), DIM);
    } else {
      // Rekord und Profilname (Namenskopie), Name nur, wenn er noch passt
      std::snprintf(buf, sizeof buf, "%d", int(recScore_));
      const int w = g.text(tx, 25, buf, SEL);
      if (w + 4 + g.textWidth(recName_) <= 38) g.text(tx + w + 4, 25, recName_, TXT);
    }
  }
}

// --- Lobby (SPEC 6.4) -------------------------------------------------------------

void Lobby::tick(Context& ctx) {
  Gfx& g = ctx.gfx;
  g.clear();
  const GameInfo* gi = rt_.lobbyGame();
  if (!gi) return;
  const GameMeta& m = gi->meta;
  if (ctx.input.pressed(Button::B)) {
    rt_.cancelLobby();
    return;
  }
  const InputSystem& is = rt_.inputSys();
  const int have = is.presentCount(m.maxPlayers);
  if (have >= m.minPlayers) rt_.requestStart(gi);

  const char* name = gameName(m);
  if (g.textWidth(name, Font::Large) <= 62) center(g, 1, name, color::WHITE, Font::Large);
  else center(g, 2, name, color::WHITE);
  center(g, 10, tr("A: JOIN", "A: MITSPIELEN"), (ctx.tick() / 30) % 2 ? SEL : TXT);
  char buf[12];
  std::snprintf(buf, sizeof buf, "%d/%u", have, unsigned(m.minPlayers));
  center(g, 17, buf, TXT, Font::Large);
  const int x0 = (Gfx::W - (m.maxPlayers * 6 - 2)) / 2;
  for (int s = 0; s < m.maxPlayers; ++s) {
    const InputSystem::Slot& sl = is.slot(s);
    const bool on = sl.used && sl.present;
    if (on) g.fillRect(x0 + 6 * s, 27, 4, 4, is.slotColor(s));
    else g.rect(x0 + 6 * s, 27, 4, 4, DIM);
  }
  g.text(0, 27, "B", DIM);
}

// --- Systemmenü (SPEC 12.2) -----------------------------------------------------

void SystemMenu::enter(bool inGame) {
  count_ = 0;
  if (inGame) {
    items_[count_++] = Item::Resume;
    items_[count_++] = Item::Quit;
  }
  items_[count_++] = Item::Players;
  items_[count_++] = Item::Profiles;
  items_[count_++] = Item::Scores;
  items_[count_++] = Item::WebPad;
  items_[count_++] = Item::Brightness;
  if (synth::running()) items_[count_++] = Item::Volume;  // ohne Tonausgabe (ESP) kein TON
  items_[count_++] = Item::Language;
  if (!inGame) items_[count_++] = Item::Back;
  sel_ = 0;
  page_ = Page::Main;
  plSwap_ = -1;
  edConfirm_ = scConfirm_ = pwConfirm_ = false;
}

void SystemMenu::tick(Context& ctx) {
  if (ctx.input.pressed(Button::Start)) {  // Start schließt von jeder Seite
    rt_.requestMenu(false);
    return;
  }
  switch (page_) {
    case Page::Main: tickMain(ctx); break;
    case Page::Players: tickPlayers(ctx); break;
    case Page::Profiles: tickProfiles(ctx); break;
    case Page::Edit: tickEdit(ctx); break;
    case Page::Scores: tickScores(ctx); break;
    case Page::WebPad: tickWebPad(ctx); break;
    case Page::WebPadQr: tickWebPadQr(ctx); break;
  }
}

void SystemMenu::tickMain(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;

  if (in.pressed(Button::Up)) { sel_ = (sel_ + count_ - 1) % count_; ctx.audio.play(kSfxMove); }
  if (in.pressed(Button::Down)) { sel_ = (sel_ + 1) % count_; ctx.audio.play(kSfxMove); }
  const Item cur = items_[sel_];
  if (in.pressed(Button::B)) {
    rt_.requestMenu(false);
    ctx.audio.play(kSfxBack);
  }

  if (cur == Item::Brightness) {
    int lvl = rt_.settings().brightnessLevel;
    if (in.pressed(Button::Left)) rt_.setBrightnessLevel(lvl - 1);
    if (in.pressed(Button::Right)) rt_.setBrightnessLevel(lvl + 1);
  } else if (cur == Item::Volume) {
    // Links/Rechts Stufe, "stumm" liegt links unter der leisesten Stufe; Rechts aus Stumm kehrt
    // zur gemerkten Stufe zurück. A schaltet stumm um. Probeton nach jeder Änderung.
    const Settings& st = rt_.settings();
    const int lvl = st.volumeLevel;
    bool changed = true;
    if (in.pressed(Button::Left)) {
      if (st.muted) changed = false;
      else if (lvl == 0) rt_.setVolume(lvl, true);
      else rt_.setVolume(lvl - 1, false);
    } else if (in.pressed(Button::Right)) {
      rt_.setVolume(st.muted ? lvl : lvl + 1, false);
    } else if (in.pressed(Button::A)) {
      rt_.setVolume(lvl, !st.muted);
    } else {
      changed = false;
    }
    if (changed) ctx.audio.play(kSfxVolume);
  } else if (cur == Item::Language) {
    // nur zwei Sprachen: Links, Rechts und A schalten um
    if (in.pressed(Button::Left) || in.pressed(Button::Right) || in.pressed(Button::A))
      rt_.setLang(g_lang == Lang::De ? Lang::En : Lang::De);
  } else if (in.pressed(Button::A)) {
    ctx.audio.play(cur == Item::Resume || cur == Item::Back ? kSfxBack : kSfxOk);
    switch (cur) {
      case Item::Resume:
      case Item::Back: rt_.requestMenu(false); break;
      case Item::Quit: rt_.requestEndGame(); break;
      case Item::Players: page_ = Page::Players; plSel_ = 0; plSwap_ = -1; break;
      case Item::Profiles: page_ = Page::Profiles; prSel_ = 0; break;
      case Item::WebPad: page_ = Page::WebPad; break;
      case Item::Scores:
        page_ = Page::Scores;
        scTop_ = 0;
        scConfirm_ = false;
        scLoaded_ = false;
        // aktuelles Spiel vorwählen, sonst das erste mit Highscores
        scGame_ = -1;
        for (size_t i = 0; i < gameCount(); ++i) {
          if (!hasScores(game(i).meta)) continue;
          if (scGame_ < 0) scGame_ = int(i);
          if (pd::detail::streq(game(i).meta.id, rt_.settings().lastGame)) scGame_ = int(i);
        }
        break;
      default: break;
    }
    if (page_ != Page::Main) return;  // nächste Seite zeichnet ab dem nächsten Tick
  }

  // Panel über dem abgedunkelten Bild; nur das Panel wird jeden Tick neu gezeichnet.
  // Drei Zeilen sichtbar, das Fenster folgt der Auswahl.
  g.fillRect(4, 0, 56, 32, BG);
  g.rect(4, 0, 56, 32, FRAME);
  const int top = sel_ < 2 ? 0 : (sel_ > count_ - 2 ? count_ - 3 : sel_ - 1);
  for (int row = 0; row < 3 && top + row < count_; ++row) {
    const int i = top + row;
    const int y = 2 + row * 10;
    const bool s = i == sel_;
    const uint16_t c = s ? SEL : TXT;
    if (s) g.text(7, y, ">", c, Font::Large);
    switch (items_[i]) {
      case Item::Resume: g.text(14, y, tr("RESUME", "WEITER"), c, Font::Large); break;
      case Item::Quit: g.text(14, y, tr("QUIT", "BEENDEN"), c, Font::Large); break;
      case Item::Back: g.text(14, y, tr("BACK", "ZURUECK"), c, Font::Large); break;
      case Item::Players: g.text(14, y, tr("PLAYERS", "SPIELER"), c, Font::Large); break;
      case Item::Profiles: g.text(14, y, "PROFILE", c, Font::Large); break;
      case Item::Scores: g.text(14, y, tr("SCORES", "REKORDE"), c, Font::Large); break;
      // Name der Sprache in ihr selbst, damit man sie auch ohne Sprachkenntnis findet
      case Item::Language: g.text(14, y, tr("ENGLISH", "DEUTSCH"), c, Font::Large); break;
      case Item::WebPad:
        g.text(14, y, "WEBPAD", c, Font::Large);
        if (rt_.webpad().running()) g.fillRect(52, y + 2, 3, 3, rgb(60, 200, 60));
        break;
      case Item::Volume: {
        g.text(14, y, tr("VOL", "TON"), c, Font::Large);
        const Settings& st = rt_.settings();
        if (st.muted) {
          g.text(43, y + 1, tr("OFF", "AUS"), c);
          break;
        }
        for (int b = 0; b < kVolumeLevels; ++b) {
          const int h = 1 + b * 6 / (kVolumeLevels - 1);
          g.vline(42 + 2 * b, y + 7 - h, h, b <= st.volumeLevel ? c : DIM);
        }
        break;
      }
      case Item::Brightness: {
        g.text(14, y, tr("LED", "HELL"), c, Font::Large);
        const int lvl = rt_.settings().brightnessLevel;
        for (int b = 0; b < kBrightnessLevels; ++b) {
          const int h = 1 + b * 6 / (kBrightnessLevels - 1);
          g.vline(42 + 2 * b, y + 7 - h, h, b <= lvl ? c : DIM);
        }
        break;
      }
    }
  }
  // Rollbalken
  if (count_ > 3) {
    const int h = 30 * 3 / count_;
    g.vline(58, 1 + (30 - h) * top / (count_ - 3), h, DIM);
  }
}

// Spieler: Hoch/Runter Slot, Links/Rechts Profil, A tauschen (zweimal), X entfernen, B zurück.
void SystemMenu::tickPlayers(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  InputSystem& is = rt_.inputSys();
  const int S = InputSystem::SLOTS;

  if (in.pressed(Button::Up)) plSel_ = (plSel_ + S - 1) % S;
  if (in.pressed(Button::Down)) plSel_ = (plSel_ + 1) % S;
  const bool used = is.slot(plSel_).used;
  if (used && in.pressed(Button::Left)) rt_.setSlotProfile(plSel_, cycleProfile(rt_, plSel_, -1));
  if (used && in.pressed(Button::Right)) rt_.setSlotProfile(plSel_, cycleProfile(rt_, plSel_, 1));
  if (in.pressed(Button::A)) {
    if (plSwap_ < 0) plSwap_ = plSel_;
    else {
      if (plSwap_ != plSel_) is.swapSlots(plSwap_, plSel_);
      plSwap_ = -1;
    }
  }
  if (in.pressed(Button::X)) is.removeSlot(plSel_);
  if (in.pressed(Button::B)) {
    if (plSwap_ >= 0) plSwap_ = -1;
    else { page_ = Page::Main; return; }
  }

  g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
  const int prim = is.primarySlot();
  for (int s = 0; s < S; ++s) {
    const InputSystem::Slot& sl = is.slot(s);
    const int y = 1 + s * 8;
    const bool sel = s == plSel_;
    const bool blink = (ctx.tick() / 10) % 2;
    if (sel) g.text(0, y, ">", SEL);
    char num[2] = {char('1' + s), 0};
    g.text(4, y, num, s == plSwap_ && blink ? color::BLACK : (s == plSwap_ ? SEL : TXT));
    if (!sl.used) {
      g.text(12, y, "-", DIM);
      continue;
    }
    const uint16_t pc = is.slotColor(s);
    g.fillRect(8, y, 2, 5, pc);
    g.text(12, y, rt_.profiles().name(sl.profileId), sel ? SEL : TXT);
    const char* tag = deviceTag(sl.type);
    g.text(52, y, tag, !sl.present ? (blink ? DIM : BG) : (s == prim ? TXT : DIM));
  }
}

// Profile: Liste mit "+ NEU" am Ende; A öffnet den Editor.
void SystemMenu::tickProfiles(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  Profiles& pr = rt_.profiles();
  const int rows = pr.count() + (pr.count() < Profiles::MAX ? 1 : 0);
  if (prSel_ >= rows) prSel_ = rows - 1;

  if (in.pressed(Button::Up)) prSel_ = (prSel_ + rows - 1) % rows;
  if (in.pressed(Button::Down)) prSel_ = (prSel_ + 1) % rows;
  if (in.pressed(Button::B)) { page_ = Page::Main; return; }
  if (in.pressed(Button::A)) { openEdit(prSel_ < pr.count() ? prSel_ : -1); return; }

  g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
  const int top = prSel_ < 4 ? 0 : prSel_ - 3;
  for (int row = 0; row < 4 && top + row < rows; ++row) {
    const int i = top + row;
    const int y = 1 + row * 8;
    const bool sel = i == prSel_;
    if (sel) g.text(0, y, ">", SEL);
    if (i < pr.count()) {
      const Profile& p = pr.at(i);
      g.fillRect(5, y, 2, 5, kProfileColor[p.color % kProfileColors]);
      g.text(9, y, p.name, sel ? SEL : TXT);
    } else {
      g.text(5, y, tr("+ NEW", "+ NEU"), sel ? SEL : TXT);
    }
  }
  char buf[8];
  std::snprintf(buf, sizeof buf, "%d/%d", pr.count(), Profiles::MAX);
  g.text(Gfx::W - g.textWidth(buf), 1, buf, DIM);
}

namespace {
constexpr char kCharset[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
constexpr int kCharsetLen = int(sizeof kCharset) - 1;
int charIndex(char c) {
  for (int i = 0; i < kCharsetLen; ++i)
    if (kCharset[i] == c) return i;
  return 0;
}
}  // namespace

void SystemMenu::openEdit(int profileIndex) {
  Profiles& pr = rt_.profiles();
  page_ = Page::Edit;
  edIndex_ = profileIndex;
  edCursor_ = 0;
  edConfirm_ = false;
  std::memset(edName_, ' ', kNameLen);
  edName_[kNameLen] = 0;
  if (profileIndex >= 0) {
    const Profile& p = pr.at(profileIndex);
    std::memcpy(edName_, p.name, std::strlen(p.name));
    edColor_ = p.color;
  } else {
    edName_[0] = 'A';
    edColor_ = uint8_t(pr.count() % kProfileColors);
  }
}

// Editor: Hoch/Runter Zeichen, Links/Rechts Cursor, X Farbe, A speichern, B abbrechen,
// Y löschen (mit Bestätigung).
void SystemMenu::tickEdit(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  Profiles& pr = rt_.profiles();
  if (edIndex_ >= pr.count()) { page_ = Page::Profiles; return; }

  if (edConfirm_) {
    if (in.pressed(Button::A)) {
      rt_.deleteProfile(pr.at(edIndex_).id);
      page_ = Page::Profiles;
      return;
    }
    if (in.pressed(Button::B)) edConfirm_ = false;
    g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
    center(g, 2, pr.at(edIndex_).name, kProfileColor[pr.at(edIndex_).color % kProfileColors], Font::Large);
    center(g, 13, tr("DELETE?", "LOESCHEN?"), rgb(255, 60, 40), Font::Large);
    center(g, 25, yesNo(), TXT);
    return;
  }

  if (in.pressed(Button::Left)) edCursor_ = (edCursor_ + kNameLen - 1) % kNameLen;
  if (in.pressed(Button::Right)) edCursor_ = (edCursor_ + 1) % kNameLen;
  if (in.pressed(Button::Up))
    edName_[edCursor_] = kCharset[(charIndex(edName_[edCursor_]) + 1) % kCharsetLen];
  if (in.pressed(Button::Down))
    edName_[edCursor_] = kCharset[(charIndex(edName_[edCursor_]) + kCharsetLen - 1) % kCharsetLen];
  if (in.pressed(Button::X)) edColor_ = uint8_t((edColor_ + 1) % kProfileColors);
  if (in.pressed(Button::B)) { page_ = Page::Profiles; return; }
  if (in.pressed(Button::Y) && edIndex_ >= 0) edConfirm_ = true;
  if (in.pressed(Button::A)) {
    bool ok;
    if (edIndex_ >= 0) {
      ok = pr.update(pr.at(edIndex_).id, edName_, edColor_);
    } else {
      const uint8_t id = pr.create(edName_, edColor_);
      ok = id != 0;
      if (ok) prSel_ = pr.indexOf(id);
    }
    if (ok) {
      rt_.saveProfiles();
      page_ = Page::Profiles;
      return;
    }
    // leerer Name: bleibt im Editor
  }

  g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
  g.text(0, 0, edIndex_ < 0 ? tr("NEW PROFILE", "NEUES PROFIL") : tr("PROFILE", "PROFIL"), DIM);
  const uint16_t c = kProfileColor[edColor_];
  const int x0 = (Gfx::W - (kNameLen * 6 - 1)) / 2;
  for (int i = 0; i < kNameLen; ++i) {
    const char ch[2] = {edName_[i], 0};
    g.text(x0 + i * 6, 9, ch, c, Font::Large);
    if (i == edCursor_ && (ctx.tick() / 12) % 2 == 0) g.hline(x0 + i * 6, 17, 5, color::WHITE);
    else if (edName_[i] == ' ') g.hline(x0 + i * 6 + 1, 17, 3, DIM);
  }
  g.text(0, 21, tr("A OK B CANCEL", "A OK B ABBRUCH"), DIM);
  g.text(0, 27, edIndex_ >= 0 ? tr("X COLOR Y DELETE", "X FARBE Y LOESCH") : tr("X COLOR", "X FARBE"), DIM);
}

void SystemMenu::loadScores() {
  if (scGame_ < 0) return;
  g_scores.load(game(size_t(scGame_)).meta.id);
  scLoaded_ = true;
}

// Highscores: Links/Rechts Spiel, Hoch/Runter blättern, X zurücksetzen (mit Bestätigung).
void SystemMenu::tickScores(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
  if (scGame_ < 0) {
    if (in.pressed(Button::B) || in.pressed(Button::A)) page_ = Page::Main;
    center(g, 13, tr("NO SCORES", "KEINE REKORDE"), TXT);
    return;
  }

  const int n = int(gameCount());
  if (!scConfirm_) {
    for (int dir : {-1, 1}) {
      if (!in.pressed(dir < 0 ? Button::Left : Button::Right)) continue;
      int i = scGame_;
      for (int k = 0; k < n; ++k) {
        i = (i + dir + n) % n;
        if (hasScores(game(size_t(i)).meta)) break;
      }
      if (i != scGame_) { scGame_ = i; scTop_ = 0; scLoaded_ = false; }
    }
    if (!scLoaded_) loadScores();
    const int maxTop = g_scores.count > 4 ? g_scores.count - 4 : 0;
    if (in.pressed(Button::Up) && scTop_ > 0) --scTop_;
    if (in.pressed(Button::Down) && scTop_ < maxTop) ++scTop_;
    if (in.pressed(Button::X) && g_scores.count > 0) scConfirm_ = true;
    if (in.pressed(Button::B)) { page_ = Page::Main; return; }
  } else {
    if (in.pressed(Button::A)) {
      ScoreTable::reset(game(size_t(scGame_)).meta.id);
      scConfirm_ = false;
      scTop_ = 0;
      loadScores();
    } else if (in.pressed(Button::B)) {
      scConfirm_ = false;
    }
  }

  const GameMeta& m = game(size_t(scGame_)).meta;
  center(g, 0, gameName(m), color::WHITE);
  g.text(0, 0, "<", DIM);
  g.text(61, 0, ">", DIM);
  if (scConfirm_) {
    center(g, 10, tr("RESET?", "ZURUECKSETZEN?"), rgb(255, 60, 40));
    center(g, 20, yesNo(), TXT);
    return;
  }
  if (g_scores.count == 0) {
    center(g, 14, tr("EMPTY", "NOCH LEER"), DIM);
    return;
  }
  char buf[16];
  for (int row = 0; row < 4 && scTop_ + row < g_scores.count; ++row) {
    const int i = scTop_ + row;
    const ScoreEntry& e = g_scores.e[i];
    const int y = 7 + row * 6;
    std::snprintf(buf, sizeof buf, "%d", i + 1);
    const uint16_t rankColor = i == 0 ? SEL : i == 1 ? SILVER : i == 2 ? BRONZE : FRAME;
    g.text(7 - g.textWidth(buf), y, buf, rankColor);
    g.text(10, y, scoreName(e), rt_.profiles().find(e.profileId) ? rt_.profiles().color(e.profileId) : TXT);
    std::snprintf(buf, sizeof buf, "%d", int(e.score));
    g.text(Gfx::W - g.textWidth(buf), y, buf, TXT);
  }
}

// WebPad (SPEC 13): A schaltet ein/aus, X erzeugt ein neues WLAN-Passwort (mit Bestätigung),
// Y QR-Ansicht, B zurück.
void SystemMenu::tickWebPad(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  WebPad& wp = rt_.webpad();
  const hal::net::Info info = wp.running() ? hal::net::info() : hal::net::Info{};

  if (pwConfirm_) {
    if (!wp.running() || !info.accessPoint) {
      pwConfirm_ = false;
    } else if (in.pressed(Button::A) || in.pressed(Button::B)) {
      if (in.pressed(Button::A)) rt_.newWebPadPassword();
      pwConfirm_ = false;
      return;  // Seite zeichnet ab dem nächsten Tick neu
    } else {
      g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
      center(g, 2, rt_.settings().apPass, color::WHITE, Font::Large);
      center(g, 13, tr("NEW PW?", "NEUES PW?"), rgb(255, 60, 40), Font::Large);
      center(g, 25, yesNo(), TXT);
      return;
    }
  }

  if (in.pressed(Button::B)) { page_ = Page::Main; return; }
  if (in.pressed(Button::A)) rt_.setWebPad(!wp.running());
  if (in.pressed(Button::X) && wp.running() && info.accessPoint) {
    pwConfirm_ = true;
    return;
  }
  if (in.pressed(Button::Y) && wp.running()) {
    page_ = Page::WebPadQr;
    qrStep_ = info.accessPoint ? 0 : 1;  // am PC gibt es kein eigenes WLAN
    qrLevel_ = rt_.settings().brightnessLevel;
    encodeQr();
    return;
  }

  g.fillRect(0, 0, Gfx::W, Gfx::H, BG);
  g.text(0, 0, "WEBPAD", TXT);
  char buf[24];
  if (!wp.running()) {
    const bool failed = rt_.settings().webpadOn;  // eingeschaltet, aber Netz nicht gestartet
    const char* off = tr("OFF", "AUS");
    g.text(Gfx::W - g.textWidth(off), 0, off, failed ? rgb(255, 60, 40) : DIM);
    center(g, 9, failed ? tr("NET ERROR", "NETZ FEHLER") : tr("PHONE AS PAD", "HANDY ALS PAD"),
           failed ? rgb(255, 60, 40) : DIM);
    center(g, 19, tr("A TURN ON", "A EINSCHALTEN"), (ctx.tick() / 30) % 2 ? SEL : TXT);
    return;
  }
  std::snprintf(buf, sizeof buf, "%s %d", tr("ON", "AN"), wp.clientCount());
  g.text(Gfx::W - g.textWidth(buf), 0, buf, rgb(60, 200, 60));
  const Settings& st = rt_.settings();
  if (info.accessPoint) {
    std::snprintf(buf, sizeof buf, "PIXELDECK-%s", st.apSuffix);
    g.text(0, 7, buf, color::WHITE);
    std::snprintf(buf, sizeof buf, "PW %s", st.apPass);
    g.text(0, 13, buf, color::WHITE);
    g.text(0, 19, info.host, TXT);
    g.text(0, 26, tr("A OFF X PW Y QR", "A AUS X PW Y QR"), DIM);
  } else {
    g.text(0, 7, tr("ON PC NETWORK", "IM NETZ DES PC"), DIM);
    g.text(0, 13, info.host, color::WHITE);
    std::snprintf(buf, sizeof buf, "PORT %u", unsigned(info.port));
    g.text(0, 19, buf, color::WHITE);
    g.text(0, 26, tr("A OFF  Y QR", "A AUS  Y QR"), DIM);
  }
}

// QR-Code für Schritt 0 (WLAN-Zugangsdaten) bzw. 1 (Adresse der Seite)
void SystemMenu::encodeQr() {
  const hal::net::Info info = hal::net::info();
  const Settings& st = rt_.settings();
  char text[80];
  if (qrStep_ == 0)  // SSID und Passwort enthalten nur Hex-Ziffern bzw. Ziffern, kein Escaping nötig
    std::snprintf(text, sizeof text, "WIFI:T:WPA;S:PIXELDECK-%s;P:%s;;", st.apSuffix, st.apPass);
  else if (info.port == 80)  // Großbuchstaben: alphanumerischer Modus, Version 1 statt 2
    std::snprintf(text, sizeof text, "HTTP://%s", info.host);
  else
    std::snprintf(text, sizeof text, "HTTP://%s:%u", info.host, unsigned(info.port));
  qrOk_ = g_qr.encode(text);
}

// QR-Ansicht (SPEC 12.2): links der Code, rechts die Erklärung. Links/Rechts wechselt zwischen
// WLAN und Seite, Hoch/Runter stellt die Helligkeit nur für diese Ansicht ein, B oder Y zurück.
// Beim Verlassen gilt wieder die eingestellte Helligkeit (Schließen des Menüs: Runtime::closeMenu).
void SystemMenu::tickWebPadQr(Context& ctx) {
  Gfx& g = ctx.gfx;
  Input& in = ctx.input;
  if (!rt_.webpad().running() || in.pressed(Button::B) || in.pressed(Button::Y)) {
    rt_.setBrightnessLevel(rt_.settings().brightnessLevel);
    page_ = Page::WebPad;
    return;
  }
  const bool ap = hal::net::info().accessPoint;
  if (ap && (in.pressed(Button::Left) || in.pressed(Button::Right))) {
    qrStep_ ^= 1;
    encodeQr();
  }
  const int lvl = qrLevel_;
  if (in.pressed(Button::Up) && qrLevel_ < kBrightnessLevels - 1) ++qrLevel_;
  if (in.pressed(Button::Down) && qrLevel_ > 0) --qrLevel_;
  if (qrLevel_ != lvl) hal::display::setBrightness(kBrightnessSteps[qrLevel_]);

  g.clear();
  if (!qrOk_) {
    center(g, 13, tr("QR TOO LONG", "QR ZU LANG"), rgb(255, 60, 40));
    return;
  }
  // Helle Module leuchten, dunkle bleiben aus; 1 Modul heller Rand. Nicht voll weiß, damit die
  // Kamera nicht überstrahlt [Annahme, am Gerät prüfen].
  constexpr uint16_t kLight = rgb(170, 170, 170);
  const int n = g_qr.size();
  const int box = n + 2;
  const int ox = box >= 31 ? 0 : (31 - box) / 2, oy = (Gfx::H - box) / 2;
  g.fillRect(ox, oy, box, box, kLight);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x)
      if (g_qr.dark(x, y)) g.pixel(ox + 1 + x, oy + 1 + y, color::BLACK);

  const int tx = 34;
  if (ap) g.text(tx, 0, qrStep_ == 0 ? "1/2" : "2/2", DIM);
  for (int b = 0; b < kBrightnessLevels; ++b) {  // Helligkeit dieser Ansicht
    const int h = 1 + b * 6 / (kBrightnessLevels - 1);
    g.vline(49 + 2 * b, 7 - h, h, b <= qrLevel_ ? TXT : DIM);
  }
  if (qrStep_ == 0) {
    g.text(tx, 8, tr("WIFI", "WLAN"), color::WHITE, Font::Large);
    g.text(tx, 18, tr("SCAN", "MIT"), TXT);
    g.text(tx, 24, tr("CAMERA", "KAMERA"), TXT);
  } else {
    g.text(tx, 8, tr("PAGE", "SEITE"), color::WHITE, Font::Large);
    g.text(tx, 18, tr("IN", "IM"), TXT);
    g.text(tx, 24, "BROWSER", TXT);
  }
}

}  // namespace pd::os
