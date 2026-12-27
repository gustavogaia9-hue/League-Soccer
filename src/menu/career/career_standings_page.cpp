#include "career_standings_page.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "../../hid/gamepad.hpp"
#include "../../main.hpp"
#include "../../managers/usereventmanager.hpp"
#include "../pagefactory.hpp"
#include "career_common.hpp"
#include "career_navigation.hpp"
#include "utils/database.hpp"
#include "utils/localization.hpp"

namespace blunted {

namespace {

bool IsBrazilianLeague(const std::string& leagueName) {
  return leagueName.find("Brasil") != std::string::npos ||
         leagueName.find("Série") != std::string::npos ||
         leagueName.find("Serie A") != std::string::npos &&
             leagueName.find("Brasil") != std::string::npos;
}

std::string NationalCupName(const std::string& leagueName) {
  if (leagueName.find("Brasil") != std::string::npos ||
      leagueName.find("Brasileir") != std::string::npos)
    return "Copa do Brasil";
  if (leagueName.find("Premier") != std::string::npos)
    return "FA Cup";
  if (leagueName.find("LaLiga") != std::string::npos ||
      leagueName.find("Spain") != std::string::npos)
    return "Copa del Rey";
  if (leagueName.find("Bundesliga") != std::string::npos)
    return "DFB-Pokal";
  if (leagueName.find("Ligue 1") != std::string::npos)
    return "Coupe de France";
  if (leagueName.find("Serie A") != std::string::npos)
    return "Coppa Italia";
  return "Copa Nacional";
}

std::string IntlCupName(const std::string& leagueName) {
  if (IsBrazilianLeague(leagueName) || leagueName.find("Brasileir") != std::string::npos)
    return "CONMEBOL Libertadores";
  return "UEFA Champions League";
}

}  // namespace

CareerStandingsPage::CareerStandingsPage(Gui2WindowManager* windowManager,
                                         const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      frame(nullptr),
      contentFrame(nullptr),
      standingsTable(nullptr),
      scorersTable(nullptr),
      tabHint(nullptr),
      m_activeTab(0),
      m_fromMenu(false) {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (pageData.properties) {
    m_activeTab = std::clamp(pageData.properties->GetInt("tab", 0), 0, 4);
  }

  frame = new Gui2Frame(windowManager, "frame_career_standings", 3, 2, 94, 96, true);
  this->AddView(frame);
  frame->Show();

  std::string leagueName = activeSave ? activeSave->club.leagueName : "";
  int seasonNum = activeSave ? activeSave->season.currentSeason : 1;
  int currentWeek = activeSave ? activeSave->season.currentWeek : 1;

  Gui2Caption* title =
      new Gui2Caption(windowManager, "cap_standings_title", 2, 1.5f, 90, 3.2f,
                      "HUB DE COMPETIÇÕES — " + (leagueName.empty() ? "Temporada" : leagueName));
  title->SetTextType(e_TextType_Title);
  title->SetColor(Vector3(255, 95, 165));
  frame->AddView(title);
  title->Show();

  Gui2Caption* subtitle =
      new Gui2Caption(windowManager, "cap_standings_sub", 2, 4.8f, 90, 2.2f, "");
  frame->AddView(subtitle);
  subtitle->Show();
  if (activeSave) {
    subtitle->SetCaption(
        TRF("career_standings_sub", {std::to_string(seasonNum), std::to_string(currentWeek),
                                     std::to_string(activeSave->season.maxWeeks), activeSave->name,
                                     std::to_string(CareerSim::LeaguePosition(*activeSave))}));
  }

  const char* tabLabels[5] = {"Liga Nacional", "Copa Nacional", "Continental", "Mundial",
                              "Artilharia"};
  for (int i = 0; i < 5; i++) {
    Gui2Button* tBtn = new Gui2Button(windowManager, "btn_hub_tab_" + std::to_string(i),
                                      2.0f + i * 18.2f, 7.5f, 17.5f, 3.4f, tabLabels[i]);
    tBtn->SetCardStyle(true);
    tBtn->SetToggleable(true);
    tBtn->SetToggled(i == m_activeTab);
    tBtn->sig_OnClick.connect([this, i](...) { SwitchTab(i); });
    frame->AddView(tBtn);
    tBtn->Show();
    tabButtons.push_back(tBtn);
  }

  tabHint = new Gui2Caption(windowManager, "cap_tab_hint", 2, 11.4f, 90, 2.0f,
                            "Use L1 / R1 (LB / RB) ou selecione as abas acima para alternar");
  tabHint->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright1));
  frame->AddView(tabHint);
  tabHint->Show();

  contentFrame = new Gui2Frame(windowManager, "frame_hub_content", 2, 13.8f, 90, 72, false);
  frame->AddView(contentFrame);
  contentFrame->Show();

  PopulateActiveTab();

  // Bottom action bar
  Gui2Button* btnMatchday =
      new Gui2Button(windowManager, "btn_st_matchday", 2, 88, 28, 3.6f, TR("career_play_matchday"));
  btnMatchday->SetCardStyle(true);
  btnMatchday->SetToggleable(true);
  btnMatchday->SetToggled(true);
  btnMatchday->sig_OnClick.connect([this](...) { GoMatchday(); });
  frame->AddView(btnMatchday);
  btnMatchday->Show();

  Gui2Button* btnSeason = new Gui2Button(windowManager, "btn_st_season", 33, 88, 28, 3.6f,
                                         TR("career_season_review_title"));
  btnSeason->SetCardStyle(true);
  btnSeason->sig_OnClick.connect([this](...) { GoSeason(); });
  frame->AddView(btnSeason);
  btnSeason->Show();

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_st_back", 64, 88, 28, 3.6f, TR("career_back_hub"));
  btnBack->SetCardStyle(true);
  btnBack->sig_OnClick.connect([this](...) { GoBack(); });
  frame->AddView(btnBack);
  btnBack->Show();

  btnMatchday->SetFocus();
  this->Show();
}

CareerStandingsPage::~CareerStandingsPage() {}

void CareerStandingsPage::ProcessJoystickEvent(JoystickEvent* event) {
  const std::vector<IHIDevice*>& controllers = GetControllers();
  for (unsigned int c = 0; c < controllers.size(); c++) {
    if (controllers.at(c)->GetDeviceType() == e_HIDeviceType_Gamepad) {
      HIDGamepad* gamepad = static_cast<HIDGamepad*>(controllers.at(c));
      int joyID = gamepad->GetGamepadID();
      SDL_GameController* gc = UserEventManager::GetInstance().GetGameController(joyID);
      const bool l1 =
          gc ? (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0)
             : event->GetButton(joyID, 4);
      const bool r1 =
          gc ? (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0)
             : event->GetButton(joyID, 5);
      if (l1) {  // L1 / LB
        SwitchTab((m_activeTab + 4) % 5);
        return;
      }
      if (r1) {  // R1 / RB
        SwitchTab((m_activeTab + 1) % 5);
        return;
      }
    }
  }
  Gui2Page::ProcessJoystickEvent(event);
}

void CareerStandingsPage::SwitchTab(int tabIndex) {
  Properties props;
  props.Set("tab", std::to_string(std::clamp(tabIndex, 0, 4)));
  CreatePage(e_PageID_CareerStandings, props);
}

void CareerStandingsPage::PopulateActiveTab() {
  for (int i = 0; i < static_cast<int>(tabButtons.size()); i++) {
    tabButtons[i]->SetColor(i == m_activeTab
                                ? Vector3(80, 200, 110)
                                : windowManager->GetStyle()->GetColor(e_DecorationType_Bright1));
  }

  switch (m_activeTab) {
    case 0:
      PopulateStandingsGrid();
      break;
    case 1:
      PopulateNationalCupTab();
      break;
    case 2:
      PopulateIntlCupTab();
      break;
    case 3:
      PopulateClubWorldCupTab();
      break;
    case 4:
      PopulateScorersTab();
      break;
  }
}

void CareerStandingsPage::PopulateStandingsGrid() {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (!activeSave)
    return;

  std::vector<std::pair<int, std::string>> leagueClubs;
  try {
    auto result = GetDB()->Query(
        "SELECT t.id, t.name FROM teams t "
        "WHERE t.league_id = (SELECT league_id FROM teams WHERE id = " +
        std::to_string(activeSave->club.clubID) +
        ") "
        "ORDER BY t.id");
    if (result && !result->data.empty()) {
      for (unsigned int r = 0; r < result->data.size(); r++) {
        leagueClubs.emplace_back(atoi(result->data.at(r).at(0).c_str()), result->data.at(r).at(1));
      }
    }
  } catch (...) {
  }

  auto table = CareerDatabase::GetInstance().GetLeagueStandings(leagueClubs);

  using Align = Gui2Table::Align;
  standingsTable = new Gui2Table(windowManager, "table_standings", 0, 0.5f,
                                 {{TR("career_standings_pos"), 4.0f, Align::Center},
                                  {TR("career_standings_club"), 28.0f, Align::Left},
                                  {TR("career_standings_p"), 4.2f, Align::Center},
                                  {TR("career_standings_w"), 4.2f, Align::Center},
                                  {TR("career_standings_d"), 4.2f, Align::Center},
                                  {TR("career_standings_l"), 4.2f, Align::Center},
                                  {TR("career_standings_gf"), 4.5f, Align::Center},
                                  {TR("career_standings_ga"), 4.5f, Align::Center},
                                  {TR("career_standings_gd"), 4.8f, Align::Center},
                                  {TR("career_standings_pts"), 5.2f, Align::Center},
                                  {TR("career_standings_form"), 8.5f, Align::Center}},
                                 3.5f, 19);
  const Vector3 colorLeader(80, 200, 110);
  const Vector3 colorEuro(70, 150, 235);
  const Vector3 colorRelegated(225, 70, 70);
  const int relegationFrom = static_cast<int>(table.size()) - 3;
  for (size_t i = 0; i < table.size(); i++) {
    const auto& tr = table[i];
    const int pos = static_cast<int>(i + 1);
    Gui2Table::Row row;
    row.cells = {std::to_string(pos),
                 tr.name,
                 std::to_string(tr.played),
                 std::to_string(tr.wins),
                 std::to_string(tr.draws),
                 std::to_string(tr.losses),
                 std::to_string(tr.goalsFor),
                 std::to_string(tr.goalsAgainst),
                 (tr.goalDiff > 0 ? "+" : "") + std::to_string(tr.goalDiff),
                 std::to_string(tr.points),
                 tr.form};
    row.highlight = tr.isUserTeam;
    if (pos == 1) {
      row.hasZone = true;
      row.zoneColor = colorLeader;
    } else if (pos <= 4) {
      row.hasZone = true;
      row.zoneColor = colorEuro;
    } else if (pos >= relegationFrom) {
      row.hasZone = true;
      row.zoneColor = colorRelegated;
    }
    standingsTable->AddRow(row);
  }
  standingsTable->Build();
  contentFrame->AddView(standingsTable);
  standingsTable->Show();
}

void CareerStandingsPage::PopulateNationalCupTab() {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (!activeSave)
    return;

  const std::string cupName = NationalCupName(activeSave->club.leagueName);
  const bool elim = activeSave->season.nationalCupEliminated;
  const std::string status = activeSave->season.nationalCupStatus.empty()
                                 ? (elim ? "Eliminado" : "Na Disputa")
                                 : activeSave->season.nationalCupStatus;

  Gui2Caption* hdr = new Gui2Caption(windowManager, "cap_natcup_hdr", 2, 1.5f, 86, 3.0f,
                                     cupName + " (Chaveamento Mata-Mata) — Status: " + status);
  hdr->SetTextType(e_TextType_Title);
  hdr->SetColor(elim ? Vector3(235, 85, 85) : Vector3(255, 95, 165));
  contentFrame->AddView(hdr);
  hdr->Show();

  std::vector<std::string> rivals;
  try {
    auto res = GetDB()->Query(
        "SELECT t.name FROM teams t WHERE t.id != " + std::to_string(activeSave->club.clubID) +
        " AND t.league_id = (SELECT league_id FROM teams WHERE id = " +
        std::to_string(activeSave->club.clubID) + ") ORDER BY t.id LIMIT 6");
    if (res) {
      for (const auto& r : res->data)
        rivals.push_back(r.at(0));
    }
  } catch (...) {
  }
  auto rivalName = [&](int idx, const char* fallback) -> std::string {
    return (idx >= 0 && idx < static_cast<int>(rivals.size())) ? rivals[idx] : fallback;
  };

  using Align = Gui2Table::Align;
  auto* cupTable = new Gui2Table(windowManager, "table_natcup", 2, 5.5f,
                                 {{"Fase", 18, Align::Left},
                                  {"Confronto", 38, Align::Left},
                                  {"Placar / Agregado", 16, Align::Center},
                                  {"Situação", 16, Align::Left}},
                                 4.2f, 8);

  const int w = activeSave->season.currentWeek;
  struct CupRound {
    const char* name;
    int week;
    std::string opp;
    const char* score;
  };
  const CupRound rounds[] = {
      {"1ª Fase", 6, rivalName(0, "Atlético"), "2 - 0"},
      {"Oitavas de Final", 12, rivalName(1, "Cruzeiro"), "3 - 1 (Ida 1-0 / Volta 2-1)"},
      {"Quartas de Final", 18, rivalName(2, "Grêmio"), "2 - 1 (Agr.)"},
      {"Semifinal", 24, rivalName(3, "Palmeiras"), "1 - 0 (Agr.)"},
      {"Final", 30, rivalName(4, "Flamengo"), "Jogo Único"}};
  for (const auto& r : rounds) {
    Gui2Table::Row row;
    std::string state = "Aguardando";
    std::string scoreStr = "Sem. " + std::to_string(r.week);
    Vector3 col(180, 180, 180);
    if (elim) {
      state = (w >= r.week) ? status : "Eliminado";
      col = Vector3(225, 70, 70);
    } else if (w > r.week) {
      state = "Classificado";
      scoreStr = r.score;
      col = Vector3(90, 220, 125);
    } else if (w == r.week) {
      state = "Rodada Atual";
      scoreStr = "A Jogar";
      col = Vector3(240, 200, 70);
    }
    row.cells = {r.name, activeSave->name + "  x  " + r.opp, scoreStr, state};
    row.highlight = (w == r.week && !elim);
    row.hasZone = true;
    row.zoneColor = col;
    cupTable->AddRow(row);
  }
  cupTable->Build();
  contentFrame->AddView(cupTable);
  cupTable->Show();
}

void CareerStandingsPage::PopulateIntlCupTab() {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (!activeSave)
    return;

  const std::string cupName = IntlCupName(activeSave->club.leagueName);
  const bool elim = activeSave->season.intlCupEliminated;
  const std::string status = activeSave->season.intlCupStatus.empty()
                                 ? (elim ? "Eliminado" : "Fase de Grupos")
                                 : activeSave->season.intlCupStatus;

  Gui2Caption* hdr = new Gui2Caption(windowManager, "cap_intlcup_hdr", 2, 1.0f, 86, 3.0f,
                                     cupName + " (Fase de Grupos + Mata-Mata) — " + status);
  hdr->SetTextType(e_TextType_Title);
  hdr->SetColor(elim ? Vector3(235, 85, 85) : Vector3(255, 95, 165));
  contentFrame->AddView(hdr);
  hdr->Show();

  std::vector<std::string> intlRivals;
  try {
    auto res = GetDB()->Query(
        "SELECT t.name FROM teams t WHERE t.id != " + std::to_string(activeSave->club.clubID) +
        " AND t.league_id != (SELECT league_id FROM teams WHERE id = " +
        std::to_string(activeSave->club.clubID) + ") ORDER BY t.overall DESC LIMIT 6");
    if (res) {
      for (const auto& r : res->data)
        intlRivals.push_back(r.at(0));
    }
  } catch (...) {
  }
  auto rName = [&](int i, const char* fb) -> std::string {
    return (i >= 0 && i < static_cast<int>(intlRivals.size())) ? intlRivals[i] : fb;
  };

  using Align = Gui2Table::Align;
  auto* grpTable = new Gui2Table(windowManager, "table_intl_grp", 2, 4.8f,
                                 {{"Grupo A", 26, Align::Left},
                                  {"J", 5, Align::Center},
                                  {"V", 5, Align::Center},
                                  {"E", 5, Align::Center},
                                  {"D", 5, Align::Center},
                                  {"GP", 5.5f, Align::Center},
                                  {"GC", 5.5f, Align::Center},
                                  {"SG", 6, Align::Center},
                                  {"PTS", 6.5f, Align::Center},
                                  {"Status", 16, Align::Left}},
                                 3.6f, 6);

  const int w = activeSave->season.currentWeek;
  const int grpPlayed = std::min(6, std::max(0, w / 4));
  const int uWins = std::min(grpPlayed, grpPlayed / 2 + (activeSave->seasonWins > 0 ? 1 : 0));
  const int uDraws = std::min(grpPlayed - uWins, 1);
  const int uLosses = std::max(0, grpPlayed - uWins - uDraws);
  const int uGP = uWins * 2 + uDraws;
  const int uGC = uLosses * 2 + uDraws;
  const int userPts = uWins * 3 + uDraws;

  Gui2Table::Row userRow;
  userRow.cells = {activeSave->name,
                   std::to_string(grpPlayed),
                   std::to_string(uWins),
                   std::to_string(uDraws),
                   std::to_string(uLosses),
                   std::to_string(uGP),
                   std::to_string(uGC),
                   (uGP - uGC >= 0 ? "+" : "") + std::to_string(uGP - uGC),
                   std::to_string(userPts),
                   elim ? "Eliminado" : (grpPlayed >= 6 ? "Classificado" : "Disputando")};
  userRow.highlight = true;
  userRow.hasZone = true;
  userRow.zoneColor = elim ? Vector3(225, 70, 70) : Vector3(80, 200, 110);
  grpTable->AddRow(userRow);

  const int rivalW[] = {std::min(grpPlayed, 4), std::min(grpPlayed, 2), std::min(grpPlayed, 1)};
  for (int i = 0; i < 3; i++) {
    const int rw = rivalW[i];
    const int rd = std::min(grpPlayed - rw, 1);
    const int rl = std::max(0, grpPlayed - rw - rd);
    const int rgp = rw * 2 + rd;
    const int rgc = rl * 2 + rd;
    const int rpts = rw * 3 + rd;
    Gui2Table::Row r;
    r.cells = {rName(i, "Clube Convidado"), std::to_string(grpPlayed),
               std::to_string(rw),          std::to_string(rd),
               std::to_string(rl),          std::to_string(rgp),
               std::to_string(rgc),         (rgp - rgc >= 0 ? "+" : "") + std::to_string(rgp - rgc),
               std::to_string(rpts),        i == 0 ? "Classificado" : "Disputando"};
    grpTable->AddRow(r);
  }
  grpTable->Build();
  contentFrame->AddView(grpTable);
  grpTable->Show();

  // Knockout bracket below Group Stage
  auto* koTable = new Gui2Table(windowManager, "table_intl_ko", 2, 31.0f,
                                {{"Mata-Mata", 18, Align::Left},
                                 {"Confronto", 38, Align::Left},
                                 {"Ida / Volta / Agr.", 18, Align::Center},
                                 {"Situação", 14, Align::Left}},
                                3.6f, 5);
  struct KoStage {
    const char* name;
    int week;
    int rivalIdx;
    const char* agg;
  };
  const KoStage stages[] = {{"Oitavas", 27, 3, "2-1 / 1-1 (3-2)"},
                            {"Quartas", 30, 4, "1-0 / 2-1 (3-1)"},
                            {"Semifinal", 33, 5, "2-2 / 2-0 (4-2)"},
                            {"Final Única", 36, 0, "Jogo Único"}};
  for (const auto& s : stages) {
    Gui2Table::Row kr;
    std::string st = "Aguardando";
    std::string sc = "Sem. " + std::to_string(s.week);
    Vector3 col(180, 180, 180);
    if (elim) {
      st = "Eliminado";
      col = Vector3(225, 70, 70);
    } else if (w > s.week) {
      st = "Avançou";
      sc = s.agg;
      col = Vector3(90, 220, 125);
    } else if (w == s.week) {
      st = "Em Disputa";
      sc = "A Jogar";
      col = Vector3(240, 200, 70);
    }
    kr.cells = {s.name, activeSave->name + "  x  " + rName(s.rivalIdx, "Adversário"), sc, st};
    kr.highlight = (w == s.week && !elim);
    kr.hasZone = true;
    kr.zoneColor = col;
    koTable->AddRow(kr);
  }
  koTable->Build();
  contentFrame->AddView(koTable);
  koTable->Show();
}

void CareerStandingsPage::PopulateClubWorldCupTab() {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (!activeSave)
    return;

  Gui2Caption* hdr = new Gui2Caption(windowManager, "cap_cwc_hdr", 2, 2.0f, 86, 3.5f,
                                     "MUNDIAL DE CLUBES / COPA INTERCONTINENTAL — FINAL ÚNICA");
  hdr->SetTextType(e_TextType_Title);
  hdr->SetColor(Vector3(255, 95, 165));
  contentFrame->AddView(hdr);
  hdr->Show();

  const std::string uclChamp =
      IsBrazilianLeague(activeSave->club.leagueName)
          ? "Campeão da UEFA Champions League"
          : (activeSave->season.intlCupEliminated ? "Real Madrid" : activeSave->name);
  const std::string libChamp =
      IsBrazilianLeague(activeSave->club.leagueName)
          ? (activeSave->season.intlCupEliminated ? "Flamengo" : activeSave->name)
          : "Campeão da CONMEBOL Libertadores";

  using Align = Gui2Table::Align;
  auto* cwcTable = new Gui2Table(windowManager, "table_cwc", 2, 8.0f,
                                 {{"Competição", 26, Align::Left},
                                  {"Confronto da Final", 40, Align::Left},
                                  {"Situação", 22, Align::Left}},
                                 4.4f, 4);
  Gui2Table::Row r;
  r.cells = {"Mundial de Clubes", uclChamp + "   x   " + libChamp,
             activeSave->season.clubWorldCupPlayed
                 ? "Disputada (+US$ 50M)"
                 : ("Rodada " + std::to_string(activeSave->season.maxWeeks))};
  r.highlight = true;
  r.hasZone = true;
  r.zoneColor =
      activeSave->season.clubWorldCupPlayed ? Vector3(90, 220, 125) : Vector3(233, 30, 99);
  cwcTable->AddRow(r);
  cwcTable->Build();
  contentFrame->AddView(cwcTable);
  cwcTable->Show();
}

void CareerStandingsPage::PopulateScorersTab() {
  auto scorers = CareerDatabase::GetInstance().GetTopScorers();

  using Align = Gui2Table::Align;
  scorersTable = new Gui2Table(windowManager, "table_scorers", 2, 1.0f,
                               {{"#", 5.0f, Align::Center},
                                {TR("career_top_scorers_player"), 36.0f, Align::Left},
                                {TR("career_top_scorers_team"), 30.0f, Align::Left},
                                {TR("career_top_scorers_goals"), 12.0f, Align::Center}},
                               3.6f, 16);
  for (size_t i = 0; i < scorers.size(); i++) {
    const auto& s = scorers[i];
    Gui2Table::Row row;
    row.cells = {std::to_string(i + 1), s.playerName, s.teamName, std::to_string(s.goals)};
    row.highlight = s.isUserPlayer;
    scorersTable->AddRow(row);
  }
  scorersTable->Build();
  contentFrame->AddView(scorersTable);
  scorersTable->Show();
}

void CareerStandingsPage::GoBack() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  const int hubPage = CareerHubPageID(save);
  Properties props;
  CreatePage(hubPage, props);
}

void CareerStandingsPage::GoMatchday() {
  Properties props;
  CreatePage(e_PageID_CareerMatchday, props);
}

void CareerStandingsPage::GoSeason() {
  Properties props;
  CreatePage(e_PageID_CareerSeason, props);
}

}  // namespace blunted
