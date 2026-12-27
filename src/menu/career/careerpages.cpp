#include "careerpages.hpp"

#include <algorithm>
#include <cstdio>

#include "../../data/playerdata.hpp"
#include "../../data/teamdata.hpp"
#include "../../gamedefines.hpp"
#include "../../hid/gamepad.hpp"
#include "../../main.hpp"
#include "../pagefactory.hpp"
#include "base/properties.hpp"
#include "base/utils.hpp"
#include "career_database.hpp"
#include "career_navigation.hpp"
#include "career_transfers.hpp"
#include "utils/gui2/widgets/dialog.hpp"
#include "utils/gui2/widgets/text.hpp"
#include "utils/localization.hpp"

using namespace blunted;

namespace {

constexpr unsigned long kCareerMenuSmokeDelay_ms = 500;

std::string GetCareerModeDisplay(const CareerSave* save) {
  return TR(save ? CareerModeLabelKey(save->mode) : "career_mode_default");
}

std::string BuildSeasonProgressLine(const CareerSave* save) {
  if (!save)
    return "";
  return TRF("career_progress_line",
             {std::to_string(save->season.currentWeek), std::to_string(save->season.maxWeeks),
              std::to_string(save->seasonWins), std::to_string(save->seasonDraws),
              std::to_string(save->seasonLosses), std::to_string(save->seasonGoalsFor),
              std::to_string(save->seasonGoalsAgainst)});
}

}  // namespace

static bool IsOwnerMode() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  return save && save->mode == CareerMode::OWNER_GM;
}

static bool IsDelegatingClubMode() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  return save && CanManageClub(*save) && !save->handsOnManagement;
}

static bool IsPlayerMode() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  return save && save->mode == CareerMode::PLAYER;
}

static std::string CareerStrategyLabel(const std::string& strategy) {
  const char* names[] = {"Attacking",     "Balanced",   "Defensive",
                         "High Pressing", "Possession", "Counter Attack"};
  const char* keys[] = {"career_tactic_attack",     "career_tactic_balance",
                        "career_tactic_defend",     "career_tactic_press",
                        "career_tactic_possession", "career_tactic_counter"};
  for (int i = 0; i < 6; ++i)
    if (strategy == names[i])
      return TR(keys[i]);
  return strategy;
}

// A stat card as the FIFA/FM career screens show them: a small gold label
// over a large value, on a framed panel.
static Gui2Frame* AddStatCard(Gui2WindowManager* windowManager, Gui2View* parent,
                              const std::string& id, float x, float y, float w, float h,
                              const std::string& label, const std::string& value,
                              const Vector3* valueColor = nullptr) {
  auto* card = new Gui2Frame(windowManager, id, x, y, w, h, true);
  auto* labelCap =
      new Gui2Caption(windowManager, id + "_label", 1, h * 0.11f, w - 2, h * 0.2f, label);
  labelCap->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  card->AddView(labelCap);
  labelCap->Show();
  auto* valueCap =
      new Gui2Caption(windowManager, id + "_value", 1, h * 0.4f, w - 2, h * 0.45f, value);
  if (valueColor)
    valueCap->SetColor(*valueColor);
  card->AddView(valueCap);
  valueCap->Show();
  parent->AddView(card);
  card->Show();
  return card;
}

static int GetHubPageID() {
  return CareerHubPageID(CareerDatabase::GetInstance().GetActiveSave());
}

// ---------------------------------------------------------------------------
// CareerMenuPage
// ---------------------------------------------------------------------------

CareerMenuPage::CareerMenuPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_menu", 3, 3, 94, 94, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_career", 3, 2, 88, 3, TR("career_menu_title"));
  bgPanel->AddView(title);
  title->Show();

  Gui2Caption* subtitle =
      new Gui2Caption(windowManager, "caption_career_sub", 3, 6, 88, 4, TR("career_menu_subtitle"));
  bgPanel->AddView(subtitle);
  subtitle->Show();

  const bool continueFailed =
      pageData.properties && pageData.properties->GetBool("continueFailed", false);
  if (continueFailed) {
    Gui2Caption* failLine = new Gui2Caption(windowManager, "caption_career_continue_fail", 3, 10,
                                            88, 3, TR("career_menu_continue_failed"));
    bgPanel->AddView(failLine);
    failLine->Show();
  }

  CareerDatabase::GetInstance().Initialize("user/career");
  const bool hasSave = CareerDatabase::GetInstance().HasSaveFile();

  Gui2Frame* modesFrame = new Gui2Frame(windowManager, "frame_career_modes", 3, 15, 53, 67, true);
  bgPanel->AddView(modesFrame);
  modesFrame->Show();

  Gui2Caption* modesTitle = new Gui2Caption(windowManager, "caption_career_modes_title", 2, 2, 49,
                                            3, TR("career_menu_choose_path"));
  modesFrame->AddView(modesTitle);
  modesTitle->Show();

  Gui2Button* btnOwner =
      new Gui2Button(windowManager, "btn_ownercareer", 0, 0, 48, 8, TR("career_menu_owner_gm"));
  Gui2Button* btnCoach =
      new Gui2Button(windowManager, "btn_mycoach", 0, 0, 48, 8, TR("career_menu_coach"));
  Gui2Button* btnPlayer =
      new Gui2Button(windowManager, "btn_playercareer", 0, 0, 48, 8, TR("career_menu_player"));
  btnOwner->sig_OnClick.connect([this](...) { GoOwnerCareer(); });
  btnCoach->sig_OnClick.connect([this](...) { GoMyCoach(); });
  btnPlayer->sig_OnClick.connect([this](...) { GoPlayerCareer(); });
  Gui2Grid* grid = new Gui2Grid(windowManager, "career_grid", 2, 7, 48, 56);
  grid->AddView(btnOwner, 0, 0);
  grid->AddView(btnCoach, 1, 0);
  grid->AddView(btnPlayer, 2, 0);
  grid->UpdateLayout(0.5f, 0.5f, 0.75f, 0.75f);

  modesFrame->AddView(grid);
  grid->Show();

  Gui2Frame* saveFrame = new Gui2Frame(windowManager, "frame_career_save", 59, 15, 32, 67, true);
  bgPanel->AddView(saveFrame);
  saveFrame->Show();

  Gui2Caption* saveTitle = new Gui2Caption(windowManager, "caption_career_save_title", 2, 2, 28, 3,
                                           TR("career_menu_saved_career"));
  saveFrame->AddView(saveTitle);
  saveTitle->Show();

  CareerPersistence::CareerSaveSummary summary;
  bool hasSummary = CareerDatabase::GetInstance().GetSlotSummary(0, summary);
  if (!hasSummary) {
    hasSummary = CareerDatabase::GetInstance().GetSlotSummary(-1, summary);
  }

  std::string saveInfoStr;
  if (hasSummary && summary.isValid) {
    saveInfoStr = summary.clubName + "\n" + "Season " + std::to_string(summary.season) + " (Week " +
                  std::to_string(summary.week) + ")\n" + "Manager: " + summary.managerName + "\n" +
                  "Budget: " + FormatCareerMoney(summary.transferBudget) + "\n" +
                  "Trust: " + std::to_string(summary.boardConfidence) + "%";
    if (!summary.timestamp.empty()) {
      saveInfoStr += "\nSaved: " + summary.timestamp;
    }
  } else {
    saveInfoStr = TR(hasSave ? "career_menu_save_ready" : "career_menu_save_empty");
  }

  Gui2Caption* saveStatus =
      new Gui2Caption(windowManager, "caption_career_save_status", 2, 6, 28, 12, saveInfoStr);
  saveFrame->AddView(saveStatus);
  saveStatus->Show();

  Gui2Button* btnContinue =
      new Gui2Button(windowManager, "btn_continue", 2, 19, 28, 5,
                     TR(hasSave ? "career_menu_continue" : "career_menu_continue_empty"));
  btnContinue->sig_OnClick.connect([this](...) { GoContinueCareer(); });
  btnContinue->SetActive(hasSave);
  saveFrame->AddView(btnContinue);
  btnContinue->Show();

  Gui2Button* btnLoadSlots = new Gui2Button(windowManager, "btn_career_load_slots", 2, 25, 28, 5,
                                            TR("career_menu_load_slots"));
  btnLoadSlots->sig_OnClick.connect([this](...) {
    Properties props;
    props.Set("fromMenu", "true");
    CreatePage(e_PageID_CareerSave, props);
  });
  saveFrame->AddView(btnLoadSlots);
  btnLoadSlots->Show();

  Gui2Caption* footer = new Gui2Caption(windowManager, "caption_career_footer", 2, 32, 28, 15,
                                        TR("career_menu_footer"));
  saveFrame->AddView(footer);
  footer->Show();

  Gui2Button* btnBack = new Gui2Button(windowManager, "btn_career_menu_back", 2, 55, 28, 5,
                                       TR("career_menu_back_main"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(e_PageID_MainMenu); });
  saveFrame->AddView(btnBack);
  btnBack->Show();

  if (hasSave && !continueFailed)
    btnContinue->SetFocus();
  else
    btnOwner->SetFocus();
  this->Show();
}

CareerMenuPage::~CareerMenuPage() {}

void CareerMenuPage::Process() {
  Gui2Page::Process();
  if (!autoAdvanceTriggered && GetConfiguration()->GetBool("menu_smoke_test_career", false) &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kCareerMenuSmokeDelay_ms) {
    autoAdvanceTriggered = true;
    printf("[menu-smoke] Career mode menu reached successfully\n");
    GetMenuTask()->QuitGame();
  }
}

void CareerMenuPage::GoContinueCareer() {
  CareerDatabase::GetInstance().Initialize("user/career");
  bool loaded = false;
  if (CareerDatabase::GetInstance().HasSaveFile()) {
    if (CareerDatabase::GetInstance().GetActiveSave()) {
      std::string careerName = CareerDatabase::GetInstance().GetActiveSave()->name;
      if (!careerName.empty())
        loaded = CareerDatabase::GetInstance().LoadCareerSave(careerName);
    }
    if (!loaded)
      loaded = CareerDatabase::GetInstance().LoadCareerSave("save");
  }
  if (loaded && CareerDatabase::GetInstance().GetActiveSave()) {
    CreatePage(GetHubPageID());
    return;
  }
  Properties props;
  props.SetBool("continueFailed", true);
  CreatePage(e_PageID_CareerMenu, props);
}

void CareerMenuPage::GoCareerMode(const std::string& mode) {
  Properties props;
  props.Set("careerMode", mode);
  CreatePage(e_PageID_CareerNewGame, props);
}

void CareerMenuPage::GoMyCoach() {
  GoCareerMode("coach");
}
void CareerMenuPage::GoPlayerCareer() {
  GoCareerMode("player");
}
void CareerMenuPage::GoOwnerCareer() {
  GoCareerMode("owner_gm");
}

// ---------------------------------------------------------------------------
// CareerNewGamePage
// ---------------------------------------------------------------------------

static std::string ResolveCareerClubImage(const std::string& relativePath) {
  if (relativePath.empty())
    return "media/menu/league.png";
  std::filesystem::path p = std::filesystem::path("databases/default") / relativePath;
  if (std::filesystem::is_regular_file(p))
    return p.generic_string();
  return "media/menu/league.png";
}

CareerNewGamePage::CareerNewGamePage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  m_mode = pageData.properties ? pageData.properties->Get("careerMode", "owner_gm") : "owner_gm";

  CareerMode selectedRole = CareerMode::OWNER_GM;
  bool handsOn = true;
  DecodeCareerRole(m_mode, selectedRole, handsOn, true);
  m_mode = CareerModeKey(selectedRole);
  std::string modeLabel = TR(CareerModeLabelKey(selectedRole));

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_newgame", 4, 2.0f, 92, 3,
                                       TRF("career_new_mode_title", {modeLabel}));
  title->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  this->AddView(title);
  title->Show();

  // Left panel: single-tab Quick-Match-style selector (Competition + Club + Start)
  Gui2Frame* leftPanel = new Gui2Frame(windowManager, "frame_career_new_left", 4, 6, 40, 88, true);
  this->AddView(leftPanel);
  leftPanel->Show();

  Gui2Grid* leftGrid = new Gui2Grid(windowManager, "grid_career_new_left", 2, 2, 36, 84);

  competitionSelector = new Gui2IconSelector(windowManager, "career_iconselector_competition", 0, 0,
                                             36, 17, TR("teamselect_competition"));
  try {
    auto lres = GetDB()->Query("SELECT id, name, logo_url FROM leagues ORDER BY name");
    for (unsigned int r = 0; r < lres->data.size(); r++) {
      competitionSelector->AddEntry(lres->data.at(r).at(0), lres->data.at(r).at(1),
                                    ResolveCareerClubImage(lres->data.at(r).at(2)));
    }
  } catch (...) {
  }
  competitionSelector->Show();

  teamSelector = new Gui2IconSelector(windowManager, "career_iconselector_team", 0, 0, 36, 17,
                                      TR("teamselect_team"));

  std::string nameDefault = TR("career_mode_owner_gm");
  if (m_mode == "player")
    nameDefault = TR("career_mode_player");
  else if (m_mode == "coach")
    nameDefault = TR("career_mode_coach");

  managerNameInput =
      new Gui2EditLine(windowManager, "editline_career_mgrname", 0, 0, 36, 3.6f, nameDefault);
  managerNameInput->SetMaxLength(32);

  budgetSelectPulldown = new Gui2Pulldown(windowManager, "pulldown_career_budget", 0, 0, 36, 3.6f);
  budgetSelectPulldown->AddEntry("Orçamento: Padrão (1x)", "1");
  budgetSelectPulldown->AddEntry("Orçamento: Rico (3x)", "3");
  budgetSelectPulldown->AddEntry("Orçamento: Bilionário (10x)", "10");
  budgetSelectPulldown->SetSelected(0);
  budgetSelectPulldown->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_budgetMultiplier = std::max(1, atoi(pd->GetSelected().c_str()));
    UpdateClubCard();
  });

  Gui2Button* btnStart =
      new Gui2Button(windowManager, "btn_start_career", 0, 0, 36, 4.2f, TR("career_new_start"));
  btnStart->sig_OnClick.connect([this](...) { StartCareer(); });

  Gui2Button* btnBack = new Gui2Button(windowManager, "btn_newgame_back", 0, 0, 36, 3.6f,
                                       TR("career_new_back_modes"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerMenu); });

  competitionSelector->sig_OnClick.connect([this](...) { teamSelector->SetFocus(); });
  competitionSelector->sig_OnChange.connect([this](...) { RefreshTeamSelect(); });
  teamSelector->sig_OnClick.connect([this](...) { managerNameInput->SetFocus(); });
  teamSelector->sig_OnChange.connect([this](...) {
    m_selectedTeamID = teamSelector->GetSelectedEntryID();
    UpdateClubCard();
  });

  leftGrid->AddView(competitionSelector, 0, 0);
  leftGrid->AddView(teamSelector, 1, 0);
  leftGrid->AddView(managerNameInput, 2, 0);
  leftGrid->AddView(budgetSelectPulldown, 3, 0);
  leftGrid->AddView(btnStart, 4, 0);
  leftGrid->AddView(btnBack, 5, 0);
  leftGrid->UpdateLayout(0.4f);
  leftPanel->AddView(leftGrid);
  leftGrid->Show();

  // Right panel: Club Info Card
  Gui2Frame* rightPanel =
      new Gui2Frame(windowManager, "frame_career_new_right", 46, 6, 50, 88, true);
  this->AddView(rightPanel);
  rightPanel->Show();

  clubCrestImage = new Gui2Image(windowManager, "img_career_new_crest", 3, 4, 12, 16);
  rightPanel->AddView(clubCrestImage);
  clubCrestImage->Show();

  clubTitleCaption = new Gui2Caption(windowManager, "cap_career_new_club", 17, 6, 31, 8, "");
  clubTitleCaption->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  rightPanel->AddView(clubTitleCaption);
  clubTitleCaption->Show();

  clubStatsCaption = new Gui2Caption(windowManager, "cap_career_new_stats", 3, 24, 44, 58, "");
  clubStatsCaption->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright1));
  rightPanel->AddView(clubStatsCaption);
  clubStatsCaption->Show();

  RefreshTeamSelect();
  btnStart->SetActive(m_selectedTeamID != "0");

  competitionSelector->SetFocus();
  this->Show();
}

CareerNewGamePage::~CareerNewGamePage() {}

void CareerNewGamePage::RefreshTeamSelect() {
  if (!teamSelector)
    return;
  teamSelector->ClearEntries();
  m_selectedLeagueID = competitionSelector ? competitionSelector->GetSelectedEntryID() : "";
  bool foundTeam = false;
  try {
    std::string sql = "SELECT id, name, logo_url FROM teams WHERE league_id = " +
                      (m_selectedLeagueID.empty() ? std::string("1") : m_selectedLeagueID) +
                      " ORDER BY name";
    auto result = GetDB()->Query(sql);
    for (unsigned int r = 0; r < result->data.size(); r++) {
      std::string id = result->data.at(r).at(0);
      std::string teamName = result->data.at(r).at(1);
      std::string logoUrl = result->data.at(r).at(2);
      teamSelector->AddEntry(id, teamName, ResolveCareerClubImage(logoUrl));
      foundTeam = true;
    }
  } catch (...) {
  }
  if (!foundTeam)
    teamSelector->AddEntry("0", TR("career_new_no_teams"), "media/menu/league.png");
  teamSelector->Show();
  m_selectedTeamID = teamSelector->GetSelectedEntryID();
  if (m_selectedTeamID.empty())
    m_selectedTeamID = "0";
  UpdateClubCard();
}

void CareerNewGamePage::UpdateClubCard() {
  int teamDBID = atoi(m_selectedTeamID.c_str());
  if (teamDBID <= 0)
    return;
  std::string teamName = "Clube";
  std::string leagueName = "Liga";
  std::string logoUrl;
  try {
    auto res = GetDB()->Query(
        "SELECT teams.name, leagues.name, teams.logo_url FROM teams "
        "JOIN leagues ON teams.league_id = leagues.id WHERE teams.id = " +
        int_to_str(teamDBID));
    if (!res->data.empty()) {
      teamName = res->data.at(0).at(0);
      leagueName = res->data.at(0).at(1);
      logoUrl = res->data.at(0).at(2);
    }
  } catch (...) {
  }
  if (clubCrestImage)
    clubCrestImage->LoadImage(ResolveCareerClubImage(logoUrl));
  if (clubTitleCaption)
    clubTitleCaption->SetCaption(teamName + "\n" + leagueName);

  TeamData td(teamDBID);
  const auto& players = td.GetPlayerData();
  int sumAll = 0, cntAll = 0, sumAtt = 0, cntAtt = 0, sumMid = 0, cntMid = 0, sumDef = 0,
      cntDef = 0;
  for (const auto& pd : players) {
    const float avg = (pd->GetStat("physical_velocity") + pd->GetStat("physical_stamina") +
                       pd->GetStat("technical_ballcontrol") + pd->GetStat("technical_shortpass") +
                       pd->GetStat("technical_shot") + pd->GetStat("technical_standingtackle")) /
                      6.0f;
    const int ovr = std::clamp(static_cast<int>(avg * 100.0f), 45, 99);
    sumAll += ovr;
    cntAll++;
    const auto& roles = pd->GetRoles();
    const e_PlayerRole r = roles.empty() ? e_PlayerRole_CM : roles[0];
    if (r == e_PlayerRole_CF) {
      sumAtt += ovr;
      cntAtt++;
    } else if (r == e_PlayerRole_LM || r == e_PlayerRole_CM || r == e_PlayerRole_RM ||
               r == e_PlayerRole_AM || r == e_PlayerRole_DM) {
      sumMid += ovr;
      cntMid++;
    } else {
      sumDef += ovr;
      cntDef++;
    }
  }
  const int avgOvr = cntAll > 0 ? sumAll / cntAll : 70;
  const int attOvr = cntAtt > 0 ? sumAtt / cntAtt : avgOvr;
  const int midOvr = cntMid > 0 ? sumMid / cntMid : avgOvr;
  const int defOvr = cntDef > 0 ? sumDef / cntDef : avgOvr;

  long long baseTransfer = (m_mode == "owner_gm") ? 60000000LL : 15000000LL;
  long long baseWage = 350000LL;
  if (m_budgetMultiplier > 1) {
    baseTransfer *= m_budgetMultiplier;
    baseWage *= std::max(1, m_budgetMultiplier / 2);
  }
  const std::string objective =
      (avgOvr >= 78) ? "Título Nacional e Continental"
                     : ((avgOvr >= 72) ? "Vaga Continental (G-4)" : "Permanência / Meio de Tabela");

  if (clubStatsCaption) {
    clubStatsCaption->SetCaption(
        "OVERALL MÉDIO DO ELENCO: " + int_to_str(avgOvr) + "\n\n" + "Setores:  ATA " +
        int_to_str(attOvr) + "  |  MEI " + int_to_str(midOvr) + "  |  DEF " + int_to_str(defOvr) +
        "\n\n" + "Jogadores no Elenco: " + int_to_str(cntAll) + "\n\n" +
        "Orçamento de Transferências:\n  " + FormatCareerMoney(baseTransfer) + "\n\n" +
        "Orçamento Salarial Semanal:\n  " + FormatCareerMoney(baseWage) + "\n\n" +
        "Objetivo da Diretoria:\n  " + objective);
  }
}

static std::string RoleToCareerPos(e_PlayerRole role) {
  return GetRoleName(role);
}

static int ComputePlayerOVR(PlayerData* pd) {
  const char* statNames[] = {"physical_balance",
                             "physical_reaction",
                             "physical_acceleration",
                             "physical_velocity",
                             "physical_stamina",
                             "physical_agility",
                             "physical_shotpower",
                             "technical_standingtackle",
                             "technical_slidingtackle",
                             "technical_ballcontrol",
                             "technical_dribble",
                             "technical_shortpass",
                             "technical_highpass",
                             "technical_header",
                             "technical_shot",
                             "technical_volley",
                             "mental_calmness",
                             "mental_workrate",
                             "mental_resilience",
                             "mental_defensivepositioning",
                             "mental_offensivepositioning",
                             "mental_vision"};
  float total = 0.0f;
  int count = 0;
  for (const char* name : statNames) {
    total += pd->GetStat(name);
    count++;
  }
  return count > 0 ? static_cast<int>((total / count) * 100.0f) : 50;
}

void CareerNewGamePage::StartCareer() {
  int teamDBID = atoi(m_selectedTeamID.c_str());

  std::string teamName = TR("career_new_unknown");
  std::string leagueName = TR("career_new_unknown");
  try {
    auto result = GetDB()->Query(
        "SELECT teams.name, leagues.name FROM teams "
        "JOIN leagues ON teams.league_id = leagues.id WHERE teams.id = " +
        int_to_str(teamDBID));
    if (!result->data.empty()) {
      teamName = result->data.at(0).at(0);
      leagueName = result->data.at(0).at(1);
    }
  } catch (...) {
  }

  CareerDatabase::GetInstance().Initialize("user/career");
  CareerDatabase::GetInstance().CreateNewCareer(teamName, m_mode, managerNameInput->GetText());

  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save) {
    save->club.clubID = teamDBID;
    save->club.leagueName = leagueName;

    save->roster.clear();
    TeamData teamData(teamDBID);
    const auto& players = teamData.GetPlayerData();
    for (const auto& pd : players) {
      int ovr = ComputePlayerOVR(pd.get());
      int pot = std::min(99, ovr + static_cast<int>(random(3, 20)));
      int age = 22;
      const auto& roles = pd->GetRoles();
      std::string pos = roles.empty() ? "CM" : RoleToCareerPos(roles[0]);
      try {
        auto playerResult = GetDB()->Query("SELECT age, role FROM players WHERE id = " +
                                           int_to_str(pd->GetDatabaseID()));
        if (!playerResult->data.empty()) {
          age = atoi(playerResult->data.at(0).at(0).c_str());
          pot = std::min(99, ovr + static_cast<int>((99 - age) * 0.5));
          // The database stores Football Manager notation ("D C", "AM RLC");
          // the 3D role parser only recognises GK/DM, so map it here.
          pos = CareerCommon::PositionFromDbRole(playerResult->data.at(0).at(1));
        }
      } catch (...) {
      }

      long long value = static_cast<long long>(ovr) * static_cast<long long>(ovr) * 5000;
      long long wage = (value / 1000) + static_cast<int>(random(500, 2000));

      PlayerCareerState cp;
      cp.name = pd->GetFirstName().empty() ? pd->GetLastName()
                                           : pd->GetFirstName() + " " + pd->GetLastName();
      cp.position = pos;
      cp.preferredPosition = pos;
      cp.ovr = ovr;
      cp.pot = pot;
      cp.age = age;
      cp.value = value;
      cp.wage = wage;
      cp.databaseID = pd->GetDatabaseID();
      cp.contract.yearsRemaining = static_cast<int>(random(2, 5));
      cp.contract.wage = wage;
      save->roster.push_back(cp);
    }

    long long totalWage = 0;
    for (const auto& p : save->roster)
      totalWage += p.wage;
    save->wageBudget = totalWage * 130 / 100;
    save->transferBudget = 15000000;

    if (m_mode == "owner_gm") {
      save->mode = CareerMode::OWNER_GM;
      save->transferBudget = 60000000;
      save->wageBudget = totalWage * 150 / 100;
    }

    if (m_budgetMultiplier > 1) {
      save->transferBudget *= m_budgetMultiplier;
      save->wageBudget *= std::max(1, m_budgetMultiplier / 2);
    }
    save->club.clubName = teamName;
    save->managerOverall = 65;
    save->managerOverallTrend = 0;

    if (m_mode == "player") {
      PlayerCareerState pro;
      pro.name = managerNameInput->GetText();
      if (pro.name.empty())
        pro.name = "My Pro";
      pro.position = "CF";
      pro.preferredPosition = "CF";
      pro.ovr = 65;
      pro.pot = 92;
      pro.age = 18;
      pro.value = 1500000;
      pro.wage = 2500;
      pro.databaseID = 99999;
      pro.contract.yearsRemaining = 3;
      pro.role = ClubRole::PROSPECT;
      save->roster.push_back(pro);
      save->controlledEntityID = pro.databaseID;
    }

    // The free-agent pool was seeded before the club was known; reseed it so
    // the user's own players are excluded.
    save->freeAgents.clear();
    CareerTransfers::SeedFreeAgents(*save);

    // CreateNewCareer saved a club-less placeholder; persist the real club,
    // roster and budgets so Continue does not load an unplayable career.
    CareerDatabase::GetInstance().SaveCareerData();
    CareerDatabase::GetInstance().AutoSave();
  }

  CreatePage(GetHubPageID());
}

// ---------------------------------------------------------------------------
// CareerHubPage
// ---------------------------------------------------------------------------
CareerHubPage::CareerHubPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  auto& db = CareerDatabase::GetInstance();
  const auto* save = db.GetActiveSave();
  if (pageData.properties) {
    m_tab = std::clamp(pageData.properties->GetInt("careerTab", 0), 0, 5);
    m_newsPage = std::clamp(pageData.properties->GetInt("newsPage", 0), 0, 1);
  }

  auto* root = new Gui2Frame(windowManager, "career_shared_hub", 2, 2, 96, 96, true);
  AddView(root);
  root->Show();

  // --- 1. TOP HEADER (1970 Logo + Club Crest + Name left, Budget + Manager OVR right) ---
  auto* badge1970 = new Gui2Caption(windowManager, "hub_hdr_1970", 2, 1.4f, 6.5f, 6.2f, "1970");
  badge1970->SetTextType(e_TextType_Title);
  badge1970->SetColor(Vector3(255, 95, 165));
  root->AddView(badge1970);
  badge1970->Show();

  std::string clubLogoPath = "media/menu/league.png";
  if (save && save->club.clubID > 0) {
    try {
      auto res = GetDB()->Query("SELECT logo_url FROM teams WHERE id = " +
                                std::to_string(save->club.clubID));
      if (!res->data.empty())
        clubLogoPath = ResolveCareerClubImage(res->data.at(0).at(0));
    } catch (...) {
    }
  }
  auto* crest = new Gui2Image(windowManager, "hub_club_crest", 9.0f, 1.2f, 5.0f, 6.8f);
  crest->LoadImage(clubLogoPath);
  root->AddView(crest);
  crest->Show();

  auto* hdrTitle =
      new Gui2Caption(windowManager, "hub_hdr_title", 15.0f, 1.4f, 43, 3.4f,
                      save ? (save->name + "  |  " + save->club.leagueName) : TR("career_nosave"));
  hdrTitle->SetTextType(e_TextType_Title);
  hdrTitle->SetColor(Vector3(255, 255, 255));
  root->AddView(hdrTitle);
  hdrTitle->Show();

  auto* hdrSub = new Gui2Caption(
      windowManager, "hub_hdr_sub", 15.0f, 5.0f, 43, 2.4f,
      save ? ("Técnico: " + save->managerName + "  |  Temp. " +
              std::to_string(save->season.currentSeason) + "  •  Sem. " +
              std::to_string(std::min(save->season.currentWeek, save->season.maxWeeks)) + "/" +
              std::to_string(save->season.maxWeeks))
           : "");
  hdrSub->SetColor(Vector3(220, 240, 228));
  root->AddView(hdrSub);
  hdrSub->Show();

  auto* hdrBudget =
      new Gui2Caption(windowManager, "hub_hdr_budget", 59, 1.4f, 36, 3.0f,
                      save ? ("Orçamento: " + FormatCareerMoney(save->transferBudget)) : "");
  hdrBudget->SetColor(Vector3(255, 95, 165));
  root->AddView(hdrBudget);
  hdrBudget->Show();

  auto* hdrWage = new Gui2Caption(windowManager, "hub_hdr_wage", 59, 4.8f, 36, 2.4f,
                                  save ? ("Salários: " + FormatCareerMoney(save->wageBudget) +
                                          "  |  OVR Téc: " + std::to_string(save->managerOverall))
                                       : "");
  hdrWage->SetColor(Vector3(255, 255, 255));
  root->AddView(hdrWage);
  hdrWage->Show();

  // --- 2. HORIZONTAL 6-TAB BAR (L1/R1, FIFA 20 Card Style) ---
  const char* tabNames[6] = {"Central",    "Elenco",    "Transferências",
                             "Escritório", "Temporada", "Sistema"};
  for (int i = 0; i < 6; ++i) {
    auto* tBtn = new Gui2Button(windowManager, "hub_top_tab_" + std::to_string(i), 2.0f + i * 15.6f,
                                9.4f, 15.0f, 3.8f, tabNames[i]);
    tBtn->SetCardStyle(true);
    tBtn->SetToggleable(true);
    tBtn->SetToggled(i == m_tab);
    tBtn->sig_OnClick.connect([this, i](...) { SwitchTab(i); });
    tBtn->SetActive(save != nullptr || i == 5);
    root->AddView(tBtn);
    tBtn->Show();
  }

  m_feedback = new Gui2Caption(windowManager, "hub_feedback", 2, 92, 92, 2.2f, "");
  root->AddView(m_feedback);
  m_feedback->Show();

  if (!save) {
    auto* empty = new Gui2Caption(windowManager, "hub_empty", 4, 25, 88, 6, TR("career_nosave"));
    root->AddView(empty);
    empty->Show();
    auto* backBtn = new Gui2Button(windowManager, "hub_back_modes", 30, 40, 36, 4.5f,
                                   TR("career_menu_back_modes"));
    backBtn->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerMenu); });
    root->AddView(backBtn);
    backBtn->Show();
    backBtn->SetFocus();
    Show();
    return;
  }

  // --- 3. MAIN LEFT/CENTER PANEL (~61% width) ---
  auto* mainPanel = new Gui2Frame(windowManager, "hub_main_panel", 2, 14.5f, 59, 65.5f, true);
  root->AddView(mainPanel);
  mainPanel->Show();

  // Spotlight News Card (Top half of mainPanel)
  auto* newsBox = new Gui2Frame(windowManager, "hub_news_box", 1.5f, 1.5f, 56, 25, true);
  mainPanel->AddView(newsBox);
  newsBox->Show();

  const int leaguePos = CareerSim::LeaguePosition(*save);
  std::string hl1 =
      save->pendingJobOffer.active
          ? ("PROPOSTA OFICIAL: " + save->pendingJobOffer.clubName + "!")
          : (save->name + " se prepara para a Rodada " + std::to_string(save->season.currentWeek));
  std::string body1 =
      save->pendingJobOffer.active
          ? ("O clube " + save->pendingJobOffer.clubName + " (" + save->pendingJobOffer.leagueName +
             ") enviou proposta oficial para " + save->managerName +
             "! Orçamento: " + FormatCareerMoney(save->pendingJobOffer.transferBudget) + ".")
          : ("Campanha atual: " + std::to_string(save->seasonWins) + "V - " +
             std::to_string(save->seasonDraws) + "E - " + std::to_string(save->seasonLosses) +
             "D | Posição: " + std::to_string(leaguePos) + "º.\n" + "Copa Nacional: " +
             save->season.nationalCupStatus + " | Continental: " + save->season.intlCupStatus);

  std::string hl2 = "Boletim do Departamento de Futebol & Finanças";
  std::string body2 = "Overall do Técnico: " + std::to_string(save->managerOverall) +
                      " | Confiança da Diretoria: " + std::to_string(save->boardConfidence) +
                      "%.\n" + "Janela de Transferências: " +
                      std::string(save->season.transferWindowOpen ? "ABERTA" : "FECHADA") +
                      " | Elenco: " + std::to_string(save->roster.size()) + " atletas.";

  m_newsHeadline = new Gui2Caption(windowManager, "hub_news_hl", 1.5f, 1.2f, 44, 3.2f,
                                   m_newsPage == 0 ? hl1 : hl2);
  m_newsHeadline->SetColor(Vector3(245, 210, 75));
  newsBox->AddView(m_newsHeadline);
  m_newsHeadline->Show();

  m_newsPageBadge = new Gui2Caption(windowManager, "hub_news_badge", 47, 1.2f, 7.5f, 2.8f,
                                    m_newsPage == 0 ? "[1] 2" : "1 [2]");
  m_newsPageBadge->SetColor(Vector3(120, 200, 255));
  newsBox->AddView(m_newsPageBadge);
  m_newsPageBadge->Show();

  m_newsBody = new Gui2Text(windowManager, "hub_news_body", 1.5f, 5.5f, 53, 18, 2.2f, 58,
                            m_newsPage == 0 ? body1 : body2);
  m_newsBody->SetSize(53, 18);
  newsBox->AddView(m_newsBody);
  m_newsBody->Show();

  // Tab Actions Grid (Bottom half of mainPanel)
  auto* actions = new Gui2Grid(windowManager, "hub_actions", 1.5f, 28.0f, 56, 36);
  mainPanel->AddView(actions);
  int actRow = 0;
  Gui2Button* primaryBtn = nullptr;
  auto addAct = [&](const std::string& id, const std::string& label,
                    const std::function<void()>& fn, bool /*highlight*/ = false) {
    auto* b = new Gui2Button(windowManager, id, 0, 0, 54, 4.6f, label);
    b->SetCardStyle(true);
    b->sig_OnClick.connect([fn](...) { fn(); });
    actions->AddView(b, actRow++, 0);
    if (!primaryBtn)
      primaryBtn = b;
    return b;
  };

  int unreadCount = 0;
  for (const auto& item : save->inbox) {
    if (!item.read)
      unreadCount++;
  }
  const std::string inboxLabel =
      "Caixa de Mensagens (" + std::to_string(unreadCount) + " não lidas)";

  if (m_tab == 0) {
    addAct("act_adv_time", "Avançar o tempo (Calendário)", [this] { AdvanceTime(); }, true);
    addAct("act_play_next",
           db.CanAdvanceSeason() ? "Revisar & Avançar Temporada" : "Ir para Próxima Partida",
           [this] { GoMatchday(); });
    addAct("act_inbox", inboxLabel, [this] { ShowInboxDialog(); }, unreadCount > 0);
    if (save->pendingJobOffer.active) {
      addAct(
          "act_job_offer", "VER PROPOSTA DE CLUBE: " + save->pendingJobOffer.clubName + " [NOVA!]",
          [this] { ShowJobOfferDialog(); }, true);
    }
    addAct("act_toggle_news", "Alternar Notícia (1 / 2)", [this] { ToggleNewsPage(); });
  } else if (m_tab == 1) {
    addAct(
        "act_squad", "Elenco, Cansaço & Empréstimos",
        [this] { CreatePage(e_PageID_CareerSquadRoster); }, true);
    addAct("act_train", "Treino & Recuperação", [this] { CreatePage(e_PageID_CareerTraining); });
    addAct("act_strat", "Estratégia & Tática", [this] { CreatePage(e_PageID_CareerStrategy); });
    addAct("act_youth", "Base de Jovens (Olheiro)",
           [this] { CreatePage(e_PageID_CareerYouthAcademy); });
  } else if (m_tab == 2) {
    addAct(
        "act_tm", "Pesquisa de Jogadores (FIFA 15)",
        [this] { CreatePage(e_PageID_CareerTransferMarket); }, true);
    addAct("act_bids", "Central de Transferências (Propostas)",
           [this] { CreatePage(e_PageID_CareerTransferBids); });
    addAct("act_fa", "Agentes Livres", [this] { CreatePage(e_PageID_CareerFreeAgency); });
    if (save->pendingJobOffer.active) {
      addAct(
          "act_neg_job", "Proposta de Emprego: " + save->pendingJobOffer.clubName + " [NOVA!]",
          [this] { ShowJobOfferDialog(); }, true);
    }
  } else if (m_tab == 3) {
    addAct("act_office_inbox", inboxLabel, [this] { ShowInboxDialog(); }, true);
    addAct("act_fin", "Finanças & Orçamento", [this] { CreatePage(e_PageID_OwnerFinances); });
    addAct("act_stad", "Estádio & Upgrades", [this] { CreatePage(e_PageID_OwnerStadium); });
    addAct("act_spons", "Patrocinadores", [this] { CreatePage(e_PageID_OwnerSponsors); });
    addAct("act_board", "Diretoria & Objetivos", [this] { CreatePage(e_PageID_OwnerBoardRoom); });
  } else if (m_tab == 4) {
    addAct(
        "act_comp_hub", "Hub de Competições (Ligas & Copas)",
        [this] { CreatePage(e_PageID_CareerStandings); }, true);
    addAct("act_cal", "Calendário Completo da Temporada",
           [this] { CreatePage(e_PageID_CareerCalendar); });
    addAct("act_season", "Sala de Troféus & Revisão de Temporada",
           [this] { CreatePage(e_PageID_CareerSeason); });
  } else {
    addAct(
        "act_save", "Salvar / Carregar Carreira",
        [this] {
          Properties props;
          props.Set("fromMenu", "false");
          CreatePage(e_PageID_CareerSave, props);
        },
        true);
    addAct("act_settings", "Configurações & Controles", [this] { CreatePage(e_PageID_Settings); });
    addAct("act_exit", "Sair para Menu Principal da Carreira", [this] {
      CareerDatabase::GetInstance().SaveCareerData();
      CareerDatabase::GetInstance().AutoSave();
      CreatePage(e_PageID_CareerMenu);
    });
  }
  actions->SetMaxVisibleRows(5);
  actions->UpdateLayout(0.4f, 0.4f, 0.25f, 0.25f);
  actions->Show();

  // --- 4. RIGHT SIDEBAR (~35% width, 3 stacked FIFA 20 cards) ---
  auto* rightPanel =
      new Gui2Frame(windowManager, "hub_right_panel", 62.5f, 14.5f, 33.5f, 65.5f, false);
  root->AddView(rightPanel);
  rightPanel->Show();

  // Block 1: Status do Técnico (Overall + Condição arrow)
  auto* statusBox = new Gui2Frame(windowManager, "hub_status_box", 0, 0, 33.5f, 20.5f, true);
  rightPanel->AddView(statusBox);
  statusBox->Show();

  auto* stHdr =
      new Gui2Caption(windowManager, "hub_st_hdr", 1.5f, 1.0f, 30, 3.0f, "STATUS DO TÉCNICO");
  stHdr->SetTextType(e_TextType_Title);
  stHdr->SetColor(Vector3(255, 95, 165));
  statusBox->AddView(stHdr);
  stHdr->Show();

  auto* stOvr =
      new Gui2Caption(windowManager, "hub_st_ovr", 1.5f, 5.2f, 30, 2.8f,
                      "Overall Técnico: " + std::to_string(save->managerOverall) + " / 99");
  stOvr->SetColor(Vector3(255, 255, 255));
  statusBox->AddView(stOvr);
  stOvr->Show();

  auto* stConf =
      new Gui2Caption(windowManager, "hub_st_conf", 1.5f, 9.0f, 30, 2.6f,
                      "Confiança Diretoria: " + std::to_string(save->boardConfidence) + "%");
  stConf->SetColor(Vector3(210, 235, 220));
  statusBox->AddView(stConf);
  stConf->Show();

  const char* trendStr =
      (save->managerOverallTrend > 0)
          ? "Condição: ▲ Em Alta"
          : ((save->managerOverallTrend < 0) ? "Condição: ▼ Em Baixa" : "Condição: ► Estável");
  const Vector3 trendCol =
      (save->managerOverallTrend > 0)
          ? Vector3(90, 230, 125)
          : ((save->managerOverallTrend < 0) ? Vector3(235, 75, 75) : Vector3(245, 210, 75));
  auto* stTrend = new Gui2Caption(windowManager, "hub_st_trend", 1.5f, 13.5f, 30, 2.8f, trendStr);
  stTrend->SetColor(trendCol);
  statusBox->AddView(stTrend);
  stTrend->Show();

  // Block 2: Partida de hoje
  auto* matchBox = new Gui2Frame(windowManager, "hub_match_box", 0, 21.5f, 33.5f, 20.5f, true);
  rightPanel->AddView(matchBox);
  matchBox->Show();

  auto* mHdr = new Gui2Caption(windowManager, "hub_m_hdr", 1.5f, 1.0f, 30, 3.0f, "PARTIDA DE HOJE");
  mHdr->SetTextType(e_TextType_Title);
  mHdr->SetColor(Vector3(255, 95, 165));
  matchBox->AddView(mHdr);
  mHdr->Show();

  std::string nextOpp = "-";
  const auto standings = CareerSim::GenerateLeagueStandings(*save);
  for (const auto& s : standings) {
    if (!s.isUserTeam && !s.name.empty()) {
      nextOpp = s.name;
      break;
    }
  }
  auto* mRound = new Gui2Caption(
      windowManager, "hub_m_round", 1.5f, 5.2f, 30, 2.6f,
      db.CanAdvanceSeason()
          ? "Fim da Temporada"
          : ("Rodada " + std::to_string(save->season.currentWeek) + " • " + save->club.leagueName));
  mRound->SetColor(Vector3(255, 255, 255));
  matchBox->AddView(mRound);
  mRound->Show();

  auto* mOpp =
      new Gui2Caption(windowManager, "hub_m_opp", 1.5f, 9.0f, 30, 2.6f, "Adversário: " + nextOpp);
  mOpp->SetColor(Vector3(210, 235, 220));
  matchBox->AddView(mOpp);
  mOpp->Show();

  auto* mPos = new Gui2Caption(windowManager, "hub_m_pos", 1.5f, 13.0f, 30, 2.8f,
                               "Posição na Tabela: " + std::to_string(leaguePos) + "º");
  mPos->SetColor(Vector3(255, 195, 225));
  matchBox->AddView(mPos);
  mPos->Show();

  // Block 3: Mini-Calendário
  auto* calBox = new Gui2Frame(windowManager, "hub_cal_box", 0, 43.0f, 33.5f, 22.5f, true);
  rightPanel->AddView(calBox);
  calBox->Show();

  const char* months[] = {"Agosto",    "Setembro", "Outubro", "Novembro", "Dezembro", "Janeiro",
                          "Fevereiro", "Março",    "Abril",   "Maio",     "Junho",    "Julho"};
  const int mIdx =
      std::clamp(((save->season.currentWeek - 1) * 12) / std::max(1, save->season.maxWeeks), 0, 11);
  auto* cHdr = new Gui2Caption(windowManager, "hub_c_hdr", 1.5f, 1.0f, 30, 2.6f,
                               "CALENDÁRIO — " + std::string(months[mIdx]) + " (Sem " +
                                   std::to_string(save->season.currentWeek) + ")");
  cHdr->SetColor(Vector3(90, 200, 255));
  calBox->AddView(cHdr);
  cHdr->Show();

  const std::string offerMarker = save->pendingJobOffer.active ? " [M]" : "";
  const std::string winMarker = save->season.transferWindowOpen ? " [J]" : "";
  auto* cGrid = new Gui2Caption(windowManager, "hub_c_grid", 1.5f, 5.0f, 30, 9.0f,
                                "D   S   T   Q   Q   S   S\n"
                                "•   •   " +
                                    std::string(save->pendingJobOffer.active ? "[M]" : "•") +
                                    "   •   •   [P]  •\n"
                                    "[P] Jogo" +
                                    offerMarker + winMarker);
  calBox->AddView(cGrid);
  cGrid->Show();

  auto* btnCal = new Gui2Button(windowManager, "hub_btn_cal", 1.5f, 16.5f, 30.5f, 4.2f,
                                "Abrir Calendário Completo");
  btnCal->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerCalendar); });
  calBox->AddView(btnCal);
  btnCal->Show();

  // --- 5. BOTTOM NEWS TICKER & CONTROLS LEGEND ---
  auto* ticker = new Gui2Frame(windowManager, "hub_ticker_box", 2, 81.0f, 94, 4.8f, true);
  root->AddView(ticker);
  ticker->Show();

  std::string tickerMsg = "Últimas: " + save->name + " ocupa a " + std::to_string(leaguePos) +
                          "ª posição • " +
                          (save->season.transferWindowOpen ? "Janela de transferências ABERTA!"
                                                           : "Janela de transferências fechada") +
                          (save->pendingJobOffer.active
                               ? (" • PROPOSTA RECEBIDA DE " + save->pendingJobOffer.clubName + "!")
                               : "");
  auto* tickerCap =
      new Gui2Caption(windowManager, "hub_ticker_cap", 1.5f, 1.0f, 91, 2.8f, tickerMsg);
  tickerCap->SetColor(Vector3(245, 210, 75));
  ticker->AddView(tickerCap);
  tickerCap->Show();

  auto* legend = new Gui2Caption(windowManager, "hub_controls_legend", 2, 87.2f, 94, 2.8f,
                                 "X Confirmar   |   O Voltar   |   L1 / R1 Trocar Aba   |   "
                                 "Analógico Dir. / Botão: Alterar Notícia");
  legend->SetColor(Vector3(190, 210, 235));
  root->AddView(legend);
  legend->Show();

  if (primaryBtn)
    primaryBtn->SetFocus();
  Show();
}

CareerHubPage::~CareerHubPage() {}

void CareerHubPage::ProcessJoystickEvent(JoystickEvent* event) {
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
      if (l1) {
        SwitchTab((m_tab + 5) % 6);
        return;
      }
      if (r1) {
        SwitchTab((m_tab + 1) % 6);
        return;
      }
    }
  }
  Gui2Page::ProcessJoystickEvent(event);
}

void CareerHubPage::SwitchTab(int tabIndex) {
  Properties props;
  props.Set("careerTab", std::to_string(std::clamp(tabIndex, 0, 5)));
  props.Set("newsPage", std::to_string(m_newsPage));
  CreatePage(e_PageID_CareerHub, props);
}

void CareerHubPage::ToggleNewsPage() {
  Properties props;
  props.Set("careerTab", std::to_string(m_tab));
  props.Set("newsPage", std::to_string(1 - m_newsPage));
  CreatePage(e_PageID_CareerHub, props);
}

void CareerHubPage::AdvanceTime() {
  auto& db = CareerDatabase::GetInstance();
  CareerSave* save = db.GetActiveSave();
  if (!save)
    return;

  if (save->pendingJobOffer.active) {
    ShowJobOfferDialog();
    return;
  }

  // 1) Recover fitness for advancing a calendar day
  CareerSim::RecoverFitnessForRestDays(*save, 1);

  // 2) Process pending transfer bids and stop if any bid exists
  int pendingBids = 0;
  for (const auto& b : db.GetActiveBids()) {
    if (b.status == BidStatus::PENDING)
      pendingBids++;
  }
  if (pendingBids > 0) {
    db.ProcessPendingBids();
    db.SaveCareerData();
    CreatePage(e_PageID_CareerTransferBids);
    return;
  }

  // 3) Generate a Manager Job Offer scaled by save->managerOverall (higher chance mid/late season)
  const int w = save->season.currentWeek;
  const int chance = (w >= 17 && w <= 22 || w >= save->season.maxWeeks - 3) ? 40 : 18;
  if (static_cast<int>(random(1, 100)) <= chance) {
    try {
      int minOvr = 55;
      int maxOvr = 74;
      if (save->managerOverall >= 82) {
        minOvr = 78;
        maxOvr = 99;
      } else if (save->managerOverall >= 70) {
        minOvr = 72;
        maxOvr = 81;
      }
      auto res = GetDB()->Query(
          "SELECT t.id, t.name, l.name, t.logo_url FROM teams t "
          "JOIN leagues l ON t.league_id = l.id WHERE t.id != " +
          std::to_string(save->club.clubID) + " ORDER BY RANDOM() LIMIT 24");
      for (unsigned int r = 0; r < res->data.size(); r++) {
        int candID = atoi(res->data.at(r).at(0).c_str());
        TeamData td(candID);
        const auto& pds = td.GetPlayerData();
        int sum = 0;
        for (const auto& pd : pds) {
          sum +=
              static_cast<int>((pd->GetStat("physical_velocity") + pd->GetStat("technical_shot") +
                                pd->GetStat("technical_shortpass")) *
                               100.0f / 3.0f);
        }
        int avg = pds.empty() ? 70 : std::clamp(sum / static_cast<int>(pds.size()), 50, 95);
        if (avg >= minOvr && avg <= maxOvr) {
          save->pendingJobOffer.active = true;
          save->pendingJobOffer.clubID = candID;
          save->pendingJobOffer.clubName = res->data.at(r).at(1);
          save->pendingJobOffer.leagueName = res->data.at(r).at(2);
          save->pendingJobOffer.logoUrl = res->data.at(r).at(3);
          save->pendingJobOffer.avgOvr = avg;
          save->pendingJobOffer.transferBudget =
              static_cast<long long>(avg) * static_cast<long long>(avg) * 12000LL;
          save->pendingJobOffer.wageBudget = save->pendingJobOffer.transferBudget / 40;
          db.SaveCareerData();
          ShowJobOfferDialog();
          return;
        }
      }
    } catch (...) {
    }
  }

  db.SaveCareerData();
  GoMatchday();
}

void CareerHubPage::ShowJobOfferDialog() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save || !save->pendingJobOffer.active)
    return;
  const auto& off = save->pendingJobOffer;

  auto* dialog = new Gui2Dialog(windowManager, "hub_job_offer_dialog", 14, 14, 72, 72,
                                "PROPOSTA OFICIAL DE CONTRATO (TÉCNICO)");
  this->AddView(dialog);
  dialog->Show();

  auto* crest = new Gui2Image(windowManager, "job_offer_crest", 3, 7, 10, 14);
  crest->LoadImage(ResolveCareerClubImage(off.logoUrl));
  dialog->AddView(crest);
  crest->Show();

  std::string body = "O clube " + off.clubName + " (" + off.leagueName +
                     ") convida você para assumir o comando!\n\n" +
                     "Overall Médio do Elenco: " + std::to_string(off.avgOvr) + "\n" +
                     "Orçamento de Transferências: " + FormatCareerMoney(off.transferBudget) +
                     "\n" + "Orçamento Salarial Semanal: " + FormatCareerMoney(off.wageBudget) +
                     "\n\n" + "Seu Overall Atual de Técnico (" +
                     std::to_string(save->managerOverall) +
                     ") e seu histórico serão mantidos ao trocar de clube.";
  auto* textView = new Gui2Text(windowManager, "job_offer_body", 15, 7, 54, 34, 2.3f, 52, body);
  textView->SetSize(54, 34);
  dialog->AddView(textView);
  textView->Show();

  auto* btnAccept =
      new Gui2Button(windowManager, "btn_job_accept", 6, 52, 28, 4.5f, "Aceitar Cargo");
  btnAccept->SetColor(Vector3(90, 220, 125));
  btnAccept->sig_OnClick.connect([this, dialog](...) {
    dialog->Exit();
    delete dialog;
    AcceptJobOffer();
  });
  dialog->AddView(btnAccept);
  btnAccept->Show();

  auto* btnDecline =
      new Gui2Button(windowManager, "btn_job_decline", 38, 52, 28, 4.5f, "Recusar Proposta");
  btnDecline->SetColor(Vector3(235, 85, 85));
  btnDecline->sig_OnClick.connect([this, dialog](...) {
    dialog->Exit();
    delete dialog;
    DeclineJobOffer();
  });
  dialog->AddView(btnDecline);
  btnDecline->Show();
  btnAccept->SetFocus();
}

void CareerHubPage::ShowInboxDialog() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save)
    return;

  auto* dialog = new Gui2Dialog(windowManager, "hub_inbox_list_dialog", 10, 10, 80, 80,
                                "CENTRAL DE MENSAGENS DO CLUBE");
  this->AddView(dialog);
  dialog->Show();

  std::string body;
  int shown = 0;
  for (int i = static_cast<int>(save->inbox.size()) - 1; i >= 0 && shown < 8; --i) {
    auto& item = save->inbox[i];
    body += (item.read ? "  " : "* [NOVA] ") + item.subject + "\n  " + item.body + "\n\n";
    item.read = true;
    shown++;
  }
  if (body.empty()) {
    body =
        "Nenhuma notificação registrada ainda. Avance no calendário para receber relatórios, "
        "lesões, suspensões, propostas de transferência e ofertas de clubes.";
  }
  CareerDatabase::GetInstance().SaveCareerData();

  auto* textView = new Gui2Text(windowManager, "inbox_list_body", 3, 7, 74, 54, 2.1f, 70, body);
  textView->SetSize(74, 54);
  dialog->AddView(textView);
  textView->Show();

  auto* btnClose = new Gui2Button(windowManager, "btn_inbox_close", 26, 66, 28, 4.2f, "Fechar");
  btnClose->sig_OnClick.connect([this, dialog](...) {
    dialog->Exit();
    delete dialog;
    SwitchTab(m_tab);
  });
  dialog->AddView(btnClose);
  btnClose->Show();
  btnClose->SetFocus();
}

void CareerHubPage::AcceptJobOffer() {
  auto& db = CareerDatabase::GetInstance();
  CareerSave* save = db.GetActiveSave();
  if (!save || !save->pendingJobOffer.active)
    return;

  const auto off = save->pendingJobOffer;
  save->club.clubID = off.clubID;
  save->club.clubName = off.clubName;
  save->club.leagueName = off.leagueName;
  save->name = off.clubName;
  save->transferBudget = off.transferBudget;
  save->wageBudget = off.wageBudget;
  save->pendingJobOffer = CareerSave::JobOffer{};

  // Rebuild roster from the new club's database squad while keeping managerOverall & history
  save->roster.clear();
  TeamData teamData(off.clubID);
  for (const auto& pd : teamData.GetPlayerData()) {
    PlayerCareerState cp;
    cp.name = pd->GetFirstName().empty() ? pd->GetLastName()
                                         : pd->GetFirstName() + " " + pd->GetLastName();
    cp.position = pd->GetRoleName();
    cp.preferredPosition = cp.position;
    cp.ovr = pd->GetOverallRating();
    cp.pot = std::min(99, cp.ovr + 6);
    cp.age = 24;
    cp.value = static_cast<long long>(cp.ovr) * static_cast<long long>(cp.ovr) * 5000LL;
    cp.wage = std::max(1000LL, cp.value / 1000LL);
    cp.databaseID = pd->GetDatabaseID();
    cp.contract.yearsRemaining = 3;
    cp.contract.wage = cp.wage;
    save->roster.push_back(cp);
  }
  save->leagueTable.clear();
  save->seasonWins = 0;
  save->seasonDraws = 0;
  save->seasonLosses = 0;
  save->seasonGoalsFor = 0;
  save->seasonGoalsAgainst = 0;
  save->seasonForm.clear();
  save->season.nationalCupEliminated = false;
  save->season.nationalCupStatus = "Na Disputa";
  save->season.intlCupEliminated = false;
  save->season.intlCupStatus = "Fase de Grupos";

  db.SaveCareerData();
  db.AutoSave();
  SwitchTab(0);
}

void CareerHubPage::DeclineJobOffer() {
  auto& db = CareerDatabase::GetInstance();
  CareerSave* save = db.GetActiveSave();
  if (save) {
    save->pendingJobOffer = CareerSave::JobOffer{};
    db.SaveCareerData();
  }
  SwitchTab(m_tab);
}

void CareerHubPage::OpenSection(CareerHubSection section) {
  Properties props;
  props.Set("careerSection", std::to_string(static_cast<int>(section)));
  props.Set("focusCareerTab", "true");
  CreatePage(e_PageID_CareerHub, props);
}

void CareerHubPage::OpenTool(CareerHubAction action) {
  auto& db = CareerDatabase::GetInstance();
  auto* save = db.GetActiveSave();
  if (!save)
    return;
  const auto tools = CareerHubTools(*save, m_section);
  if (std::none_of(tools.begin(), tools.end(),
                   [&](const CareerHubTool& t) { return t.action == action; }))
    return;
  using A = CareerHubAction;
  int page = -1;
  switch (action) {
    case A::SQUAD:
      page = e_PageID_CareerSquadRoster;
      break;
    case A::STRATEGY:
      page = e_PageID_CareerStrategy;
      break;
    case A::TRAINING:
      page = e_PageID_CareerTraining;
      break;
    case A::TRANSFERS:
      page = e_PageID_CareerTransferMarket;
      break;
    case A::FREE_AGENTS:
      page = e_PageID_CareerFreeAgency;
      break;
    case A::YOUTH:
      page = e_PageID_CareerYouthAcademy;
      break;
    case A::FINANCES:
      page = e_PageID_OwnerFinances;
      break;
    case A::STADIUM:
      page = e_PageID_OwnerStadium;
      break;
    case A::STAFF:
      page = e_PageID_OwnerStaff;
      break;
    case A::SPONSORS:
      page = e_PageID_OwnerSponsors;
      break;
    case A::BOARD:
      page = e_PageID_OwnerBoardRoom;
      break;
    case A::PRESS:
      page = e_PageID_CareerPressConference;
      break;
    case A::STANDINGS:
      page = e_PageID_CareerStandings;
      break;
    case A::CALENDAR:
      page = e_PageID_CareerCalendar;
      break;
    case A::SEASON:
      page = e_PageID_CareerSeason;
      break;
    case A::EXPANSION:
      page = e_PageID_CareerLeagueExpansion;
      break;
    case A::CUSTOM:
      page = e_PageID_CareerCustomLeague;
      break;
    case A::RESPONSIBILITIES:
      if (db.SetHandsOnManagement(!save->handsOnManagement))
        OpenSection(m_section);
      else
        m_feedback->SetCaption(TR("career_save_retry"));
      return;
    case A::REQUEST_TRANSFER:
      if (const auto* player = ControlledCareerPlayer(*save)) {
        if (db.ToggleTransferList(player->name))
          OpenSection(m_section);
        else
          m_feedback->SetCaption(TR("career_save_retry"));
      }
      return;
  }
  if (page >= 0)
    CreatePage(page);
}

void CareerHubPage::OpenInboxItem(size_t index) {
  auto& db = CareerDatabase::GetInstance();
  auto* save = db.GetActiveSave();
  if (!save || index >= save->inbox.size())
    return;
  const auto item = save->inbox[index];
  // The list shows the newest message first.
  const int row = static_cast<int>(save->inbox.size() - 1 - index);
  auto* dialog = new Gui2Dialog(windowManager, "hub_inbox_dialog", 16, 20, 68, 60, item.subject);
  auto* body = new Gui2Text(windowManager, "hub_message_body", 0, 0, 60, 35, 2.2f, 60, item.body);
  dialog->AddContent(body);
  auto* close = dialog->AddSingleButton(TR("career_close"));
  auto dismiss = [this, dialog, row](...) {
    dialog->Exit();
    delete dialog;
    if (m_messages)
      if (auto* message = m_messages->FindView(row, 0))
        message->SetFocus();
  };
  dialog->sig_OnPositive.connect(dismiss);
  dialog->sig_OnNegative.connect(dismiss);
  AddView(dialog);
  dialog->Show();
  close->SetFocus();
  if (!item.read) {
    save->inbox[index].read = true;
    if (!db.SaveCareerData()) {
      save->inbox[index].read = false;
      m_feedback->SetCaption(TR("career_inbox_save_failed"));
    } else {
      m_feedback->SetCaption("");
      if (m_messages)
        if (auto* message = dynamic_cast<Gui2Button*>(m_messages->FindView(row, 0)))
          message->SetCaption(item.subject);
      if (m_unreadSummary) {
        const auto unread = std::count_if(save->inbox.begin(), save->inbox.end(),
                                          [](const auto& message) { return !message.read; });
        m_unreadSummary->ClearText();
        m_unreadSummary->AddText(TRF("career_hub_unread", {std::to_string(unread)}));
        m_unreadSummary->SetSize(56, 6);
      }
    }
  }
}

void CareerHubPage::GoMatchday() {
  CreatePage(CareerDatabase::GetInstance().CanAdvanceSeason() ? e_PageID_CareerSeason
                                                              : e_PageID_CareerMatchday);
}

// ---------------------------------------------------------------------------
// CareerTransferMarketPage
// ---------------------------------------------------------------------------

static long long ComputeDynamicMarketValue(int ovr, int age, int pot) {
  double base = static_cast<double>(ovr) * static_cast<double>(ovr) * 5500.0;
  if (ovr >= 82)
    base *= 1.8;
  double ageFactor = 1.0;
  if (age <= 21)
    ageFactor = 1.45 + std::max(0, pot - ovr) * 0.04;
  else if (age <= 25)
    ageFactor = 1.25 + std::max(0, pot - ovr) * 0.02;
  else if (age <= 29)
    ageFactor = 1.0;
  else if (age <= 32)
    ageFactor = 0.72;
  else
    ageFactor = 0.45;
  return std::max(150000LL, static_cast<long long>(base * ageFactor));
}

CareerTransferMarketPage::CareerTransferMarketPage(Gui2WindowManager* windowManager,
                                                   const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  if (pageData.properties) {
    m_filterLeagueID = pageData.properties->Get("leagueID", "0");
    m_filterTeamID = pageData.properties->Get("teamID", "0");
    m_filterPos = pageData.properties->Get("pos", "ALL");
    m_filterMinOvr = pageData.properties->GetInt("minOvr", 0);
    m_filterAgeBucket = pageData.properties->GetInt("ageBucket", 0);
    m_filterName = pageData.properties->Get("name", "");
  }

  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_tm", 2, 2, 96, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  CareerDatabase::GetInstance().PopulateTransferMarket();

  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  std::string budgetStr = save ? TRF("career_tm_budget", {FormatCareerMoney(save->transferBudget)})
                               : TR("career_nosave");

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_tm_title", 2, 1.5f, 45, 3,
                                       "PESQUISA DE JOGADORES (MERCADO GLOBAL)");
  title->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  bgPanel->AddView(title);
  title->Show();

  const bool windowOpen = !save || save->season.transferWindowOpen;
  Gui2Caption* budget =
      new Gui2Caption(windowManager, "caption_tm_budget", 48, 1.5f, 46, 3,
                      budgetStr + "  |  Janela: " + (windowOpen ? "ABERTA" : "FECHADA"));
  budget->SetColor(windowOpen ? Vector3(90, 220, 125) : Vector3(235, 85, 85));
  bgPanel->AddView(budget);
  budget->Show();

  // FIFA 15 Filter Bar (Row 1: League, Club, Pos | Row 2: Min OVR, Age, Name + Search)
  auto* pdLeague = new Gui2Pulldown(windowManager, "tm_filter_league", 2, 5.2f, 29, 3.2f);
  pdLeague->AddEntry("Liga: Todas", "0");
  try {
    auto lr = GetDB()->Query("SELECT id, name FROM leagues ORDER BY name");
    for (unsigned int r = 0; r < lr->data.size(); r++) {
      pdLeague->AddEntry("Liga: " + lr->data.at(r).at(1), lr->data.at(r).at(0));
    }
  } catch (...) {
  }
  pdLeague->SetSelectedByName(m_filterLeagueID);
  pdLeague->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_filterLeagueID = pd->GetSelected();
    m_filterTeamID = "0";
    ReloadMarket();
  });
  bgPanel->AddView(pdLeague);
  pdLeague->Show();

  auto* pdTeam = new Gui2Pulldown(windowManager, "tm_filter_team", 32, 5.2f, 30, 3.2f);
  pdTeam->AddEntry("Clube: Todos", "0");
  try {
    std::string tsql = "SELECT id, name FROM teams ";
    if (m_filterLeagueID != "0")
      tsql += "WHERE league_id = " + m_filterLeagueID + " ";
    tsql += "ORDER BY name LIMIT 120";
    auto tr = GetDB()->Query(tsql);
    for (unsigned int r = 0; r < tr->data.size(); r++) {
      pdTeam->AddEntry("Clube: " + tr->data.at(r).at(1), tr->data.at(r).at(0));
    }
  } catch (...) {
  }
  pdTeam->SetSelectedByName(m_filterTeamID);
  pdTeam->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_filterTeamID = pd->GetSelected();
    ReloadMarket();
  });
  bgPanel->AddView(pdTeam);
  pdTeam->Show();

  auto* pdPos = new Gui2Pulldown(windowManager, "tm_filter_pos", 63, 5.2f, 31, 3.2f);
  pdPos->AddEntry("Posição: Todas", "ALL");
  pdPos->AddEntry("Goleiro (GK)", "GK");
  pdPos->AddEntry("Defesa (D)", "D");
  pdPos->AddEntry("Meio-Campo (M)", "M");
  pdPos->AddEntry("Ataque (F)", "F");
  pdPos->SetSelectedByName(m_filterPos);
  pdPos->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_filterPos = pd->GetSelected();
    ReloadMarket();
  });
  bgPanel->AddView(pdPos);
  pdPos->Show();

  auto* pdOvr = new Gui2Pulldown(windowManager, "tm_filter_ovr", 2, 9.2f, 22, 3.2f);
  pdOvr->AddEntry("OVR: Todos", "0");
  pdOvr->AddEntry("OVR: 65+", "65");
  pdOvr->AddEntry("OVR: 72+", "72");
  pdOvr->AddEntry("OVR: 78+", "78");
  pdOvr->AddEntry("OVR: 83+", "83");
  pdOvr->SetSelectedByName(std::to_string(m_filterMinOvr));
  pdOvr->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_filterMinOvr = atoi(pd->GetSelected().c_str());
    ReloadMarket();
  });
  bgPanel->AddView(pdOvr);
  pdOvr->Show();

  auto* pdAge = new Gui2Pulldown(windowManager, "tm_filter_age", 25, 9.2f, 22, 3.2f);
  pdAge->AddEntry("Idade: Todas", "0");
  pdAge->AddEntry("Jovens (16-21)", "1");
  pdAge->AddEntry("Auge (22-27)", "2");
  pdAge->AddEntry("Experientes (28-31)", "3");
  pdAge->AddEntry("Veteranos (32+)", "4");
  pdAge->SetSelectedByName(std::to_string(m_filterAgeBucket));
  pdAge->sig_OnChange.connect([this](Gui2Pulldown* pd) {
    m_filterAgeBucket = atoi(pd->GetSelected().c_str());
    ReloadMarket();
  });
  bgPanel->AddView(pdAge);
  pdAge->Show();

  m_nameInput = new Gui2EditLine(windowManager, "tm_filter_name", 48, 9.2f, 28, 3.2f, m_filterName);
  m_nameInput->SetMaxLength(24);
  bgPanel->AddView(m_nameInput);
  m_nameInput->Show();

  auto* btnSearch = new Gui2Button(windowManager, "btn_tm_search", 77, 9.2f, 17, 3.2f, "Pesquisar");
  btnSearch->SetColor(Vector3(90, 220, 125));
  btnSearch->sig_OnClick.connect([this](...) {
    m_filterName = m_nameInput ? m_nameInput->GetText() : "";
    ReloadMarket();
  });
  bgPanel->AddView(btnSearch);
  btnSearch->Show();

  struct MarketRowData {
    std::string name, club, clubLogo, pos;
    int age, ovr, pot;
    long long value, asking, wage;
  };
  std::vector<MarketRowData> results;
  try {
    std::string sql =
        "SELECT p.first_name || ' ' || p.last_name, t.name, t.logo_url, p.role, p.age, "
        "(p.physical_velocity + p.physical_stamina + p.technical_ballcontrol + "
        "p.technical_shortpass + p.technical_shot + p.technical_standingtackle) / 6.0 "
        "FROM players p JOIN teams t ON p.team_id = t.id WHERE t.id != " +
        std::to_string(save ? save->club.clubID : 0) + " ";
    if (m_filterLeagueID != "0")
      sql += "AND t.league_id = " + m_filterLeagueID + " ";
    if (m_filterTeamID != "0")
      sql += "AND t.id = " + m_filterTeamID + " ";
    if (m_filterPos == "GK")
      sql += "AND p.role LIKE '%GK%' ";
    else if (m_filterPos == "D")
      sql += "AND p.role LIKE 'D%' ";
    else if (m_filterPos == "M")
      sql += "AND (p.role LIKE '%M%' AND p.role NOT LIKE '%GK%') ";
    else if (m_filterPos == "F")
      sql += "AND (p.role LIKE '%F%' OR p.role LIKE '%ST%' OR p.role LIKE '%W%') ";
    if (m_filterAgeBucket == 1)
      sql += "AND p.age BETWEEN 16 AND 21 ";
    else if (m_filterAgeBucket == 2)
      sql += "AND p.age BETWEEN 22 AND 27 ";
    else if (m_filterAgeBucket == 3)
      sql += "AND p.age BETWEEN 28 AND 31 ";
    else if (m_filterAgeBucket == 4)
      sql += "AND p.age >= 32 ";
    if (!m_filterName.empty()) {
      std::string safeName = m_filterName;
      safeName.erase(std::remove(safeName.begin(), safeName.end(), '\''), safeName.end());
      sql += "AND (p.first_name || ' ' || p.last_name) LIKE '%" + safeName + "%' ";
    }
    sql += "ORDER BY 6 DESC LIMIT 60";
    auto qr = GetDB()->Query(sql);
    for (unsigned int r = 0; r < qr->data.size(); r++) {
      int ovr = std::clamp(static_cast<int>(atof(qr->data.at(r).at(5).c_str()) * 100.0), 45, 99);
      if (ovr < m_filterMinOvr)
        continue;
      int age = std::max(16, atoi(qr->data.at(r).at(4).c_str()));
      int pot = std::min(99, ovr + std::max(0, (27 - age) * 2));
      long long val = ComputeDynamicMarketValue(ovr, age, pot);
      long long ask = val * 115 / 100;
      long long wage = std::max(1500LL, val / 750LL);
      results.push_back({qr->data.at(r).at(0), qr->data.at(r).at(1), qr->data.at(r).at(2),
                         CareerCommon::PositionFromDbRole(qr->data.at(r).at(3)), age, ovr, pot, val,
                         ask, wage});
    }
  } catch (...) {
  }

  using Align = Gui2Table::Align;
  auto* table = new Gui2Table(windowManager, "table_tm", 2, 13.5f,
                              {{"Jogador", 24, Align::Left},
                               {"Clube", 18, Align::Left},
                               {"Pos", 6, Align::Center},
                               {"Id", 5, Align::Center},
                               {"OVR", 6, Align::Center},
                               {"POT", 6, Align::Center},
                               {"Valor Mercado", 14, Align::Right},
                               {"Pedida", 13, Align::Right}},
                              3.6f, 15);
  for (const auto& t : results) {
    Gui2Table::Row row;
    row.cells = {t.name,
                 t.club,
                 t.pos,
                 std::to_string(t.age),
                 std::to_string(t.ovr),
                 std::to_string(t.pot),
                 FormatCareerMoney(t.value),
                 FormatCareerMoney(t.asking)};
    if (save && t.asking + CareerTransfers::AgentFeeFor(t.asking) <= save->transferBudget) {
      row.hasZone = true;
      row.zoneColor = Vector3(80, 200, 110);
    }
    table->AddRow(row);
  }
  table->SetSelectable(windowOpen && !results.empty());
  table->sig_OnActivate.connect([this, results, windowOpen](int index) {
    if (!windowOpen || index < 0 || index >= static_cast<int>(results.size()))
      return;
    const auto& t = results[index];
    Properties props;
    props.Set("playerName", t.name);
    props.Set("clubName", t.club);
    props.Set("clubLogo", t.clubLogo);
    props.Set("pos", t.pos);
    props.Set("ovr", std::to_string(t.ovr));
    props.Set("pot", std::to_string(t.pot));
    props.Set("age", std::to_string(t.age));
    props.Set("marketValue", std::to_string(t.value));
    props.Set("askingPrice", std::to_string(t.asking));
    props.Set("playerWage", std::to_string(t.wage));
    CreatePage(e_PageID_CareerTransferBidDetail, props);
  });
  if (!results.empty()) {
    table->Build();
    bgPanel->AddView(table);
    table->Show();
  } else {
    Gui2Caption* empty =
        new Gui2Caption(windowManager, "caption_tm_empty", 4, 24, 86, 4, TR("career_tm_empty"));
    bgPanel->AddView(empty);
    empty->Show();
  }

  Gui2Button* btnBids =
      new Gui2Button(windowManager, "btn_tm_mybids", 2, 88, 28, 3.6f, TR("career_tm_mybids"));
  btnBids->SetCardStyle(true);
  btnBids->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerTransferBids); });
  bgPanel->AddView(btnBids);
  btnBids->Show();

  Gui2Button* btnProcess =
      new Gui2Button(windowManager, "btn_tm_process", 33, 88, 28, 3.6f, TR("career_tm_process"));
  btnProcess->SetCardStyle(true);
  btnProcess->sig_OnClick.connect([this](...) {
    CareerDatabase::GetInstance().ProcessPendingBids();
    CreatePage(e_PageID_CareerTransferBids);
  });
  bgPanel->AddView(btnProcess);
  btnProcess->Show();

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_tm_back", 64, 88, 28, 3.6f, TR("career_back_hub"));
  btnBack->SetCardStyle(true);
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  bgPanel->AddView(btnBack);
  btnBack->Show();
  if (!results.empty())
    table->SetFocus();
  else
    btnSearch->SetFocus();

  this->Show();
}

CareerTransferMarketPage::~CareerTransferMarketPage() {}

void CareerTransferMarketPage::ReloadMarket() {
  Properties props;
  props.Set("leagueID", m_filterLeagueID);
  props.Set("teamID", m_filterTeamID);
  props.Set("pos", m_filterPos);
  props.Set("minOvr", std::to_string(m_filterMinOvr));
  props.Set("ageBucket", std::to_string(m_filterAgeBucket));
  props.Set("name", m_filterName);
  CreatePage(e_PageID_CareerTransferMarket, props);
}

// ---------------------------------------------------------------------------
// CareerTransferBidsPage
// ---------------------------------------------------------------------------

CareerTransferBidsPage::CareerTransferBidsPage(Gui2WindowManager* windowManager,
                                               const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_bids", 0, 0, 100, 100, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_bids_title", 6, 3, 82, 3, TR("career_bids_title"));
  bgPanel->AddView(title);
  title->Show();

  auto& bids = CareerDatabase::GetInstance().GetActiveBids();
  Gui2Table* firstActionTable = nullptr;
  if (bids.empty()) {
    Gui2Caption* info = new Gui2Caption(windowManager, "caption_bids_empty", 10, 20, 80, 4,
                                        TR("career_bids_empty"));
    bgPanel->AddView(info);
    info->Show();
  } else {
    using Align = Gui2Table::Align;
    auto* table = new Gui2Table(windowManager, "table_bids", 6, 10.5f,
                                {{TR("career_col_name"), 30, Align::Left},
                                 {TR("career_col_bid"), 16, Align::Right},
                                 {TR("career_col_wage"), 13, Align::Right},
                                 {TR("career_col_contract"), 11, Align::Center},
                                 {TR("career_col_status"), 18, Align::Center}},
                                3.6f, 16);
    std::vector<std::string> names;
    std::vector<BidStatus> statuses;
    for (const auto& b : bids) {
      Gui2Table::Row row;
      row.cells = {b.playerName, FormatCareerMoney(b.bidAmount), FormatCareerMoney(b.offeredWage),
                   CareerCommon::FormatYears(b.contractYears),
                   CareerDatabase::GetInstance().GetBidStatusString(b.status)};
      row.hasZone = true;
      row.zoneColor = b.status == BidStatus::ACCEPTED  ? Vector3(80, 200, 110)
                      : b.status == BidStatus::PENDING ? Vector3(230, 190, 40)
                                                       : Vector3(225, 70, 70);
      table->AddRow(row);
      names.push_back(b.playerName);
      statuses.push_back(b.status);
      if (!firstActionTable && (b.status == BidStatus::ACCEPTED || b.status == BidStatus::PENDING))
        firstActionTable = table;
    }
    // Accepted bids complete the transfer; pending ones are raised.
    table->SetSelectable(true);
    table->sig_OnActivate.connect([this, names, statuses](int index) {
      if (index < 0 || index >= static_cast<int>(names.size()))
        return;
      if (statuses[index] == BidStatus::ACCEPTED) {
        CareerDatabase::GetInstance().CompleteTransfer(names[index]);
        CreatePage(e_PageID_CareerTransferBids);
      } else if (statuses[index] == BidStatus::PENDING) {
        NegotiateBid(names[index]);
      }
    });
    table->Build();
    bgPanel->AddView(table);
    table->Show();
  }

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_bids_back", 21, 88, 28, 3.6f, TR("career_back_market"));
  btnBack->SetCardStyle(true);
  btnBack->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerTransferMarket); });
  bgPanel->AddView(btnBack);
  btnBack->Show();

  Gui2Button* btnHub =
      new Gui2Button(windowManager, "btn_bids_hub", 51, 88, 28, 3.6f, TR("career_back_hub"));
  btnHub->SetCardStyle(true);
  btnHub->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  bgPanel->AddView(btnHub);
  btnHub->Show();
  if (firstActionTable)
    firstActionTable->SetFocus();
  else
    btnBack->SetFocus();

  this->Show();
}

CareerTransferBidsPage::~CareerTransferBidsPage() {}

void CareerTransferBidsPage::NegotiateBid(const std::string& playerName) {
  auto& bids = CareerDatabase::GetInstance().GetActiveBids();
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  for (auto& b : bids) {
    if (b.playerName == playerName && b.status == BidStatus::PENDING) {
      if (save)
        CareerTransfers::ImprovePendingBid(b, save->transferBudget);
      break;
    }
  }
  CreatePage(e_PageID_CareerTransferBids);
}

// ---------------------------------------------------------------------------
// CareerTransferBidDetailPage
// ---------------------------------------------------------------------------

CareerTransferBidDetailPage::CareerTransferBidDetailPage(Gui2WindowManager* windowManager,
                                                         const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_biddtl", 2, 2, 96, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  m_playerName = pageData.properties ? pageData.properties->Get("playerName", "") : "";
  m_clubName = pageData.properties ? pageData.properties->Get("clubName", "Clube") : "Clube";
  m_clubLogo = pageData.properties ? pageData.properties->Get("clubLogo", "") : "";
  m_pos = pageData.properties ? pageData.properties->Get("pos", "CM") : "CM";
  m_ovr = pageData.properties ? pageData.properties->GetInt("ovr", 72) : 72;
  m_pot = pageData.properties ? pageData.properties->GetInt("pot", 78) : 78;
  m_age = pageData.properties ? pageData.properties->GetInt("age", 24) : 24;
  m_marketValue =
      pageData.properties ? atoll(pageData.properties->Get("marketValue", "0").c_str()) : 0;
  m_askingPrice =
      pageData.properties ? atoll(pageData.properties->Get("askingPrice", "0").c_str()) : 0;
  m_playerWage =
      pageData.properties ? atoll(pageData.properties->Get("playerWage", "0").c_str()) : 0;

  if (m_askingPrice <= 0) {
    auto targets = CareerDatabase::GetInstance().GetTransferTargets();
    for (const auto& t : targets) {
      if (t.name == m_playerName) {
        m_pos = t.preferredPosition;
        m_ovr = t.overallRating;
        m_pot = t.potentialRating;
        m_age = t.age;
        m_marketValue = t.value;
        m_askingPrice = t.askingPrice;
        m_playerWage = t.wage;
        break;
      }
    }
  }
  if (m_marketValue <= 0)
    m_marketValue = ComputeDynamicMarketValue(m_ovr, m_age, m_pot);
  if (m_askingPrice <= 0)
    m_askingPrice = m_marketValue * 115 / 100;
  if (m_playerWage <= 0)
    m_playerWage = std::max(1500LL, m_marketValue / 750LL);

  // Register player in CareerDatabase transfer targets so PlaceBid works for any DB player
  TransferTarget reg;
  reg.name = m_playerName;
  reg.preferredPosition = m_pos;
  reg.overallRating = m_ovr;
  reg.potentialRating = m_pot;
  reg.age = m_age;
  reg.value = m_marketValue;
  reg.askingPrice = m_askingPrice;
  reg.wage = static_cast<int>(m_playerWage);
  CareerDatabase::GetInstance().RegisterTransferTarget(reg);

  m_offerAmount = m_askingPrice;
  m_offerWage = std::max(1000LL, m_playerWage);
  m_offerYears = 3;
  m_releaseClause = m_offerAmount * 2;
  m_goalBonus = std::max(500LL, m_offerWage / 5);

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_detail_title", 3, 1.5f, 90, 3,
                                       "PROPOSTA OFICIAL DE TRANSFERÊNCIA — " + m_playerName);
  title->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  bgPanel->AddView(title);
  title->Show();

  // --- LEFT PAGE: INFO DO JOGADOR ---
  Gui2Frame* leftPage =
      new Gui2Frame(windowManager, "frame_book_left", 2.5f, 5.5f, 44.5f, 78, true);
  bgPanel->AddView(leftPage);
  leftPage->Show();

  Gui2Caption* leftHdr =
      new Gui2Caption(windowManager, "cap_left_hdr", 2, 1.5f, 40, 2.8f, "INFO DO JOGADOR");
  leftHdr->SetColor(Vector3(245, 210, 75));
  leftPage->AddView(leftHdr);
  leftHdr->Show();

  Gui2Image* clubCrest = new Gui2Image(windowManager, "img_book_crest", 2, 5.5f, 8.5f, 11.0f);
  clubCrest->LoadImage(ResolveCareerClubImage(m_clubLogo));
  leftPage->AddView(clubCrest);
  clubCrest->Show();

  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  m_bookSummaryCaption =
      new Gui2Caption(windowManager, "cap_book_summary", 12, 5.5f, 31, 13,
                      "Time Interessado: " + (save ? save->name : "Meu Clube") + "\n" +
                          "Clube Atual: " + m_clubName + "\n" + "Tipo: Compra Definitiva\n" +
                          "Valor Proposto: " + FormatCareerMoney(m_offerAmount));
  leftPage->AddView(m_bookSummaryCaption);
  m_bookSummaryCaption->Show();

  // Highlighted Player Card (FIFA 15 style)
  Gui2Frame* playerCard = new Gui2Frame(windowManager, "frame_player_card", 2, 22, 40.5f, 48, true);
  leftPage->AddView(playerCard);
  playerCard->Show();

  Gui2Caption* cardOvr = new Gui2Caption(windowManager, "cap_card_ovr", 2, 2.0f, 36, 5.5f,
                                         "GER " + std::to_string(m_ovr) + "   |   POS " + m_pos +
                                             "   |   POT " + std::to_string(m_pot));
  cardOvr->SetColor(Vector3(255, 110, 175));
  playerCard->AddView(cardOvr);
  cardOvr->Show();

  Gui2Caption* cardStats =
      new Gui2Caption(windowManager, "cap_card_stats", 2, 9.5f, 36, 34,
                      "Nome: " + m_playerName + "\n" + "Clube: " + m_clubName + "\n" +
                          "Idade: " + std::to_string(m_age) + " anos\n" +
                          "Valor de Mercado: " + FormatCareerMoney(m_marketValue) + "\n" +
                          "Pedida do Clube: " + FormatCareerMoney(m_askingPrice) + "\n" +
                          "Salário Atual: " + FormatCareerMoney(m_playerWage) + "/sem\n\n" +
                          "Forma: Excelente   |   Moral: Alta");
  playerCard->AddView(cardStats);
  cardStats->Show();

  // --- RIGHT PAGE: PROPOSTA ---
  Gui2Frame* rightPage =
      new Gui2Frame(windowManager, "frame_book_right", 49.0f, 5.5f, 44.5f, 78, true);
  bgPanel->AddView(rightPage);
  rightPage->Show();

  Gui2Caption* rightHdr =
      new Gui2Caption(windowManager, "cap_right_hdr", 2, 1.5f, 40, 2.8f, "PROPOSTA & CONTRATO");
  rightHdr->SetColor(Vector3(90, 220, 125));
  rightPage->AddView(rightHdr);
  rightHdr->Show();

  m_draftCaption = new Gui2Caption(windowManager, "cap_contract_draft", 2, 5.5f, 40.5f, 22, "");
  m_draftCaption->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  rightPage->AddView(m_draftCaption);
  m_draftCaption->Show();
  UpdateDraftLabels();

  Gui2Grid* grid = new Gui2Grid(windowManager, "grid_detail", 2, 30, 40.5f, 38);

  auto* btnValMinus =
      new Gui2Button(windowManager, "btn_val_minus", 0, 0, 19.5f, 3.2f, "Valor -10%");
  btnValMinus->SetCardStyle(true);
  btnValMinus->sig_OnClick.connect([this](...) {
    m_offerAmount = std::max(100000LL, m_offerAmount * 90 / 100);
    m_releaseClause = m_offerAmount * 2;
    UpdateDraftLabels();
  });
  grid->AddView(btnValMinus, 0, 0);

  auto* btnValPlus = new Gui2Button(windowManager, "btn_val_plus", 0, 0, 19.5f, 3.2f, "Valor +10%");
  btnValPlus->SetCardStyle(true);
  btnValPlus->sig_OnClick.connect([this](...) {
    m_offerAmount = m_offerAmount * 110 / 100;
    m_releaseClause = m_offerAmount * 2;
    UpdateDraftLabels();
  });
  grid->AddView(btnValPlus, 0, 1);

  auto* btnWageMinus =
      new Gui2Button(windowManager, "btn_wage_minus", 0, 0, 19.5f, 3.2f, "Salário -10%");
  btnWageMinus->SetCardStyle(true);
  btnWageMinus->sig_OnClick.connect([this](...) {
    m_offerWage = std::max(500LL, m_offerWage * 90 / 100);
    m_goalBonus = std::max(500LL, m_offerWage / 5);
    UpdateDraftLabels();
  });
  grid->AddView(btnWageMinus, 1, 0);

  auto* btnWagePlus =
      new Gui2Button(windowManager, "btn_wage_plus", 0, 0, 19.5f, 3.2f, "Salário +10%");
  btnWagePlus->SetCardStyle(true);
  btnWagePlus->sig_OnClick.connect([this](...) {
    m_offerWage = m_offerWage * 110 / 100;
    m_goalBonus = std::max(500LL, m_offerWage / 5);
    UpdateDraftLabels();
  });
  grid->AddView(btnWagePlus, 1, 1);

  auto* btnYearsMinus =
      new Gui2Button(windowManager, "btn_yrs_minus", 0, 0, 19.5f, 3.2f, "Duração -1 Ano");
  btnYearsMinus->SetCardStyle(true);
  btnYearsMinus->sig_OnClick.connect([this](...) {
    m_offerYears = std::max(1, m_offerYears - 1);
    UpdateDraftLabels();
  });
  grid->AddView(btnYearsMinus, 2, 0);

  auto* btnYearsPlus =
      new Gui2Button(windowManager, "btn_yrs_plus", 0, 0, 19.5f, 3.2f, "Duração +1 Ano");
  btnYearsPlus->SetCardStyle(true);
  btnYearsPlus->sig_OnClick.connect([this](...) {
    m_offerYears = std::min(5, m_offerYears + 1);
    UpdateDraftLabels();
  });
  grid->AddView(btnYearsPlus, 2, 1);

  Gui2Button* bidSubmit =
      new Gui2Button(windowManager, "btn_bid_submit", 0, 0, 19.5f, 3.8f, "ENVIAR OFERTA");
  bidSubmit->SetCardStyle(true);
  bidSubmit->SetToggleable(true);
  bidSubmit->SetToggled(true);
  bidSubmit->sig_OnClick.connect([this](...) { PlaceBidForPlayer(m_offerAmount); });
  grid->AddView(bidSubmit, 3, 0);

  Gui2Button* bidMatchAsk =
      new Gui2Button(windowManager, "btn_bid_ask", 0, 0, 19.5f, 3.8f, "Aceitar Pedida");
  bidMatchAsk->SetCardStyle(true);
  bidMatchAsk->sig_OnClick.connect([this](...) {
    m_offerAmount = m_askingPrice;
    PlaceBidForPlayer(m_offerAmount);
  });
  grid->AddView(bidMatchAsk, 3, 1);

  grid->UpdateLayout(0.4f, 0.4f, 0.25f, 0.25f);
  rightPage->AddView(grid);
  grid->Show();

  Gui2Caption* sigCap = new Gui2Caption(
      windowManager, "cap_book_sigs", 2, 70, 40.5f, 5,
      "Assinaturas:  Gerente Futebol  ___________________   |   Manager  ___________________");
  rightPage->AddView(sigCap);
  sigCap->Show();

  Gui2Button* btnBack = new Gui2Button(windowManager, "btn_detail_back", 26, 86, 44, 3.8f,
                                       "Esperar / Recusar e Voltar");
  btnBack->SetCardStyle(true);
  btnBack->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerTransferMarket); });
  bgPanel->AddView(btnBack);
  btnBack->Show();
  bidSubmit->SetFocus();

  this->Show();
}

CareerTransferBidDetailPage::~CareerTransferBidDetailPage() {}

void CareerTransferBidDetailPage::UpdateDraftLabels() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (m_bookSummaryCaption) {
    m_bookSummaryCaption->SetCaption("Time Interessado: " + (save ? save->name : "Meu Clube") +
                                     "\n" + "Clube Atual: " + m_clubName + "\n" +
                                     "Tipo: Compra Definitiva\n" +
                                     "Valor Proposto: " + FormatCareerMoney(m_offerAmount));
  }
  if (!m_draftCaption)
    return;
  const long long agentFee = CareerTransfers::AgentFeeFor(m_offerAmount);
  const long long totalWithFee = m_offerAmount + agentFee;
  const long long remTransfer = save ? std::max(0LL, save->transferBudget - totalWithFee) : 0;
  const long long remWage = save ? std::max(0LL, save->wageBudget - m_offerWage) : 0;
  std::string text =
      "Comentário do Gerente: Analise o valor e salários antes de enviar.\n\n"
      "Oferta: " +
      FormatCareerMoney(m_offerAmount) + "  |  Salário: " + FormatCareerMoney(m_offerWage) +
      "/sem\n" + "Duração: " + std::to_string(m_offerYears) +
      " ano(s)  |  Multa: " + FormatCareerMoney(m_releaseClause) + "\n" +
      "Orçamento Transf. Restante: " + FormatCareerMoney(remTransfer) + "\n" +
      "Orçamento Salário Restante: " + FormatCareerMoney(remWage);
  m_draftCaption->SetCaption(text);
}

void CareerTransferBidDetailPage::PlaceBidForPlayer(long long amount) {
  TransferBid bid = CareerDatabase::GetInstance().PlaceBid(
      m_playerName, amount, static_cast<int>(m_offerWage > 0 ? m_offerWage : m_playerWage),
      std::clamp(m_offerYears, 1, 5));
  if (bid.status == BidStatus::REJECTED) {
    // PlaceBid only refuses a bid the budget cannot cover.
    Gui2Caption* warn = new Gui2Caption(windowManager, "caption_bid_warn", 10, 78, 80, 3,
                                        TR("career_bid_rejected"));
    this->AddView(warn);
    warn->Show();
  } else {
    CreatePage(e_PageID_CareerTransferBids);
  }
}

// ---------------------------------------------------------------------------
// CareerPressConferencePage
// ---------------------------------------------------------------------------

CareerPressConferencePage::CareerPressConferencePage(Gui2WindowManager* windowManager,
                                                     const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_press", 4, 2, 92, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  auto addText = [&](const char* id, float y, float height, const std::string& value) {
    auto* text = new Gui2Text(windowManager, id, 4, y, 84, height, 2.4f, 65, value);
    text->SetSize(84, height);
    bgPanel->AddView(text);
    text->Show();
  };
  addText("caption_pressconf", 3, 5, TR("career_media_title"));
  addText("caption_pc_question", 13, 16, TR("career_media_question"));
  addText("caption_pc_answer_hint", 31, 8, TR("career_media_hint"));
  auto* btnPositive =
      new Gui2Button(windowManager, "btn_pc_positive", 0, 0, 76, 6, TR("career_media_positive"));
  auto* btnNeutral =
      new Gui2Button(windowManager, "btn_pc_neutral", 0, 0, 76, 6, TR("career_media_neutral"));
  auto* btnNegative =
      new Gui2Button(windowManager, "btn_pc_negative", 0, 0, 76, 6, TR("career_media_negative"));
  btnPositive->sig_OnClick.connect([this](...) { SelectAnswer(0); });
  btnNeutral->sig_OnClick.connect([this](...) { SelectAnswer(1); });
  btnNegative->sig_OnClick.connect([this](...) { SelectAnswer(2); });

  Gui2Grid* grid = new Gui2Grid(windowManager, "pc_grid", 6, 43, 76, 42);
  grid->AddView(btnPositive, 0, 0);
  grid->AddView(btnNeutral, 1, 0);
  grid->AddView(btnNegative, 2, 0);
  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_pc_back", 0, 0, 76, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  grid->AddView(btnBack, 3, 0);
  grid->UpdateLayout(0.5f, 0.5f, 0.25f, 0.25f);

  bgPanel->AddView(grid);
  grid->Show();

  btnPositive->SetFocus();
  this->Show();
}

CareerPressConferencePage::~CareerPressConferencePage() {}

void CareerPressConferencePage::SelectAnswer(int answerIndex) {
  int delta = m_reputationDeltas[answerIndex];
  CareerDatabase::GetInstance().AddEvent("press_conference",
                                         delta > 0   ? TR("career_event_press_pos")
                                         : delta < 0 ? TR("career_event_press_neg")
                                                     : TR("career_event_press_neutral"),
                                         delta, false);
  if (delta > 0) {
    CareerDatabase::GetInstance().ModifyBoardConfidence(1);
  } else if (delta < 0) {
    CareerDatabase::GetInstance().ModifyBoardConfidence(-2);
  }
  CreatePage(GetHubPageID());
}

// ---------------------------------------------------------------------------
// CareerLeagueExpansionPage
// ---------------------------------------------------------------------------

CareerLeagueExpansionPage::CareerLeagueExpansionPage(Gui2WindowManager* windowManager,
                                                     const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_exp", 4, 2, 92, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title = new Gui2Caption(windowManager, "caption_leagueexp", 6, 3, 82, 3,
                                       TR("career_leagueexp_title"));
  bgPanel->AddView(title);
  title->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (activeSave) {
    std::string currentConfig =
        TRF("career_leagueexp_status",
            {std::to_string(activeSave->leagueSettings.divisions.size()),
             activeSave->leagueSettings.enabled ? TR("career_enabled") : TR("career_disabled")});
    Gui2Caption* statusLine =
        new Gui2Caption(windowManager, "caption_leagueexp_status", 6, 8, 82, 2, currentConfig);
    bgPanel->AddView(statusLine);
    statusLine->Show();
  }

  Gui2Frame* infoFrame = new Gui2Frame(windowManager, "frame_exp_info", 6, 12, 84, 16, true);
  Gui2Caption* infoBody = new Gui2Caption(windowManager, "caption_leagueexp_body", 2, 2, 80, 12,
                                          TR("career_leagueexp_body"));
  infoFrame->AddView(infoBody);
  infoBody->Show();
  bgPanel->AddView(infoFrame);
  infoFrame->Show();

  Gui2Grid* grid = new Gui2Grid(windowManager, "leagueexp_grid", 10, 32, 76, 40);
  Gui2Button* btnEnable = new Gui2Button(windowManager, "btn_leagueexp_enable", 0, 0, 34, 5,
                                         TR("career_leagueexp_enable"));
  Gui2Button* btnDisable = new Gui2Button(windowManager, "btn_leagueexp_disable", 0, 0, 34, 5,
                                          TR("career_leagueexp_disable"));
  Gui2Button* btnAddDiv = new Gui2Button(windowManager, "btn_leagueexp_adddiv", 0, 0, 34, 5,
                                         TR("career_leagueexp_adddiv"));

  btnEnable->sig_OnClick.connect([this](...) { EnableRelegation(); });
  btnDisable->sig_OnClick.connect([this](...) { DisableRelegation(); });
  btnAddDiv->sig_OnClick.connect([this](...) { AddDivision(); });

  grid->AddView(btnEnable, 0, 0);
  grid->AddView(btnDisable, 0, 1);
  grid->AddView(btnAddDiv, 1, 0);
  grid->UpdateLayout(0.5);

  bgPanel->AddView(grid);
  grid->Show();

  if (activeSave && activeSave->leagueSettings.enabled) {
    Gui2Frame* divFrame = new Gui2Frame(windowManager, "frame_exp_divs", 6, 60, 84, 18, true);
    Gui2Caption* divTitle = new Gui2Caption(windowManager, "caption_exp_divlist", 2, 1, 80, 2,
                                            TR("career_leagueexp_divisions"));
    divFrame->AddView(divTitle);
    divTitle->Show();
    int divY = 4;
    for (int i = 0; i < static_cast<int>(activeSave->leagueSettings.divisions.size()); i++) {
      const auto& div = activeSave->leagueSettings.divisions[i];
      std::string divLine =
          TRF("career_leagueexp_divline",
              {std::to_string(i + 1), div.name, std::to_string(div.numTeams),
               std::to_string(div.promotionSpots), std::to_string(div.relegationSpots)});
      Gui2Caption* divCap = new Gui2Caption(windowManager, "caption_exp_div_" + std::to_string(i),
                                            2, divY, 80, 2, divLine);
      divFrame->AddView(divCap);
      divCap->Show();
      divY += 2;
    }
    bgPanel->AddView(divFrame);
    divFrame->Show();
  }

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_exp_back", 30, 88, 30, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  bgPanel->AddView(btnBack);
  btnBack->Show();

  btnEnable->SetFocus();
  this->Show();
}

CareerLeagueExpansionPage::~CareerLeagueExpansionPage() {}
void CareerLeagueExpansionPage::EnableRelegation() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save && CanManageClub(*save)) {
    save->leagueSettings.enabled = true;
    if (save->leagueSettings.divisions.empty()) {
      save->leagueSettings.divisions.push_back({"Premier Division", 20, 3, 3, 0});
      save->leagueSettings.divisions.push_back({"Second Division", 20, 3, 3, 0});
    }
    CareerDatabase::GetInstance().SaveCareerData();
  }
  CreatePage(e_PageID_CareerLeagueExpansion);
}
void CareerLeagueExpansionPage::DisableRelegation() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save && CanManageClub(*save)) {
    save->leagueSettings.enabled = false;
    CareerDatabase::GetInstance().SaveCareerData();
  }
  CreatePage(e_PageID_CareerLeagueExpansion);
}
void CareerLeagueExpansionPage::AddDivision() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save && CanManageClub(*save)) {
    int divNum = static_cast<int>(save->leagueSettings.divisions.size()) + 1;
    save->leagueSettings.divisions.push_back({"Division " + std::to_string(divNum), 20, 3, 3, 0});
    save->leagueSettings.enabled = true;
    CareerDatabase::GetInstance().SaveCareerData();
  }
  CreatePage(e_PageID_CareerLeagueExpansion);
}

// ---------------------------------------------------------------------------
// CareerCustomLeaguePage
// ---------------------------------------------------------------------------

CareerCustomLeaguePage::CareerCustomLeaguePage(Gui2WindowManager* windowManager,
                                               const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_cust", 4, 2, 92, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title = new Gui2Caption(windowManager, "caption_customleague", 6, 3, 82, 3,
                                       TR("career_customleague_title"));
  bgPanel->AddView(title);
  title->Show();

  Gui2Frame* infoFrame = new Gui2Frame(windowManager, "frame_cust_info", 6, 10, 84, 18, true);
  Gui2Caption* infoBody = new Gui2Caption(windowManager, "caption_customleague_body", 2, 2, 80, 14,
                                          TR("career_customleague_body"));
  infoFrame->AddView(infoBody);
  infoBody->Show();
  bgPanel->AddView(infoFrame);
  infoFrame->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (activeSave) {
    Gui2Caption* current = new Gui2Caption(
        windowManager, "caption_cust_current", 6, 32, 82, 3,
        TRF("career_customleague_current",
            {activeSave->customLeague.leagueName.empty() ? TR("career_default_league")
                                                         : activeSave->customLeague.leagueName,
             std::to_string(activeSave->customLeague.numDivisions)}));
    bgPanel->AddView(current);
    current->Show();
  }

  Gui2Grid* grid = new Gui2Grid(windowManager, "cust_grid", 12, 40, 72, 30);
  Gui2Button* btnCreate = new Gui2Button(windowManager, "btn_customleague_create", 0, 0, 34, 5,
                                         TR("career_customleague_create"));
  Gui2Button* btnReset = new Gui2Button(windowManager, "btn_customleague_reset", 0, 0, 34, 5,
                                        TR("career_customleague_reset"));
  btnCreate->sig_OnClick.connect([this](...) { CreateCustomLeague(); });
  btnReset->sig_OnClick.connect([this](...) {
    CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
    if (save && CanManageClub(*save)) {
      save->customLeague = CustomLeagueConfig();
      CareerDatabase::GetInstance().SaveCareerData();
    }
    CreatePage(e_PageID_CareerCustomLeague);
  });
  grid->AddView(btnCreate, 0, 0);
  grid->AddView(btnReset, 0, 1);
  grid->UpdateLayout(0.5);
  bgPanel->AddView(grid);
  grid->Show();

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_cust_back", 30, 88, 30, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  bgPanel->AddView(btnBack);
  btnBack->Show();

  btnCreate->SetFocus();

  this->Show();
}

CareerCustomLeaguePage::~CareerCustomLeaguePage() {}
void CareerCustomLeaguePage::CreateCustomLeague() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save && CanManageClub(*save)) {
    save->customLeague.leagueName = TR("career_custom_league_name");
    save->customLeague.numDivisions = 2;
    CareerDatabase::GetInstance().SaveCareerData();
  }
  CreatePage(e_PageID_CareerCustomLeague);
}

// ---------------------------------------------------------------------------
// CareerFreeAgencyPage
// ---------------------------------------------------------------------------

CareerFreeAgencyPage::CareerFreeAgencyPage(Gui2WindowManager* windowManager,
                                           const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_fa", 5, 0, 90, 100, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_freeagency", 10, 5, 80, 3, TR("career_fa_title"));
  this->AddView(title);
  title->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  Gui2Button* firstRecruitButton = nullptr;
  if (activeSave) {
    Gui2Caption* summary =
        new Gui2Caption(windowManager, "caption_fa_summary", 10, 10, 80, 3,
                        TRF("career_fa_summary", {FormatCareerMoney(activeSave->wageBudget),
                                                  std::to_string(activeSave->roster.size())}));
    this->AddView(summary);
    summary->Show();

    Gui2Grid* grid = new Gui2Grid(windowManager, "fa_grid", 10, 16, 80, 64);
    int row = 0;
    if (activeSave->freeAgents.empty()) {
      Gui2Caption* empty =
          new Gui2Caption(windowManager, "caption_fa_empty", 10, 20, 80, 4, TR("career_fa_empty"));
      this->AddView(empty);
      empty->Show();
    } else {
      for (const PlayerCareerState& fa : activeSave->freeAgents) {
        if (row >= 16)
          break;
        std::string label =
            TRF("career_fa_label", {fa.name, std::to_string(fa.ovr), FormatCareerMoney(fa.wage)});
        Gui2Button* btn = new Gui2Button(windowManager, "btn_recruit_" + fa.name, 0, 0, 76, 3,
                                         TRF("career_fa_recruit", {label}));
        if (!firstRecruitButton)
          firstRecruitButton = btn;
        btn->sig_OnClick.connect([this, fa](...) { RecruitPlayer(fa.name); });
        grid->AddView(btn, row++, 0);
      }
      grid->UpdateLayout(0.5);
      this->AddView(grid);
      grid->Show();

      if (activeSave->freeAgents.size() > 16) {
        Gui2Caption* more = new Gui2Caption(
            windowManager, "caption_fa_more", 10, 82, 80, 2,
            TRF("career_fa_showmore", {std::to_string(activeSave->freeAgents.size() - 16)}));
        this->AddView(more);
        more->Show();
      }
    }
  }

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_fa_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  this->AddView(btnBack);
  btnBack->Show();
  if (firstRecruitButton)
    firstRecruitButton->SetFocus();
  else
    btnBack->SetFocus();

  this->Show();
}

CareerFreeAgencyPage::~CareerFreeAgencyPage() {}

void CareerFreeAgencyPage::RecruitPlayer(const std::string& playerName) {
  CareerDatabase::GetInstance().RecruitFreeAgent(playerName);
  CreatePage(e_PageID_CareerFreeAgency);
}

// ---------------------------------------------------------------------------
// CareerTrainingPage
// ---------------------------------------------------------------------------

CareerTrainingPage::CareerTrainingPage(Gui2WindowManager* windowManager,
                                       const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  auto* background = new Gui2Frame(windowManager, "bg_career_train", 5, 0, 90, 100, true);
  AddView(background);
  background->Show();
  auto caption = [&](const std::string& id, float x, float y, float width,
                     const std::string& text) {
    auto* label = new Gui2Caption(windowManager, id, x, y, width, 3, text);
    AddView(label);
    label->Show();
  };
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save && save->mode == CareerMode::PLAYER) {
    caption("training_title", 10, 5, 80, TR("career_nav_personal_training"));
    const auto* pro = ControlledCareerPlayer(*save);
    std::string details = TR("career_hub_missing_pro");
    if (pro) {
      details = pro->name + "\n\n" +
                TRF("career_development_stats",
                    {std::to_string(pro->ovr), std::to_string(pro->pot),
                     std::to_string(pro->developmentPoints), std::to_string(pro->fitness)});
    }
    auto* summary =
        new Gui2Text(windowManager, "personal_training_summary", 10, 15, 80, 30, 2.5f, 60, details);
    summary->SetSize(80, 30);
    AddView(summary);
    summary->Show();
    caption("session_points", 10, 50, 80,
            TRF("career_training_points", {std::to_string(save->trainingPoints)}));
    Gui2Button* train = nullptr;
    if (pro) {
      train = new Gui2Button(windowManager, "training_session_0", 10, 60, 80, 5,
                             TR("career_train_individual"));
      train->SetActive(save->trainingPoints > 0);
      train->sig_OnClick.connect([this](...) { TrainFocus("Individual"); });
      AddView(train);
      train->Show();
    }
    auto* back =
        new Gui2Button(windowManager, "btn_tr_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
    back->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
    AddView(back);
    back->Show();
    if (train && save->trainingPoints > 0)
      train->SetFocus();
    else
      back->SetFocus();
    Show();
    return;
  }
  caption("training_title", 10, 5, 80, TR("career_training_title"));
  caption("plan_hint", 10, 10, 80, TR("career_plan_hint"));
  auto* plans = new Gui2Grid(windowManager, "training_plans", 10, 16, 80, 4);
  const char* planKeys[] = {"career_plan_balanced", "career_plan_development",
                            "career_plan_recovery"};
  for (int i = 0; i < 3; ++i) {
    const auto plan = static_cast<CareerTrainingPlan>(i);
    std::string label = TR(planKeys[i]);
    if (save && save->trainingPlan == plan)
      label = "[ " + label + " ]";
    auto* button =
        new Gui2Button(windowManager, "training_plan_" + std::to_string(i), 0, 0, 25, 4.2f, label);
    button->SetActive(save && CanManageTeam(*save));
    button->sig_OnClick.connect([this, plan](...) {
      if (CareerDatabase::GetInstance().SetTrainingPlan(plan))
        CreatePage(e_PageID_CareerTraining);
    });
    plans->AddView(button, 0, i);
  }
  plans->UpdateLayout(1);
  AddView(plans);
  plans->Show();
  const char* detailKeys[] = {"career_plan_balanced_detail", "career_plan_development_detail",
                              "career_plan_recovery_detail"};
  int selected = save ? static_cast<int>(save->trainingPlan) : 0;
  if (selected < 0 || selected > 2)
    selected = 0;
  caption("plan_detail", 10, 23, 80, TR(detailKeys[selected]));
  caption("development_hint", 10, 28, 80, TR("career_development_hint"));
  caption("development_support", 10, 31, 80, TR("career_development_support"));
  caption("session_hint", 10, 85, 80, TR("career_session_hint"));
  caption("session_points", 10, 35, 34,
          TRF("career_training_points", {std::to_string(save ? save->trainingPoints : 0)}));
  caption("progress_title", 48, 35, 42, TR("career_development_title"));
  auto* sessions = new Gui2Grid(windowManager, "training_sessions", 10, 41, 34, 40);
  const char* focuses[] = {"General", "Attacking", "Defending", "Physical", "Tactical", "Shooting"};
  const char* keys[] = {"career_train_general",  "career_train_attacking", "career_train_defending",
                        "career_train_physical", "career_train_tactical",  "career_train_shooting"};
  for (int i = 0; i < (IsPlayerMode() ? 1 : 6); ++i) {
    std::string focus = IsPlayerMode() ? "Individual" : focuses[i];
    auto* button = new Gui2Button(windowManager, "training_session_" + std::to_string(i), 0, 0, 32,
                                  4.2f, TR(IsPlayerMode() ? "career_train_individual" : keys[i]));
    button->SetActive(save && save->trainingPoints > 0);
    button->sig_OnClick.connect([this, focus](...) {
      if (focus == "General")
        TrainSquad();
      else
        TrainFocus(focus);
    });
    sessions->AddView(button, i, 0);
  }
  sessions->UpdateLayout(1);
  AddView(sessions);
  sessions->Show();
  auto* progress = new Gui2Grid(windowManager, "development_players", 48, 41, 42, 42);
  progress->SetMaxVisibleRows(6);
  progress->SetReadOnlyScrolling(true);
  int row = 0;
  auto addPlayer = [&](const PlayerCareerState& player, bool academy) {
    const std::string id = "development_" + std::to_string(row);
    auto* card = new Gui2Frame(windowManager, id, 0, 0, 40, 5.5, false);
    auto* name = new Gui2Caption(windowManager, id + "_name", 0, 0, 40, 2.5,
                                 (academy ? TR("career_academy_short") + " " : "") + player.name);
    auto* stats = new Gui2Caption(
        windowManager, id + "_stats", 0, 3, 40, 2.5,
        TRF("career_development_stats",
            {std::to_string(player.ovr), std::to_string(player.pot),
             std::to_string(player.developmentPoints), std::to_string(player.fitness)}));
    card->AddView(name);
    name->Show();
    card->AddView(stats);
    stats->Show();
    progress->AddView(card, row++, 0);
  };
  if (save) {
    for (const auto& player : save->roster)
      addPlayer(player, false);
    for (const auto& player : save->youthAcademy)
      addPlayer(player, true);
  }
  progress->UpdateLayout(0.5);
  AddView(progress);
  progress->Show();
  auto* back =
      new Gui2Button(windowManager, "btn_tr_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
  back->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  AddView(back);
  back->Show();
  if (save)
    plans->SetFocus();
  else
    back->SetFocus();
  Show();
}

CareerTrainingPage::~CareerTrainingPage() {}

void CareerTrainingPage::TrainSquad() {
  if (CareerDatabase::GetInstance().TrainSquad()) {
    CreatePage(e_PageID_CareerTraining);
  }
}

void CareerTrainingPage::TrainFocus(const std::string& focusArea) {
  if (CareerDatabase::GetInstance().TrainFocus(focusArea)) {
    CreatePage(e_PageID_CareerTraining);
  }
}

// ---------------------------------------------------------------------------
// CareerStrategyPage
// ---------------------------------------------------------------------------

CareerStrategyPage::CareerStrategyPage(Gui2WindowManager* windowManager,
                                       const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_strat", 5, 0, 90, 100, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_strategy", 10, 5, 80, 3, TR("career_nav_tactics"));
  this->AddView(title);
  title->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  std::string curStrat = activeSave ? activeSave->activeStrategy : TR("career_none");

  Gui2Caption* info =
      new Gui2Caption(windowManager, "caption_curstrat", 10, 15, 80, 3,
                      TRF("career_tactic_current", {CareerStrategyLabel(curStrat)}));
  this->AddView(info);
  info->Show();

  Gui2Caption* hint =
      new Gui2Caption(windowManager, "caption_curstrat_hint", 10, 19, 80, 3,
                      TR(activeSave && CanManageTeam(*activeSave) ? "career_tactic_hint"
                                                                  : "career_tactic_readonly"));
  this->AddView(hint);
  hint->Show();

  Gui2Grid* grid = new Gui2Grid(windowManager, "strat_grid", 20, 26, 60, 58);

  const char* strategyNames[] = {"Attacking",     "Balanced",   "Defensive",
                                 "High Pressing", "Possession", "Counter Attack"};
  const char* strategyKeys[] = {"career_tactic_attack",     "career_tactic_balance",
                                "career_tactic_defend",     "career_tactic_press",
                                "career_tactic_possession", "career_tactic_counter"};
  Gui2Button* selected = nullptr;
  for (int i = 0; i < 6; ++i) {
    auto* button = new Gui2Button(windowManager, "career_tactic_" + std::to_string(i), 0, 0, 60, 5,
                                  TR(strategyKeys[i]));
    button->SetToggleable(true);
    button->SetToggled(curStrat == strategyNames[i]);
    button->SetActive(activeSave && CanManageTeam(*activeSave));
    const std::string name = strategyNames[i];
    button->sig_OnClick.connect([this, name](...) { SetStrategy(name); });
    grid->AddView(button, i, 0);
    if (curStrat == name)
      selected = button;
  }
  grid->UpdateLayout(0.5);
  this->AddView(grid);
  grid->Show();

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_st_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  this->AddView(btnBack);
  btnBack->Show();
  if (activeSave && CanManageTeam(*activeSave)) {
    if (selected)
      selected->SetFocus();
    else
      grid->SetFocus();
  } else
    btnBack->SetFocus();

  this->Show();
}

CareerStrategyPage::~CareerStrategyPage() {}

void CareerStrategyPage::SetStrategy(const std::string& strategyName) {
  CareerDatabase::GetInstance().SetStrategy(strategyName);
  CreatePage(e_PageID_CareerStrategy);
}

// ---------------------------------------------------------------------------
// CareerYouthAcademyPage
// ---------------------------------------------------------------------------

CareerYouthAcademyPage::CareerYouthAcademyPage(Gui2WindowManager* windowManager,
                                               const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_ya", 5, 0, 90, 100, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title =
      new Gui2Caption(windowManager, "caption_youth", 10, 5, 80, 3, TR("career_youth_title"));
  this->AddView(title);
  title->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  Gui2Button* firstAcademyButton = nullptr;
  Gui2Button* btnScout = nullptr;
  if (activeSave) {
    Gui2Caption* budget = new Gui2Caption(
        windowManager, "caption_ya_budget", 10, 10, 80, 3,
        TRF("career_youth_budget", {FormatCareerMoney(activeSave->transferBudget),
                                    std::to_string(activeSave->youthAcademy.size())}));
    this->AddView(budget);
    budget->Show();

    Gui2Grid* grid = new Gui2Grid(windowManager, "ya_grid", 10, 16, 80, 59);
    int row = 0;

    int scoutCost = 50000 * activeSave->scoutingNetworkLevel;
    btnScout = new Gui2Button(windowManager, "btn_scout_youth", 0, 0, 76, 3,
                              TRF("career_youth_scout", {FormatCareerMoney(scoutCost)}));
    btnScout->SetActive(activeSave->transferBudget >= scoutCost);
    btnScout->sig_OnClick.connect([this](...) { ScoutPlayer(); });
    grid->AddView(btnScout, row++, 0);

    if (activeSave->youthAcademy.empty()) {
      Gui2Caption* empty =
          new Gui2Caption(windowManager, "caption_ya_empty", 0, 0, 76, 3, TR("career_youth_empty"));
      grid->AddView(empty, row++, 0);
    } else {
      int academyRows = 0;
      for (const PlayerCareerState& ya : activeSave->youthAcademy) {
        if (academyRows >= 13)
          break;
        std::string label =
            TRF("career_youth_player",
                {ya.name, std::to_string(ya.age), std::to_string(ya.ovr), std::to_string(ya.pot)});
        Gui2Button* btn = new Gui2Button(windowManager, "btn_promote_" + ya.name, 0, 0, 76, 3,
                                         TRF("career_youth_promote", {label}));
        if (!firstAcademyButton)
          firstAcademyButton = btn;
        btn->sig_OnClick.connect([this, ya](...) { PromotePlayer(ya.name); });
        grid->AddView(btn, row++, 0);
        academyRows++;
      }

      if (activeSave->youthAcademy.size() > 13) {
        Gui2Caption* more = new Gui2Caption(
            windowManager, "caption_ya_more", 10, 75, 80, 2,
            TRF("career_youth_showmore", {std::to_string(activeSave->youthAcademy.size() - 13)}));
        this->AddView(more);
        more->Show();
      }
    }
    grid->UpdateLayout(0.5);
    this->AddView(grid);
    grid->Show();
  }

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_ya_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  this->AddView(btnBack);
  btnBack->Show();
  if (btnScout && activeSave &&
      activeSave->transferBudget >= 50000LL * activeSave->scoutingNetworkLevel)
    btnScout->SetFocus();
  else if (firstAcademyButton)
    firstAcademyButton->SetFocus();
  else
    btnBack->SetFocus();

  this->Show();
}

CareerYouthAcademyPage::~CareerYouthAcademyPage() {}

void CareerYouthAcademyPage::ScoutPlayer() {
  CareerDatabase::GetInstance().ScoutYouthPlayer();
  CreatePage(e_PageID_CareerYouthAcademy);
}

void CareerYouthAcademyPage::PromotePlayer(const std::string& playerName) {
  CareerDatabase::GetInstance().PromoteYouthPlayer(playerName);
  CreatePage(e_PageID_CareerYouthAcademy);
}

// ---------------------------------------------------------------------------
// CareerSquadRosterPage
// ---------------------------------------------------------------------------

CareerSquadRosterPage::CareerSquadRosterPage(Gui2WindowManager* windowManager,
                                             const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_squad", 2, 1, 96, 98, true);
  this->AddView(bgPanel);
  bgPanel->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  std::string clubTitle =
      activeSave ? (activeSave->name + " / " + TR("career_nav_squad")) : TR("career_squad_title");

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_squad", 4, 2, 90, 3, clubTitle);
  title->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  this->AddView(title);
  title->Show();

  if (activeSave) {
    long long totalWage = 0;
    for (const auto& p : activeSave->roster) {
      totalWage += p.wage;
    }

    auto* squadHint = new Gui2Caption(windowManager, "caption_squad_hint", 4, 8, 90, 2.5f,
                                      TR("career_roster_hint"));
    AddView(squadHint);
    squadHint->Show();
    // A squad list in the style of FM/FIFA: one column per attribute,
    // selectable rows; Activate opens the player.
    using Align = Gui2Table::Align;
    auto* table = new Gui2Table(windowManager, "squad_table", 4, 11.5f,
                                {{TR("career_col_name"), 28, Align::Left},
                                 {TR("career_col_pos"), 7, Align::Center},
                                 {TR("career_col_age"), 7, Align::Center},
                                 {TR("career_col_ovr"), 7, Align::Center},
                                 {TR("career_col_pot"), 7, Align::Center},
                                 {TR("career_col_fitness"), 9, Align::Center},
                                 {TR("career_col_goals"), 7, Align::Center},
                                 {TR("career_col_wage"), 10, Align::Right},
                                 {TR("career_col_contract"), 9, Align::Center}},
                                3.9f, 17);
    m_rosterTable = table;
    const PlayerCareerState* own = ControlledCareerPlayer(*activeSave);
    for (const auto& player : activeSave->roster) {
      Gui2Table::Row row;
      const int filledBars = std::clamp((player.fitness + 10) / 20, 0, 5);
      std::string fitBar = "[";
      for (int b = 0; b < 5; b++)
        fitBar += (b < filledBars) ? "|" : ".";
      fitBar += "] " + std::to_string(player.fitness) + "%";

      std::string displayName = player.name;
      if (player.suspendedSeasons > 0 || player.suspendedMatches > 0) {
        displayName += " [SUSP]";
      } else if (player.isOnLoan) {
        displayName += " [EMP]";
      } else if (player.yellowCardsAccumulated > 0) {
        displayName += " [" + std::to_string(player.yellowCardsAccumulated) + " AM]";
      }

      row.cells = {displayName,
                   player.position,
                   std::to_string(player.age),
                   std::to_string(player.ovr),
                   std::to_string(player.pot),
                   fitBar,
                   std::to_string(player.careerGoals),
                   FormatCareerMoney(player.wage),
                   CareerCommon::FormatYears(player.contract.yearsRemaining)};
      row.highlight = own && own->databaseID == player.databaseID;
      row.hasZone = true;
      if (player.suspendedSeasons > 0 || player.suspendedMatches > 0) {
        row.zoneColor = Vector3(235, 60, 60);  // suspended
      } else if (player.isOnLoan) {
        row.zoneColor = Vector3(160, 160, 220);  // on loan
      } else if (player.fitness < 50) {
        row.zoneColor = Vector3(225, 70, 70);  // exhausted
      } else if (player.fitness < 75) {
        row.zoneColor = Vector3(240, 200, 70);  // caution
      } else {
        row.zoneColor = Vector3(90, 220, 125);  // rested
      }
      table->AddRow(row);
    }
    table->SetSelectable(true);
    table->Build();
    table->sig_OnActivate.connect([this](int index) {
      const CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
      if (save && index >= 0 && index < static_cast<int>(save->roster.size()))
        InspectPlayer(save->roster[index]);
    });
    this->AddView(table);
    table->Show();

    std::string footerText =
        TRF("career_roster_totals",
            {std::to_string(activeSave->roster.size()), FormatCareerMoney(totalWage),
             FormatCareerMoney(activeSave->wageBudget)});
    Gui2Caption* footer =
        new Gui2Caption(windowManager, "caption_squad_footer", 4, 83, 90, 2.2f, footerText);
    this->AddView(footer);
    footer->Show();
  }

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_squad_back", 30, 88, 40, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
  this->AddView(btnBack);
  btnBack->Show();

  if (m_rosterTable && m_rosterTable->GetRowCount() > 0)
    m_rosterTable->SetFocus();
  else
    btnBack->SetFocus();

  this->Show();
}

CareerSquadRosterPage::~CareerSquadRosterPage() {}

void CareerSquadRosterPage::InspectPlayer(const PlayerCareerState& player) {
  Gui2Dialog* dialog =
      new Gui2Dialog(windowManager, "dialog_inspect_player", 15, 15, 70, 70, player.name);

  const std::string details =
      TRF("career_hub_pro_summary",
          {player.name, player.position, std::to_string(player.ovr), std::to_string(player.pot),
           std::to_string(player.fitness), std::to_string(player.careerGoals),
           std::to_string(player.careerAssists), std::to_string(player.contract.yearsRemaining),
           FormatCareerMoney(player.wage)}) +
      "\n\n" +
      TRF("career_profile_extra",
          {std::to_string(player.age), FormatCareerMoney(player.value),
           std::to_string(player.morale), std::to_string(player.developmentPoints)});
  auto* profile = new Gui2Text(windowManager, "cap_player_detail", 4, 8, 62, 30, 2.4f, 55, details);
  profile->SetSize(62, 30);
  dialog->AddView(profile);
  profile->Show();

  Gui2Grid* actionGrid = new Gui2Grid(windowManager, "grid_player_actions", 4, 42, 62, 24);
  std::string pName = player.name;
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  int actRow = 0;

  if (save && CanManageTeam(*save)) {
    Gui2Button* btnMotivate = new Gui2Button(windowManager, "btn_motivate_player", 0, 0, 58, 2.5f,
                                             TR("career_profile_talk"));
    btnMotivate->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      MotivatePlayer(pName);
    });
    actionGrid->AddView(btnMotivate, actRow++, 0);

    const int tp = save ? save->trainingPoints : 0;
    std::string drillLabel = TRF("career_profile_drill", {std::to_string(tp)});
    Gui2Button* btnDrill =
        new Gui2Button(windowManager, "btn_drill_player", 0, 0, 58, 2.5f, drillLabel);
    btnDrill->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      DrillPlayer(pName);
    });
    btnDrill->SetActive(tp > 0);
    actionGrid->AddView(btnDrill, actRow++, 0);
  }
  if (save && CanManageClub(*save)) {
    Gui2Button* btnExtend = new Gui2Button(windowManager, "btn_extend_contract", 0, 0, 58, 2.5f,
                                           TR("career_profile_extend"));
    btnExtend->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      ExtendContract(pName);
    });
    actionGrid->AddView(btnExtend, actRow++, 0);

    if (!player.isOnLoan) {
      Gui2Button* btnLoan =
          new Gui2Button(windowManager, "btn_loan_player", 0, 0, 58, 2.5f, "Emprestar 1 Temporada");
      btnLoan->sig_OnClick.connect([this, pName, dialog, save](...) {
        for (auto& rp : save->roster) {
          if (rp.name == pName) {
            rp.isOnLoan = true;
            rp.loanReturnSeason = save->season.currentSeason + 1;
            break;
          }
        }
        CareerDatabase::GetInstance().SaveCareerData();
        dialog->Exit();
        delete dialog;
        CreatePage(e_PageID_CareerSquadRoster);
      });
      actionGrid->AddView(btnLoan, actRow++, 0);
    }

    std::string listLabel =
        TR(player.contract.transferListed ? "career_profile_unlist" : "career_profile_list");
    Gui2Button* btnToggleList =
        new Gui2Button(windowManager, "btn_toggle_list", 0, 0, 58, 2.5f, listLabel);
    btnToggleList->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      ToggleTransferList(pName);
    });
    actionGrid->AddView(btnToggleList, actRow++, 0);

    Gui2Button* btnRelease = new Gui2Button(windowManager, "btn_release_action", 0, 0, 58, 2.5f,
                                            TR("career_profile_release"));
    btnRelease->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      ReleasePlayer(pName);
    });
    actionGrid->AddView(btnRelease, actRow++, 0);
  } else if (IsPlayerMode() && save && player.databaseID == save->controlledEntityID) {
    std::string listLabel = TR(player.contract.transferListed ? "career_nav_cancel_request"
                                                              : "career_nav_request_transfer");
    Gui2Button* btnToggleList =
        new Gui2Button(windowManager, "btn_toggle_list", 0, 0, 58, 2.5f, listLabel);
    btnToggleList->sig_OnClick.connect([this, pName, dialog](...) {
      dialog->Exit();
      delete dialog;
      ToggleTransferList(pName);
    });
    actionGrid->AddView(btnToggleList, actRow++, 0);
  }

  Gui2Button* btnClose =
      new Gui2Button(windowManager, "btn_close_profile", 0, 0, 58, 2.5f, TR("career_close"));
  auto* previousFocus = windowManager->GetFocus();
  auto dismiss = [dialog, previousFocus](...) {
    dialog->Exit();
    delete dialog;
    if (previousFocus)
      previousFocus->SetFocus();
  };
  btnClose->sig_OnClick.connect(dismiss);
  dialog->sig_OnPositive.connect(dismiss);
  dialog->sig_OnNegative.connect(dismiss);
  actionGrid->AddView(btnClose, actRow++, 0);

  actionGrid->UpdateLayout(0.5f, 0.5f, 0.2f, 0.2f);
  dialog->AddView(actionGrid);
  actionGrid->Show();

  btnClose->SetFocus();
  this->AddView(dialog);
  dialog->Show();
}

void CareerSquadRosterPage::ExtendContract(const std::string& playerName) {
  CareerDatabase::GetInstance().ExtendContract(playerName);
  CreatePage(e_PageID_CareerSquadRoster);
}

void CareerSquadRosterPage::ToggleTransferList(const std::string& playerName) {
  CareerDatabase::GetInstance().ToggleTransferList(playerName);
  CreatePage(e_PageID_CareerSquadRoster);
}

void CareerSquadRosterPage::ReleasePlayer(const std::string& playerName) {
  Gui2Dialog* dialog = new Gui2Dialog(windowManager, "dialog_release_player", 23, 34, 54, 30,
                                      TRF("career_release_confirm", {playerName}));
  Gui2Button* confirm = dialog->AddPosNegButtons(TR("career_release_action"), TR("action_cancel"));
  confirm->SetFocus();
  dialog->sig_OnPositive.connect([this, playerName](...) {
    CareerDatabase::GetInstance().ReleasePlayer(playerName);
    CreatePage(e_PageID_CareerSquadRoster);
  });
  dialog->sig_OnNegative.connect([this, dialog](...) {
    dialog->Exit();
    delete dialog;
    if (m_rosterTable)
      m_rosterTable->SetFocus();
  });
  this->AddView(dialog);
  dialog->Show();
}

void CareerSquadRosterPage::MotivatePlayer(const std::string& playerName) {
  CareerDatabase::GetInstance().MotivatePlayer(playerName);
  CreatePage(e_PageID_CareerSquadRoster);
}

void CareerSquadRosterPage::DrillPlayer(const std::string& playerName) {
  CareerDatabase::GetInstance().DrillPlayer(playerName);
  CreatePage(e_PageID_CareerSquadRoster);
}

// ---------------------------------------------------------------------------
// CareerSeasonPage
// ---------------------------------------------------------------------------

CareerSeasonPage::CareerSeasonPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_season", 4, 2, 92, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();
  Gui2Caption* title = new Gui2Caption(
      windowManager, "caption_season", 6, 4, 80, 3,
      TR(IsOwnerMode() ? "career_season_review_title" : "career_end_of_season_title"));
  bgPanel->AddView(title);
  title->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (activeSave) {
    Gui2Caption* info = new Gui2Caption(
        windowManager, "caption_season_info", 6, 8, 82, 2,
        TRF("career_season_info", {std::to_string(activeSave->season.currentSeason),
                                   std::to_string(activeSave->boardConfidence),
                                   CareerDatabase::GetInstance().GetReputationStatus()}));
    bgPanel->AddView(info);
    info->Show();

    // The season in two rows of stat cards (the summary was one caption
    // whose line breaks never rendered).
    const int estPos = CareerSim::LeaguePosition(*activeSave);
    const long long prizeMoney = CareerSim::CalculateSeasonPrizeMoney(estPos);
    int expiringContracts = 0;
    for (const auto& p : activeSave->roster)
      expiringContracts += p.contract.yearsRemaining <= 1 ? 1 : 0;
    struct Card {
      std::string label, value;
      bool warn = false;
    };
    std::vector<std::vector<Card>> rows = {
        {{TR("career_card_position"),
          std::to_string(estPos) + " / " +
              std::to_string(CareerSim::GenerateLeagueStandings(*activeSave).size())},
         {TR("career_card_prize"), FormatCareerMoney(prizeMoney)},
         {TR("career_card_budget"), FormatCareerMoney(activeSave->transferBudget)},
         {TR("career_card_wages"), FormatCareerMoney(activeSave->wageBudget)}},
        {{TR("career_card_squad"), std::to_string(activeSave->roster.size()) + " (" +
                                       std::to_string(activeSave->youthAcademy.size()) + ")"},
         {TR("career_card_expiring"), std::to_string(expiringContracts), expiringContracts > 0}}};
    if (activeSave->mode == CareerMode::OWNER_GM) {
      rows[1].push_back(
          {TR("career_card_networth"), FormatCareerMoney(activeSave->finances.netWorth)});
      rows[1].push_back({TR("career_card_profit"),
                         FormatCareerMoney(CareerDatabase::GetInstance().GetSeasonProfit())});
    }
    const Vector3 warnColor(235, 100, 100);
    for (size_t r = 0; r < rows.size(); r++) {
      const float gap = 1.4f;
      const float w = (84 - gap * 3) / 4;
      for (size_t c = 0; c < rows[r].size(); c++)
        AddStatCard(windowManager, bgPanel,
                    "season_card_" + std::to_string(r) + "_" + std::to_string(c), 4 + c * (w + gap),
                    11 + r * 10.5f, w, 9.5f, rows[r][c].label, rows[r][c].value,
                    rows[r][c].warn ? &warnColor : nullptr);
    }
    if (estPos == 1) {
      Gui2Caption* champions = new Gui2Caption(windowManager, "caption_season_champions", 6, 32, 82,
                                               2.6f, TR("career_season_champions_banner"));
      champions->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
      bgPanel->AddView(champions);
      champions->Show();
    }

    Gui2Caption* progress = new Gui2Caption(windowManager, "caption_season_progress", 6, 35, 82,
                                            2.4f, BuildSeasonProgressLine(activeSave));
    bgPanel->AddView(progress);
    progress->Show();

    const bool earlyAdvance = !CareerDatabase::GetInstance().CanAdvanceSeason();
    std::string warningText;
    if (earlyAdvance) {
      warningText = TRF("career_season_wait", {std::to_string(activeSave->season.currentWeek),
                                               std::to_string(activeSave->season.maxWeeks)});
    } else if (activeSave->mode == CareerMode::OWNER_GM) {
      warningText = TR("career_season_owner_proceed");
    } else {
      warningText = TR("career_season_proceed");
    }
    Gui2Caption* warning =
        new Gui2Caption(windowManager, "caption_season_warn", 6, 38, 82, 3.4f, warningText);
    bgPanel->AddView(warning);
    warning->Show();

    if (activeSave->mode == CareerMode::OWNER_GM) {
      Gui2Frame* ownerFrame =
          new Gui2Frame(windowManager, "frame_season_owner", 4, 43, 84, 17, true);
      Gui2Caption* ownerTitle = new Gui2Caption(windowManager, "caption_season_owner_title", 2, 1,
                                                78, 2.4f, TR("career_season_owner_checklist"));
      ownerFrame->AddView(ownerTitle);
      ownerTitle->Show();

      int ownerY = 4;
      std::string ownerLines[] = {
          TR("career_season_owner_1"),
          TR("career_season_owner_2"),
          TR("career_season_owner_3"),
          TR("career_season_owner_4"),
      };
      for (int i = 0; i < 4; ++i) {
        Gui2Caption* line =
            new Gui2Caption(windowManager, "caption_season_owner_" + std::to_string(i), 2, ownerY,
                            78, 2.4f, ownerLines[i]);
        ownerFrame->AddView(line);
        line->Show();
        ownerY += 3;
      }
      bgPanel->AddView(ownerFrame);
      ownerFrame->Show();
    }

    if (!activeSave->season.seasonSummaries.empty()) {
      Gui2Caption* histTitle = new Gui2Caption(windowManager, "caption_season_hist", 6, 62, 80,
                                               2.4f, TR("career_season_past"));
      bgPanel->AddView(histTitle);
      histTitle->Show();

      Gui2Grid* histGrid = new Gui2Grid(windowManager, "season_hist_grid", 6, 65, 80, 13);
      int row = 0;
      int startIdx = std::max(0, static_cast<int>(activeSave->season.seasonSummaries.size()) - 5);
      for (int i = startIdx; i < static_cast<int>(activeSave->season.seasonSummaries.size()); i++) {
        Gui2Caption* entry = new Gui2Caption(windowManager, "caption_hist_" + std::to_string(row),
                                             0, 0, 76, 2, activeSave->season.seasonSummaries[i]);
        histGrid->AddView(entry, row++, 0);
      }
      histGrid->UpdateLayout(0.5);
      bgPanel->AddView(histGrid);
      histGrid->Show();
    }
  }

  Gui2Button* btnStandings = new Gui2Button(windowManager, "btn_season_standings", 8, 80, 26, 4,
                                            TR("career_hub_btn_standings"));
  btnStandings->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerStandings); });
  bgPanel->AddView(btnStandings);
  btnStandings->Show();

  Gui2Button* btnAdvance =
      new Gui2Button(windowManager, "btn_season_advance", 38, 80, 44, 4,
                     TR(IsOwnerMode() ? "career_season_advance_owner" : "career_season_advance"));
  m_season = activeSave ? activeSave->season.currentSeason : 0;
  btnAdvance->SetActive(CareerDatabase::GetInstance().CanAdvanceSeason());
  btnAdvance->sig_OnClick.connect([this](...) { AdvanceSeason(); });
  bgPanel->AddView(btnAdvance);
  btnAdvance->Show();
  if (CareerDatabase::GetInstance().CanAdvanceSeason())
    btnAdvance->SetFocus();
  else
    btnStandings->SetFocus();

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "btn_season_back", 32, 87, 28, 3.6f, TR("career_back_hub"));
  btnBack->sig_OnClick.connect([this](...) { GoToHub(); });
  bgPanel->AddView(btnBack);
  btnBack->Show();

  this->Show();
}

CareerSeasonPage::~CareerSeasonPage() {}

void CareerSeasonPage::AdvanceSeason() {
  if (CareerDatabase::GetInstance().AdvanceSeason(m_season))
    CreatePage(GetHubPageID());
}

void CareerSeasonPage::GoToHub() {
  CreatePage(GetHubPageID());
}

CareerCalendarPage::CareerCalendarPage(Gui2WindowManager* windowManager,
                                       const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  if (pageData.properties) {
    m_selectedMonth = pageData.properties->GetInt("month", -1);
    m_compFilter = pageData.properties->GetInt("filter", 0);
  }

  Gui2Frame* bgPanel = new Gui2Frame(windowManager, "bg_career_calendar", 4, 2, 92, 96, true);
  this->AddView(bgPanel);
  bgPanel->Show();

  const char* months[] = {"Jan", "Fev", "Mar", "Abr", "Mai", "Jun",
                          "Jul", "Ago", "Set", "Out", "Nov", "Dez"};
  const char* filterNames[] = {"Todas", "Liga", "Copa Nac.", "Continental", "Mundial"};
  std::string monthLabel =
      (m_selectedMonth >= 0 && m_selectedMonth < 12) ? months[m_selectedMonth] : "Todos os Meses";

  Gui2Caption* title = new Gui2Caption(
      windowManager, "caption_calendar_title", 6, 3.0f, 84, 3,
      "CALENDÁRIO DA TEMPORADA — " + monthLabel + " | Filtro: " + filterNames[m_compFilter % 5]);
  title->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  bgPanel->AddView(title);
  title->Show();

  Gui2Button* btnPrevM =
      new Gui2Button(windowManager, "btn_cal_prev_m", 6, 6.8f, 16, 2.8f, "< Mês (L1)");
  btnPrevM->sig_OnClick.connect([this](...) {
    int nm = (m_selectedMonth <= -1) ? 11 : m_selectedMonth - 1;
    ReloadCalendar(nm, m_compFilter);
  });
  bgPanel->AddView(btnPrevM);
  btnPrevM->Show();

  Gui2Button* btnNextM =
      new Gui2Button(windowManager, "btn_cal_next_m", 23, 6.8f, 16, 2.8f, "Mês > (R1)");
  btnNextM->sig_OnClick.connect([this](...) {
    int nm = (m_selectedMonth >= 11) ? -1 : m_selectedMonth + 1;
    ReloadCalendar(nm, m_compFilter);
  });
  bgPanel->AddView(btnNextM);
  btnNextM->Show();

  Gui2Button* btnFilter =
      new Gui2Button(windowManager, "btn_cal_filter", 41, 6.8f, 26, 2.8f,
                     std::string("Competição: ") + filterNames[m_compFilter % 5]);
  btnFilter->sig_OnClick.connect(
      [this](...) { ReloadCalendar(m_selectedMonth, (m_compFilter + 1) % 5); });
  bgPanel->AddView(btnFilter);
  btnFilter->Show();

  CareerSave* activeSave = CareerDatabase::GetInstance().GetActiveSave();
  if (activeSave) {
    int avgFitness = 0;
    for (const auto& p : activeSave->roster)
      avgFitness += p.fitness;
    if (!activeSave->roster.empty())
      avgFitness /= static_cast<int>(activeSave->roster.size());

    Gui2Caption* summary = new Gui2Caption(
        windowManager, "caption_calendar_summary", 6, 10.2f, 84, 2.4f,
        "Temp. " + std::to_string(activeSave->season.currentSeason) + "  |  Rodada " +
            std::to_string(activeSave->season.currentWeek) + "/" +
            std::to_string(activeSave->season.maxWeeks) +
            "  |  Energia: " + std::to_string(avgFitness) +
            "%  |  Janela: " + (activeSave->season.transferWindowOpen ? "ABERTA" : "FECHADA"));
    bgPanel->AddView(summary);
    summary->Show();

    using Align = Gui2Table::Align;
    auto* table = new Gui2Table(windowManager, "calendar_table", 6, 13.5f,
                                {{"Rodada / Data", 18, Align::Left},
                                 {"Competição", 18, Align::Left},
                                 {"Adversário / Evento", 28, Align::Left},
                                 {"Placar / Status", 20, Align::Center}},
                                3.8f, 15);

    const auto standings = CareerSim::GenerateLeagueStandings(*activeSave);
    std::vector<std::string> opponents;
    auto teamNameByID = [&](int tid) -> std::string {
      for (const auto& r : standings) {
        if (r.teamID == tid)
          return r.name;
      }
      return "Clube #" + std::to_string(tid);
    };
    for (const auto& row : standings) {
      if (!row.isUserTeam && !row.name.empty())
        opponents.push_back(row.name);
    }
    if (opponents.empty())
      opponents.push_back("Adversário");

    std::vector<const FixtureResult*> userPlayed;
    for (const auto& f : activeSave->season.fixtures) {
      if (f.played && (f.season == 0 || f.season == activeSave->season.currentSeason) &&
          (f.homeTeamID == activeSave->club.clubID || f.awayTeamID == activeSave->club.clubID)) {
        userPlayed.push_back(&f);
      }
    }

    const int maxWeeks = std::max(1, activeSave->season.maxWeeks);
    for (int week = 1; week <= maxWeeks; week++) {
      const int monthIdx = std::min(11, ((week - 1) * 12) / maxWeeks);
      if (m_selectedMonth >= 0 && monthIdx != m_selectedMonth)
        continue;

      const bool isNatCup = (week == 6 || week == 12 || week == 18 || week == 24 || week == 30);
      const bool isIntlCup = (week == 4 || week == 8 || week == 16 || week == 20 || week == 27 ||
                              week == 33 || week == 36);
      const bool isCWC = (week == maxWeeks);

      int compType = 1;  // Liga
      std::string compLabel = "Liga Nacional";
      if (isCWC && !activeSave->season.intlCupEliminated) {
        compType = 4;
        compLabel = "Mundial (Final)";
      } else if (isIntlCup) {
        compType = 3;
        compLabel = activeSave->season.intlCupEliminated ? "Livre (Elim. Cont.)" : "Continental";
      } else if (isNatCup) {
        compType = 2;
        compLabel =
            activeSave->season.nationalCupEliminated ? "Livre (Elim. Copa)" : "Copa Nacional";
      }
      if (m_compFilter != 0 && m_compFilter != compType)
        continue;

      const bool winOpen = (week <= 4 || (week >= 19 && week <= 22));
      const std::string roundLabel =
          "Sem " + std::to_string(week) + " (" + months[monthIdx] + ")" + (winOpen ? " [J]" : "");

      const FixtureResult* played =
          (week - 1 < static_cast<int>(userPlayed.size())) ? userPlayed[week - 1] : nullptr;

      Gui2Table::Row row;
      if (played) {
        const bool isHome = (played->homeTeamID == activeSave->club.clubID);
        const std::string loc = isHome ? "(C) " : "(F) ";
        const int gf = isHome ? played->homeGoals : played->awayGoals;
        const int ga = isHome ? played->awayGoals : played->homeGoals;
        const std::string oppName =
            loc + teamNameByID(isHome ? played->awayTeamID : played->homeTeamID);
        std::string resTag = " (E)";
        Vector3 resColor(240, 200, 70);
        if (gf > ga) {
          resTag = " (V)";
          resColor = Vector3(90, 220, 125);
        } else if (gf < ga) {
          resTag = " (D)";
          resColor = Vector3(225, 70, 70);
        }
        row.cells = {roundLabel, compLabel, oppName,
                     std::to_string(gf) + " - " + std::to_string(ga) + resTag};
        row.hasZone = true;
        row.zoneColor = resColor;
      } else {
        const bool isHome = (week % 2 == 1);
        const std::string opp =
            (isHome ? "(C) " : "(F) ") + opponents[(week - 1) % opponents.size()];
        const bool isNext = (week == activeSave->season.currentWeek);
        row.cells = {roundLabel, compLabel, opp, isNext ? "PRÓXIMO JOGO" : "Agendado"};
        row.highlight = isNext;
      }
      table->AddRow(row);
    }

    table->SetSelectable(true);
    table->Build();
    table->sig_OnActivate.connect([this](int) { CreatePage(e_PageID_CareerMatchday); });
    this->AddView(table);
    table->Show();

    Gui2Button* btnPlay =
        new Gui2Button(windowManager, "btn_calendar_play", 6, 86, 28, 3.5f, "Ir para Próximo Jogo");
    btnPlay->sig_OnClick.connect([this](...) { CreatePage(e_PageID_CareerMatchday); });
    bgPanel->AddView(btnPlay);
    btnPlay->Show();

    Gui2Button* btnRest = new Gui2Button(windowManager, "btn_calendar_rest", 36, 86, 30, 3.5f,
                                         "Avançar Dia (+5% Energia / Propostas)");
    btnRest->sig_OnClick.connect([this](...) {
      CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
      if (save) {
        CareerSim::RecoverFitnessForRestDays(*save, 1);
        const auto& bidsBefore = CareerDatabase::GetInstance().GetActiveBids();
        int pendingCount = 0;
        for (const auto& b : bidsBefore) {
          if (b.status == BidStatus::PENDING)
            pendingCount++;
        }
        if (pendingCount > 0) {
          CareerDatabase::GetInstance().ProcessPendingBids();
          CareerDatabase::GetInstance().SaveCareerData();
          CreatePage(e_PageID_CareerTransferBids);
          return;
        }
        CareerDatabase::GetInstance().SaveCareerData();
        ReloadCalendar(m_selectedMonth, m_compFilter);
      }
    });
    bgPanel->AddView(btnRest);
    btnRest->Show();

    Gui2Button* btnBack =
        new Gui2Button(windowManager, "btn_calendar_back", 68, 86, 22, 3.5f, TR("action_back"));
    btnBack->sig_OnClick.connect([this](...) { CreatePage(GetHubPageID()); });
    bgPanel->AddView(btnBack);
    btnBack->Show();

    btnPlay->SetFocus();
  }

  this->Show();
}

CareerCalendarPage::~CareerCalendarPage() {}

void CareerCalendarPage::ReloadCalendar(int month, int filter) {
  Properties props;
  props.Set("month", std::to_string(month));
  props.Set("filter", std::to_string(filter));
  CreatePage(e_PageID_CareerCalendar, props);
}

void CareerCalendarPage::ProcessJoystickEvent(JoystickEvent* event) {
  const std::vector<IHIDevice*>& controllers = GetControllers();
  for (unsigned int c = 0; c < controllers.size(); c++) {
    if (controllers.at(c)->GetDeviceType() == e_HIDeviceType_Gamepad) {
      HIDGamepad* gamepad = static_cast<HIDGamepad*>(controllers.at(c));
      int joyID = gamepad->GetGamepadID();
      if (event->GetButton(joyID, 9)) {  // L1 / LB
        int nm = (m_selectedMonth <= -1) ? 11 : m_selectedMonth - 1;
        ReloadCalendar(nm, m_compFilter);
        return;
      }
      if (event->GetButton(joyID, 10)) {  // R1 / RB
        int nm = (m_selectedMonth >= 11) ? -1 : m_selectedMonth + 1;
        ReloadCalendar(nm, m_compFilter);
        return;
      }
    }
  }
  Gui2Page::ProcessJoystickEvent(event);
}

// ---------------------------------------------------------------------------
// CareerMatchdayPage - Match Simulation
// ---------------------------------------------------------------------------

CareerMatchdayPage::CareerMatchdayPage(Gui2WindowManager* windowManager,
                                       const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      frame(nullptr),
      fixtureGrid(nullptr),
      summaryCaption(nullptr),
      m_week(1) {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (save) {
    m_week = save->season.currentWeek;
    m_season = save->season.currentSeason;
  }

  frame = new Gui2Frame(windowManager, "frame_matchday", 4, 3, 92, 94, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* title = new Gui2Caption(windowManager, "caption_matchday", 2, 2, 88, 3,
                                       TRF("career_matchday", {std::to_string(m_week)}));
  frame->AddView(title);
  title->Show();

  Gui2Caption* subtitle = new Gui2Caption(
      windowManager, "caption_matchday_sub", 2, 6.5f, 88, 2.6f,
      save ? TRF("career_matchday_sub", {save->name, std::to_string(save->season.currentSeason),
                                         std::to_string(save->boardConfidence)})
           : TR("career_nosave"));
  frame->AddView(subtitle);
  subtitle->Show();

  Gui2Caption* hint = new Gui2Caption(windowManager, "caption_matchday_hint", 2, 11, 88, 2.6f,
                                      TR("career_matchday_hint"));
  frame->AddView(hint);
  hint->Show();

  fixtureGrid = new Gui2Grid(windowManager, "grid_matchday", 2, 15, 88, 60);
  // Primary actions, fixture controls and Back all live in this one grid so
  // keyboard/gamepad direction keys can reach every control (a standalone
  // button held focus before, keeping the grid out of keyboard reach).
  BuildFixtures();
  PopulateGrid();

  summaryCaption = new Gui2Caption(windowManager, "caption_matchday_summary", 6, 61, 80, 2.6f, "");
  frame->AddView(summaryCaption);
  summaryCaption->Show();

  UpdateSummary();

  this->Show();
}

CareerMatchdayPage::~CareerMatchdayPage() {}

void CareerMatchdayPage::Process() {
  Gui2Page::Process();
  // Smoke route: play this week's fixture as a 3D match.
  if (GetConfiguration()->Get("menu_smoke_test_page", "") == "career_match") {
    const unsigned long now = EnvironmentManager::GetInstance().GetTime_ms();
    if (smokeMatchAt_ms == 0) {
      smokeMatchAt_ms = now + 1000;
    } else if (now >= smokeMatchAt_ms) {
      smokeMatchAt_ms = ~0UL;
      printf("[menu-smoke] Career match: kicking off week %d\n", m_week);
      PlayMatchFixture(0);  // replaces this page
      return;
    }
  }
}

void CareerMatchdayPage::BuildFixtures() {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save)
    return;

  // Query real opponent clubs from database so fixtures match actual clubs
  std::vector<std::pair<int, std::string>> availableOpponents;
  try {
    auto result = GetDB()->Query(
        "SELECT id, name FROM teams WHERE id != " + int_to_str(save->club.clubID) + " ORDER BY id");
    for (unsigned int r = 0; r < result->data.size(); r++) {
      int id = atoi(result->data.at(r).at(0).c_str());
      std::string name = result->data.at(r).at(1);
      availableOpponents.emplace_back(id, name);
    }
  } catch (...) {
  }

  if (availableOpponents.empty()) {
    static const std::vector<std::pair<int, std::string>> fallbackOpponents = {
        {1, "Ajax"},          {2, "Arsenal"},           {3, "FC Barcelona"},
        {4, "Bayern Munich"}, {5, "Borussia Dortmund"}, {6, "Manchester United"},
        {7, "PSV Eindhoven"}, {8, "Real Madrid"}};
    for (const auto& op : fallbackOpponents) {
      if (op.first != save->club.clubID) {
        availableOpponents.push_back(op);
      }
    }
  }

  // One fixture per matchday visit -- this is the next league match, not a
  // random multi-game block.
  const int numFixtures = 1;

  m_opponents.clear();
  m_opponentDBIDs.clear();
  m_isHome.clear();
  m_results.clear();
  fixtureScoreCaps.assign(numFixtures, nullptr);

  for (int i = 0; i < numFixtures; i++) {
    int opponentIdx = (m_week * 3 + i) % static_cast<int>(availableOpponents.size());
    m_opponents.push_back(availableOpponents[opponentIdx].second);
    m_opponentDBIDs.push_back(availableOpponents[opponentIdx].first);
    m_isHome.push_back(((m_week + i) % 2) == 0);
    m_results.emplace_back();
  }
}

void CareerMatchdayPage::PopulateGrid() {
  auto drop = [](auto*& view) {
    if (view) {
      view->Exit();
      delete view;
      view = nullptr;
    }
  };
  drop(fixtureGrid);
  drop(m_card);
  drop(m_back);

  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save || m_opponents.empty())
    return;

  // A match preview card, as FIFA/PES show before kick-off: both clubs around
  // a large "v" (the score once played), then form and tactic, or the result.
  const auto& res = m_results[0];
  const bool isHome = m_isHome.empty() ? true : m_isHome[0];
  const std::string& homeName = isHome ? save->name : m_opponents[0];
  const std::string& awayName = isHome ? m_opponents[0] : save->name;
  auto* style = windowManager->GetStyle();
  const float cardW = 80, centre = cardW / 2;

  m_card = new Gui2Frame(windowManager, "md_card", 6, 17, cardW, 29, true);
  auto caption = [&](const std::string& id, float y, float h, float w, const std::string& text,
                     const Vector3& color) {
    auto* c = new Gui2Caption(windowManager, id, 0, y, w, h, text);
    c->SetColor(color);
    m_card->AddView(c);
    c->Show();
    return c;
  };
  auto centred = [&](Gui2Caption* c, float x, float y) {
    c->SetPosition(x - c->GetTextWidthPercent() / 2, y);
  };

  auto* venue = caption("md_venue", 2, 2.4f, 40,
                        TR(isHome ? "career_md_home" : "career_md_away") + "  |  " +
                            TRF("career_matchday", {std::to_string(m_week)}),
                        style->GetColor(e_DecorationType_Bright2));
  centred(venue, centre, 2);

  const int homeGoals = isHome ? res.homeGoals : res.awayGoals;
  const int awayGoals = isHome ? res.awayGoals : res.homeGoals;
  auto* home = caption("md_home", 9, 4.6f, 30, homeName, style->GetColor(e_DecorationType_Bright1));
  home->SetPosition(centre - 6 - home->GetTextWidthPercent(), 9);
  auto* away = caption("md_away", 9, 4.6f, 30, awayName, style->GetColor(e_DecorationType_Bright1));
  away->SetPosition(centre + 6, 9);
  auto* score =
      caption("md_score", 8.2f, 6, 11,
              res.played ? std::to_string(homeGoals) + " - " + std::to_string(awayGoals) : "v",
              res.played ? style->GetColor(e_DecorationType_Bright1)
                         : style->GetColor(e_DecorationType_Bright2));
  centred(score, centre, 8.2f);

  if (!res.played) {
    auto* status =
        caption("cap_md_score_0", 18.5f, 2.8f, cardW - 4,
                TRF("career_md_status", {CareerStrategyLabel(save->activeStrategy),
                                         save->seasonForm.empty() ? "-" : save->seasonForm}),
                style->GetColor(e_DecorationType_Bright1));
    centred(status, centre, 18.5f);
  } else {
    // In SimulatedMatch "home" means the user's side and "away" the opponent.
    const bool win = res.homeGoals > res.awayGoals, draw = res.homeGoals == res.awayGoals;
    auto* outcome = caption("cap_md_score_0", 16.8f, 3.2f, 30,
                            TR(win    ? "career_md_win"
                               : draw ? "career_md_draw"
                                      : "career_md_loss"),
                            win    ? Vector3(110, 220, 120)
                            : draw ? style->GetColor(e_DecorationType_Bright2)
                                   : Vector3(235, 100, 100));
    centred(outcome, centre, 16.8f);
    std::string scorers;
    for (const auto& scorer : res.scorers)
      scorers += (scorers.empty() ? "" : ", ") + scorer;
    auto* scorersCap = caption(
        "cap_md_scorers_0", 21, 2.4f, cardW - 4,
        TRF("career_md_scorers", {scorers.empty() ? TR("career_inbox_no_scorers") : scorers}),
        style->GetColor(e_DecorationType_Bright1));
    centred(scorersCap, centre, 21);
    const int userPoss = res.homePossession;
    auto* stats =
        caption("cap_md_stats_0", 24.5f, 2.4f, cardW - 4,
                TRF("career_md_stats", {std::to_string(isHome ? res.homeShots : res.awayShots),
                                        std::to_string(isHome ? res.awayShots : res.homeShots),
                                        std::to_string(isHome ? userPoss : 100 - userPoss),
                                        std::to_string(isHome ? 100 - userPoss : userPoss)}),
                style->GetColor(e_DecorationType_Bright1));
    centred(stats, centre, 24.5f);
  }
  frame->AddView(m_card);
  m_card->Show();

  // The ways to play/simulate the fixture, side by side; Back below.
  fixtureGrid = new Gui2Grid(windowManager, "grid_matchday", 4, 50, 84, 8);
  Gui2Button* btnPlayTop =
      new Gui2Button(windowManager, "btn_md_playtop", 0, 0, 26, 4.5f, TR("career_md_play"));
  btnPlayTop->sig_OnClick.connect([this](...) { PlayMatch(); });
  btnPlayTop->SetActive(!IsDelegatingClubMode() && !res.played);
  fixtureGrid->AddView(btnPlayTop, 0, 0);
  Gui2Button* btnSimAllTop =
      new Gui2Button(windowManager, "btn_md_simalltop", 0, 0, 26, 4.5f, TR("career_md_simulate"));
  btnSimAllTop->sig_OnClick.connect([this](...) { SimulateAll(); });
  btnSimAllTop->SetActive(!res.played);
  fixtureGrid->AddView(btnSimAllTop, 0, 1);
  Gui2Button* btnQuickSim =
      new Gui2Button(windowManager, "btn_md_quicksim", 0, 0, 26, 4.5f, "Simular Rápido");
  btnQuickSim->sig_OnClick.connect([this](...) {
    SimulateAll();
    GoBack();
  });
  btnQuickSim->SetActive(!res.played);
  fixtureGrid->AddView(btnQuickSim, 0, 2);
  fixtureGrid->UpdateLayout(0.5f, 0.5f, 0.25f, 0.25f);
  frame->AddView(fixtureGrid);
  fixtureGrid->Show();

  m_back =
      new Gui2Button(windowManager, "btn_matchday_back", 31, 86, 30, 3.6f, TR("career_back_hub"));
  m_back->sig_OnClick.connect([this](...) { GoBack(); });
  frame->AddView(m_back);
  m_back->Show();

  if (res.played)
    m_back->SetFocus();
  else if (IsDelegatingClubMode())
    btnSimAllTop->SetFocus();
  else
    btnPlayTop->SetFocus();

  UpdateSummary();
}

void CareerMatchdayPage::SimulateMatch(int fixtureIndex) {
  if (fixtureIndex < 0 || fixtureIndex >= static_cast<int>(m_results.size()))
    return;
  if (m_results[fixtureIndex].played)
    return;

  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  const bool isHome =
      (fixtureIndex < static_cast<int>(m_isHome.size())) ? m_isHome[fixtureIndex] : true;
  SimulatedMatch res = CareerDatabase::GetInstance().SimulateMatchResult(
      m_opponents[fixtureIndex], std::to_string(m_opponentDBIDs[fixtureIndex]), isHome);
  if (!save ||
      !CareerDatabase::GetInstance().CompleteFixture(
          m_season, m_week, isHome, save->club.clubID, m_opponentDBIDs[fixtureIndex],
          m_opponents[fixtureIndex], res.homeGoals, res.awayGoals, res.scorers, res.assisters))
    return;
  m_results[fixtureIndex] = res;

  PopulateGrid();
}

void CareerMatchdayPage::SimulateAll() {
  for (int i = 0; i < static_cast<int>(m_results.size()); i++) {
    if (!m_results[i].played)
      SimulateMatch(i);
  }
}

void CareerMatchdayPage::PlayMatch() {
  PlayMatchFixture(0);
}

namespace {

// The career roster as the 3D match squad: the match squad the simulation
// uses as the starting eleven, then up to seven substitutes by rating.
SquadOverride CareerMatchSquad(CareerSave& save) {
  CareerSim::AssignRosterIdentities(save);
  std::vector<int> order = CareerSim::SelectMatchSquad(save);
  std::vector<int> bench;
  for (int i = 0; i < static_cast<int>(save.roster.size()); i++) {
    if (std::find(order.begin(), order.end(), i) == order.end())
      bench.push_back(i);
  }
  std::sort(bench.begin(), bench.end(),
            [&save](int a, int b) { return save.roster[a].ovr > save.roster[b].ovr; });
  if (bench.size() > 7)
    bench.resize(7);
  order.insert(order.end(), bench.begin(), bench.end());

  SquadOverride squad;
  squad.teamDatabaseID = save.club.clubID;
  for (int index : order) {
    const PlayerCareerState& career = save.roster[index];
    SquadOverridePlayer player;
    player.databaseID = career.databaseID;
    std::string name = career.name;
    name.erase(0, name.find_first_not_of(' '));
    const size_t space = name.find(' ');
    player.firstName = space == std::string::npos ? "" : name.substr(0, space);
    player.lastName = space == std::string::npos ? name : name.substr(space + 1);
    player.role = career.preferredPosition.empty() ? career.position : career.preferredPosition;
    player.baseStat = std::clamp(career.ovr / 100.0f, 0.3f, 0.99f);
    player.age = career.age;
    player.fitness = career.fitness;
    squad.players.push_back(player);
  }
  if (const PlayerCareerState* controlled = ControlledCareerPlayer(save))
    squad.lockedPlayerDatabaseID = controlled->databaseID;
  return squad;
}

}  // namespace

void CareerMatchdayPage::PlayMatchFixture(int fixtureIndex) {
  CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save || !CanPlayCareerMatch(*save) || fixtureIndex < 0 ||
      fixtureIndex >= static_cast<int>(m_opponents.size()))
    return;
  if (save->club.clubID <= 0)
    return;

  int teamDBID = save->club.clubID;
  int opponentDBID =
      (fixtureIndex < static_cast<int>(m_opponentDBIDs.size())) ? m_opponentDBIDs[fixtureIndex] : 1;
  bool isHome = (fixtureIndex < static_cast<int>(m_isHome.size())) ? m_isHome[fixtureIndex] : true;
  std::string oppName = m_opponents[fixtureIndex];

  // Arm pending fixture so GameOverPage updates career state on completion
  if (m_results[fixtureIndex].played ||
      !CareerDatabase::GetInstance().SetPendingFixture(isHome, teamDBID, opponentDBID, oppName,
                                                       m_season, m_week))
    return;

  // Setup controllers and team IDs:
  // Home team is always team 0 (first ID), Away team is always team 1 (second ID).
  // side -1 controls team 0, side 1 controls team 1.
  std::vector<SideSelection> sides(1);
  sides[0].controllerID = 0;
  {
    const std::vector<IHIDevice*>& controllers = GetControllers();
    const int activeJoyID = GetMenuTask()->GetActiveJoystickID();
    int fallbackGamepad = -1;
    for (int i = 0; i < static_cast<int>(controllers.size()); i++) {
      if (controllers.at(i)->GetDeviceType() == e_HIDeviceType_Gamepad) {
        if (fallbackGamepad < 0)
          fallbackGamepad = i;
        if (static_cast<HIDGamepad*>(controllers.at(i))->GetGamepadID() == activeJoyID) {
          sides[0].controllerID = i;
          fallbackGamepad = -1;
          break;
        }
      }
    }
    if (fallbackGamepad >= 0)
      sides[0].controllerID = fallbackGamepad;
  }
  // The career_match smoke test plays with the scripted gamepad: an idle
  // keyboard would leave the user's set pieces waiting for input.
  if (GetConfiguration()->GetBool("menu_smoke_test_gamepad_match", false)) {
    const std::vector<IHIDevice*>& controllers = GetControllers();
    for (int i = 0; i < static_cast<int>(controllers.size()); i++) {
      if (controllers.at(i)->IsScriptedInput())
        sides[0].controllerID = i;
    }
  }
  if (isHome) {
    sides[0].side = -1;  // user controls Home
    GetMenuTask()->SetTeamIDs(std::to_string(teamDBID), std::to_string(opponentDBID));
  } else {
    sides[0].side = 1;  // user controls Away
    GetMenuTask()->SetTeamIDs(std::to_string(opponentDBID), std::to_string(teamDBID));
  }
  GetMenuTask()->SetControllerSetup(sides);
  // Field the career squad, not the club's database squad; in Player mode the
  // controller stays on the user's footballer.
  SetSquadOverride(CareerMatchSquad(*save));

  Properties props;
  CreatePage((int)e_PageID_MatchOptions, props);
}

void CareerMatchdayPage::UpdateSummary() {
  // The season so far, from the save: counting only this visit's matches
  // showed "Matches: 0" next to a form guide full of results.
  const CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (summaryCaption && save) {
    const int played = save->seasonWins + save->seasonDraws + save->seasonLosses;
    summaryCaption->SetCaption(
        TRF("career_matchday_summary",
            {std::to_string(played), std::to_string(save->seasonWins),
             std::to_string(save->seasonDraws), std::to_string(save->seasonLosses),
             std::to_string(save->seasonGoalsFor), std::to_string(save->seasonGoalsAgainst)}));
  }
}

void CareerMatchdayPage::GoBack() {
  CreatePage(GetHubPageID());
}
