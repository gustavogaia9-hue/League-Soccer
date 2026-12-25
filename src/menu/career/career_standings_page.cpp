#include "career_standings_page.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "../../hid/gamepad.hpp"
#include "../../main.hpp"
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
      if (event->GetButton(joyID, 9)) {  // L1 / LB
        SwitchTab((m_activeTab + 4) % 5);
        return;
      }
      if (event->GetButton(joyID, 10)) {  // R1 / RB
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
                                     cupName + " (Mata-Mata) — Status do Clube: " + status);
  hdr->SetColor(elim ? Vector3(235, 85, 85) : Vector3(90, 220, 125));
  contentFrame->AddView(hdr);
  hdr->Show();

  using Align = Gui2Table::Align;
  auto* cupTable = new Gui2Table(windowManager, "table_natcup", 2, 6.0f,
                                 {{"Fase", 20, Align::Left},
                                  {"Semana", 12, Align::Center},
                                  {"Formato", 26, Align::Left},
                                  {"Situação", 28, Align::Left}},
                                 4.2f, 8);

  const int w = activeSave->season.currentWeek;
  struct CupRound {
    const char* name;
    int week;
  };
  const CupRound rounds[] = {{"1ª Fase", 6},
                             {"Oitavas de Final", 12},
                             {"Quartas de Final", 18},
                             {"Semifinal", 24},
                             {"Final", 30}};
  for (const auto& r : rounds) {
    Gui2Table::Row row;
    std::string state = "Aguardando";
    Vector3 col(180, 180, 180);
    if (elim) {
      state = (w >= r.week) ? status : "Fora (Eliminado)";
      col = Vector3(225, 70, 70);
    } else if (w > r.week) {
      state = "Classificado";
      col = Vector3(90, 220, 125);
    } else if (w == r.week) {
      state = "Rodada Atual";
      col = Vector3(240, 200, 70);
    }
    row.cells = {r.name, "Sem. " + std::to_string(r.week), "Jogo Único (Eliminatório)", state};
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

  Gui2Caption* hdr = new Gui2Caption(windowManager, "cap_intlcup_hdr", 2, 1.5f, 86, 3.0f,
                                     cupName + " (Grupos + Mata-Mata) — Status: " + status);
  hdr->SetColor(elim ? Vector3(235, 85, 85) : Vector3(70, 165, 250));
  contentFrame->AddView(hdr);
  hdr->Show();

  using Align = Gui2Table::Align;
  auto* grpTable = new Gui2Table(windowManager, "table_intl_grp", 2, 6.0f,
                                 {{"Grupo A", 28, Align::Left},
                                  {"J", 6, Align::Center},
                                  {"V", 6, Align::Center},
                                  {"E", 6, Align::Center},
                                  {"D", 6, Align::Center},
                                  {"SG", 8, Align::Center},
                                  {"Pts", 8, Align::Center},
                                  {"Fase", 18, Align::Left}},
                                 3.8f, 6);

  const int w = activeSave->season.currentWeek;
  const int grpPlayed = std::min(6, w / 4);
  const int userPts = std::min(18, grpPlayed * 2 + (activeSave->seasonWins % 3));
  Gui2Table::Row userRow;
  userRow.cells = {activeSave->name,
                   std::to_string(grpPlayed),
                   std::to_string(grpPlayed / 2 + 1),
                   "1",
                   std::to_string(std::max(0, grpPlayed - grpPlayed / 2 - 2)),
                   "+4",
                   std::to_string(userPts),
                   status};
  userRow.highlight = true;
  userRow.hasZone = true;
  userRow.zoneColor = elim ? Vector3(225, 70, 70) : Vector3(80, 200, 110);
  grpTable->AddRow(userRow);

  const char* rivals[] = {"Real Madrid", "Bayern München", "Inter / Palmeiras"};
  const int ptsArr[] = {13, 10, 5};
  for (int i = 0; i < 3; i++) {
    Gui2Table::Row r;
    r.cells = {rivals[i],
               std::to_string(grpPlayed),
               "3",
               "1",
               "2",
               "+1",
               std::to_string(std::min(18, ptsArr[i])),
               i < 1 ? "Classificado" : "Disputando"};
    grpTable->AddRow(r);
  }
  grpTable->Build();
  contentFrame->AddView(grpTable);
  grpTable->Show();

  Gui2Caption* koHdr = new Gui2Caption(
      windowManager, "cap_intl_ko", 2, 34.0f, 86, 3.0f,
      "Mata-Mata: Oitavas (Sem 27) | Quartas (Sem 30) | Semifinal (Sem 33) | Final Única (Sem 36)");
  koHdr->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  contentFrame->AddView(koHdr);
  koHdr->Show();
}

void CareerStandingsPage::PopulateClubWorldCupTab() {
  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (!activeSave)
    return;

  Gui2Caption* hdr = new Gui2Caption(windowManager, "cap_cwc_hdr", 2, 2.0f, 86, 3.5f,
                                     "MUNDIAL DE CLUBES / COPA INTERCONTINENTAL — FINAL ÚNICA");
  hdr->SetColor(Vector3(245, 210, 75));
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

  Gui2Caption* matchup = new Gui2Caption(windowManager, "cap_cwc_match", 2, 10.0f, 86, 4.0f,
                                         uclChamp + "   x   " + libChamp);
  matchup->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright1));
  contentFrame->AddView(matchup);
  matchup->Show();

  std::string status = activeSave->season.clubWorldCupPlayed
                           ? "Final Disputada nesta Temporada! (+US$ 50M Premiação)"
                           : "Agendada para o Encerramento da Temporada (Rodada " +
                                 std::to_string(activeSave->season.maxWeeks) + ")";
  Gui2Caption* st = new Gui2Caption(windowManager, "cap_cwc_status", 2, 18.0f, 86, 3.0f, status);
  st->SetColor(activeSave->season.clubWorldCupPlayed ? Vector3(90, 220, 125)
                                                     : Vector3(200, 200, 200));
  contentFrame->AddView(st);
  st->Show();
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
