#include "gameplan.hpp"

#include "../main.hpp"
#include "career/career_database.hpp"
#include "mainmenu.hpp"
#include "utils/localization.hpp"

using namespace blunted;

namespace {

std::string FormatFitnessBar(int fitness) {
  const int filled = std::clamp((fitness + 10) / 20, 0, 5);
  std::string bar = "[";
  for (int i = 0; i < 5; i++)
    bar += (i < filled) ? "|" : ".";
  bar += "] " + int_to_str(fitness) + "%";
  return bar;
}

const PlayerCareerState* FindCareerPlayer(int databaseID) {
  if (!CareerDatabase::GetInstance().HasPendingFixture())
    return nullptr;
  const CareerSave* save = CareerDatabase::GetInstance().GetActiveSave();
  if (!save)
    return nullptr;
  for (const auto& p : save->roster) {
    if (p.databaseID == databaseID)
      return &p;
  }
  return nullptr;
}

bool IsCareerPlayerBlocked(int databaseID) {
  const PlayerCareerState* cp = FindCareerPlayer(databaseID);
  if (!cp)
    return false;
  return cp->suspendedMatches > 0 || cp->suspendedSeasons > 0 || cp->isOnLoan;
}

}  // namespace

GamePlanPage::GamePlanPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData) {
  teamID = pageData.properties->GetInt("teamID", 0);

  constexpr float xOffset = 10.0f;
  Match* match = GetGameTask()->GetMatch();
  if (match) {
    teamData = match->GetTeam(teamID)->GetTeamData();
  } else {
    int dbID = pageData.properties->GetInt("teamDatabaseID", 0);
    if (dbID <= 0)
      dbID = GetMenuTask()->GetTeamID(teamID);
    ownedTeamData = std::make_unique<TeamData>(dbID);
    teamData = ownedTeamData.get();
  }

  Gui2Frame* frame = new Gui2Frame(windowManager, "gameplan_frame", xOffset, 8, 80, 84, true);
  this->AddView(frame);
  frame->Show();

  Gui2Caption* header = new Gui2Caption(
      windowManager, "gameplan_header", 1.0f, 1, 78, 3,
      Localization::GetInstance().Translate("gameplan_header") + " - " + teamData->GetName());
  header->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  grid = new Gui2Grid(windowManager, "gameplan_grid", 1.0f, 5, 78, 77);
  gridNav = new Gui2Grid(windowManager, "gameplan_grid_navigation", 0.5f, 0, 78, 20);

  map = new Gui2PlanMap(windowManager, "gameplan_planmap", 0, 0, 78, 23, teamData);
  buttonLineup = new Gui2Button(windowManager, "gameplan_button_lineup", 0, 0, 38, 3,
                                Localization::GetInstance().Translate("gameplan_lineup"));
  buttonTactics = new Gui2Button(windowManager, "gameplan_button_tactics", 0, 0, 38, 3,
                                 Localization::GetInstance().Translate("gameplan_tactics"));
  buttonTakers = new Gui2Button(windowManager, "gameplan_button_takers", 0, 0, 38, 3,
                                "Cobradores (Falta / Escanteio / Pênalti)");
  Gui2Button* buttonFormation =
      new Gui2Button(windowManager, "gameplan_button_formation", 0, 0, 38, 3,
                     Localization::GetInstance().Translate("gameplan_formation"));

  buttonLineup->sig_OnClick.connect([this](...) { GoLineupMenu(); });
  buttonTactics->sig_OnClick.connect([this](...) { GoTacticsMenu(); });
  buttonTakers->sig_OnClick.connect([this](...) { GoTakersMenu(); });

  // "Formation" has no handler (dead button); keep it visibly disabled in every
  // build so it never reads as actionable.
  buttonFormation->SetActive(false);

  this->sig_OnClose.connect([this](...) { OnClose(); });

  frame->AddView(header);
  header->Show();

  frame->AddView(grid);
  gridNav->AddView(buttonLineup, 0, 0);
  gridNav->AddView(buttonTactics, 1, 0);
  gridNav->AddView(buttonTakers, 2, 0);
  gridNav->AddView(buttonFormation, 3, 0);
  gridNav->UpdateLayout(0.5);
  grid->AddView(map, 0, 0);
  grid->AddView(gridNav, 1, 0);

  grid->UpdateLayout(0.0);
  grid->Show();

  buttonLineup->SetFocus();

  this->Show();

  if (UpdateNonImportableDB()) {
    namedb = std::make_unique<Database>();
    bool dbSuccess = namedb->Load("databases/names.sqlite");
    if (!dbSuccess)
      Log(e_FatalError, "MainMenuPage", "GoImportDB", "Could not open database");
  } else {
    namedb = nullptr;
  }
}

GamePlanPage::~GamePlanPage() {}

void GamePlanPage::OnClose() {
  namedb.reset();
}

void GamePlanPage::Deactivate() {
  grid->RemoveView(1, 0);
}

void GamePlanPage::Reactivate() {
  grid->RemoveView(map);
  delete map;
  map = new Gui2PlanMap(windowManager, "gameplan_planmap", 0, 0, 78, 23, teamData);
  grid->AddView(map, 0, 0);

  grid->AddView(gridNav, 1, 0);
  grid->UpdateLayout(0.0);
  gridNav->Show();
  // Restore keyboard/gamepad focus after returning from a sub-menu, otherwise
  // navigation can be left dangling.
  buttonLineup->SetFocus();
}

Vector3 GamePlanPage::GetButtonColor(int id) {
  Vector3 color = windowManager->GetStyle()->GetColor(e_DecorationType_Bright1);
  if (id > 10)  // Substitutes: Gold/Warm
    color = windowManager->GetStyle()->GetColor(e_DecorationType_Bright2);
  if (id > 21)  // Reserves: Silver/Muted
    color = windowManager->GetStyle()->GetColor(e_DecorationType_Dark2);
  return color;
}

void GamePlanPage::GoLineupMenu() {
  Deactivate();

  lineupMenu = new GamePlanSubMenu(windowManager, buttonLineup, grid, "lineup_submenu");
  lineupMenu->sig_OnClose.connect([this](...) { SaveLineup(); });
  lineupMenu->sig_OnClose.connect([this](...) { Reactivate(); });

  Gui2Caption* startersHeader = new Gui2Caption(windowManager, "lineup_header_starters", 0.5f, 0.2f,
                                                36, 2.4f, "TITULARES (11)");
  startersHeader->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright1));
  lineupMenu->AddView(startersHeader);
  startersHeader->Show();

  Gui2Caption* benchHeader = new Gui2Caption(windowManager, "lineup_header_bench", 39.5f, 0.2f, 36,
                                             2.4f, "BANCO DE RESERVAS");
  benchHeader->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  lineupMenu->AddView(benchHeader);
  benchHeader->Show();

  const auto& playerData = teamData->GetPlayerData();
  for (unsigned int i = 0; i < playerData.size(); i++) {
    const bool isStarter = (i < 11);
    const int col = isStarter ? 0 : 1;
    const int row = isStarter ? static_cast<int>(i) : static_cast<int>(i - 11);
    std::string role = "[" + playerData.at(i)->GetRoleName() + "]";
    std::string name = playerData.at(i)->GetLastName();
    if (name.size() > 12)
      name = name.substr(0, 12);
    std::string ovr = "OVR " + int_to_str(playerData.at(i)->GetOverallRating());
    std::string fit = FormatFitnessBar(playerData.at(i)->GetFitness());
    std::string tag;
    const PlayerCareerState* cp = FindCareerPlayer(playerData.at(i)->GetDatabaseID());
    if (cp) {
      if (cp->suspendedSeasons > 0 || cp->suspendedMatches > 0)
        tag = " [SUSP]";
      else if (cp->isOnLoan)
        tag = " [EMP]";
      else if (cp->yellowCardsAccumulated > 0)
        tag = " [" + int_to_str(cp->yellowCardsAccumulated) + "AM]";
    }
    std::string label = role + " " + name + tag + " | " + ovr + " " + fit;
    Vector3 color = GetButtonColor(i);
    const int pFit = playerData.at(i)->GetFitness();
    if (cp && (cp->suspendedSeasons > 0 || cp->suspendedMatches > 0 || cp->isOnLoan))
      color = Vector3(235, 60, 60);
    else if (pFit < 50)
      color = Vector3(240, 85, 85);
    else if (pFit < 75)
      color = Vector3(245, 210, 75);
    Gui2Button* button = lineupMenu->AddButton(
        "playerbutton_id" + int_to_str(playerData.at(i)->GetDatabaseID()), label, row, col, color);
    button->sig_OnClick.connect([this](Gui2Button* btn) { LineupMenuOnClick(btn); });
    button->SetToggleable(true);
    if (i == 0)
      button->SetFocus();
  }

  lineupMenu->Show();
}

void GamePlanPage::LineupMenuOnClick(Gui2Button* button) {
  Gui2Button* selected = lineupMenu->GetToggledButton(button);
  if (selected) {
    int id1 = atoi(
        selected->GetName().substr(selected->GetName().rfind("id") + 2, std::string::npos).c_str());
    int id2 = atoi(
        button->GetName().substr(button->GetName().rfind("id") + 2, std::string::npos).c_str());

    int rowSelected = lineupMenu->GetGrid()->GetRow(selected);
    int colSelected = lineupMenu->GetGrid()->GetColumn(selected);
    int rowButton = lineupMenu->GetGrid()->GetRow(button);
    int colButton = lineupMenu->GetGrid()->GetColumn(button);
    assert(rowSelected != -1 && colSelected != -1 && rowButton != -1 && colButton != -1);

    // Block putting a suspended or loaned-out career player into the starting XI
    if ((colSelected == 0 && IsCareerPlayerBlocked(id2)) ||
        (colButton == 0 && IsCareerPlayerBlocked(id1))) {
      selected->SetToggled(false);
      button->SetToggled(false);
      return;
    }

    // switch players
    selected->SetToggled(false);
    button->SetToggled(false);

    const int idxSelected = (colSelected == 0) ? rowSelected : (11 + rowSelected);
    const int idxButton = (colButton == 0) ? rowButton : (11 + rowButton);

    lineupMenu->GetGrid()->RemoveView(rowSelected, colSelected);
    lineupMenu->GetGrid()->RemoveView(rowButton, colButton);
    lineupMenu->GetGrid()->AddView(button, rowSelected, colSelected);
    button->Show();
    button->SetColor(GetButtonColor(idxSelected));
    lineupMenu->GetGrid()->AddView(selected, rowButton, colButton);
    selected->Show();
    selected->SetColor(GetButtonColor(idxButton));
    lineupMenu->GetGrid()->UpdateLayout(0.35f);
    selected->SetFocus();

    teamData->SwitchPlayers(id1, id2);
    if (GetGameTask()->GetMatch()) {
      GetGameTask()->GetMatch()->GetTeam(teamID)->ApplySubstitution(id1, id2);
    }
  }
}

void GamePlanPage::SaveLineup() {
  if (UpdateNonImportableDB()) {
    // saves to temp names db, which is used when importing the actual db.

    const std::vector<Gui2Button*>& allButtons = lineupMenu->GetAllButtons();

    for (unsigned int i = 0; i < allButtons.size(); i++) {
      Gui2View* button = lineupMenu->GetGrid()->FindView(i, 0);
      int id = atoi(
          button->GetName().substr(button->GetName().rfind("id") + 2, std::string::npos).c_str());
      PlayerData* playerData = teamData->GetPlayerDataByDatabaseID(id);
      unsigned int formationorder = i;

      // find player
      auto result = namedb->Query("select id from playernames where fakefirstname = " +
                                  SqlString(playerData->GetFirstName()) + " and fakelastname = " +
                                  SqlString(playerData->GetLastName()) + " limit 1;");
      int playerDatabaseID = -1;
      if (result->data.size() > 0) {
        playerDatabaseID = atoi(result->data.at(0).at(0).c_str());
        result =
            namedb->Query("update playernames set formationorder = " + int_to_str(formationorder) +
                          " where id = " + int_to_str(playerDatabaseID) + ";");
      } else {  // player does not yet exist in namedb
        if (Verbose())
          printf("WARNING: player does not exist in namedb: %s %s\n",
                 playerData->GetFirstName().c_str(), playerData->GetLastName().c_str());
      }
    }
  }

  teamData->SaveLineup();
}

void GamePlanPage::GoTacticsMenu() {
  Deactivate();

  tacticsSliders.clear();  // could still be here from previous tactics subpage visit. should clear
                           // this on leaving page but we have no mechanism to do so (<- todo, could
                           // use onclose probably)

  tacticsMenu = new GamePlanSubMenu(windowManager, buttonTactics, grid, "tactics_submenu");
  tacticsMenu->sig_OnClose.connect([this](...) { SaveTactics(); });
  tacticsMenu->sig_OnClose.connect([this](...) { Reactivate(); });

  const Properties& userProps = teamData->GetTactics().userProperties;
  const map_Properties* userPropMap = userProps.GetProperties();
  const Properties& factoryProps = teamData->GetTactics().factoryProperties;
  const map_Properties* factoryPropMap = factoryProps.GetProperties();

  map_Properties::const_iterator iter = userPropMap->begin();
  int i = 0;
  while (iter != userPropMap->end()) {
    const std::string& tacticName = (*iter).first;
    if (Verbose())
      printf("adding %s\n", tacticName.c_str());
    TacticsSlider slider;
    slider.id = i;
    slider.tacticName = tacticName;
    slider.widget = tacticsMenu->AddSlider(
        "tacticsslider_" + slider.tacticName,
        teamData->GetTactics().humanReadableNames.Get(slider.tacticName.c_str(), slider.tacticName),
        i, 0);
    slider.widget->AddHelperValue(Vector3(80, 80, 250), "factory default for this team",
                                  factoryProps.GetReal(slider.tacticName.c_str()));
    slider.widget->SetValue(userProps.GetReal(slider.tacticName.c_str()));
    slider.widget->sig_OnChange.connect(
        [this, id = slider.id](Gui2Slider* s) { TacticsMenuOnChange(s, id); });
    if (i == 0)
      slider.widget->SetFocus();
    tacticsSliders.push_back(slider);
    i++;
    iter++;
  }

  tacticsMenu->Show();
}

void GamePlanPage::SaveTactics() {
  if (UpdateNonImportableDB()) {
    // saves to temp names db, which is used when importing the actual db.

    std::string tactics_xml;

    for (unsigned int i = 0; i < tacticsSliders.size(); i++) {
      tactics_xml += "<" + tacticsSliders.at(i).tacticName + ">" +
                     real_to_str(tacticsSliders.at(i).widget->GetValue()) + "</" +
                     tacticsSliders.at(i).tacticName + ">\n";
    }
    printf("tactics:\n%s\n", tactics_xml.c_str());

    // find club
    auto result = namedb->Query("select id from clubnames where faketargetname = " +
                                SqlString(teamData->GetName()) + " limit 1;");
    int teamDatabaseID = -1;
    if (result->data.size() > 0) {
      teamDatabaseID = atoi(result->data.at(0).at(0).c_str());
      result = namedb->Query("update clubnames set tactics_xml = \"" + tactics_xml +
                             "\" where id = " + int_to_str(teamDatabaseID) + ";");
    } else {  // team does not yet exist in namedb
      if (Verbose())
        printf("WARNING: team does not exist in namedb: %s\n", teamData->GetName().c_str());
    }
  }

  teamData->SaveTactics();
}

void GamePlanPage::TacticsMenuOnChange(Gui2Slider* slider, int id) {
  // printf("slider %i (%s) altered\n", id, slider->GetName().c_str());
  Properties& userProps = teamData->GetTacticsWritable().userProperties;
  userProps.Set(tacticsSliders.at(id).tacticName.c_str(), tacticsSliders.at(id).widget->GetValue());
}

void GamePlanPage::GoTakersMenu() {
  Deactivate();

  takersMenu = new GamePlanSubMenu(windowManager, buttonTakers, grid, "takers_submenu");
  takersMenu->sig_OnClose.connect([this](...) { Reactivate(); });

  const auto& pd = teamData->GetPlayerData();
  const int starterCount = std::min(11, static_cast<int>(pd.size()));
  if (starterCount <= 0) {
    takersMenu->Show();
    return;
  }

  const std::string pfx = "team" + int_to_str(teamData->GetDatabaseID()) + "_";
  penaltyTakerIdx =
      GetConfiguration()->GetInt((pfx + "penalty_taker").c_str(), std::min(10, starterCount - 1)) %
      starterCount;
  freekickTakerIdx =
      GetConfiguration()->GetInt((pfx + "freekick_taker").c_str(), std::min(8, starterCount - 1)) %
      starterCount;
  cornerTakerIdx =
      GetConfiguration()->GetInt((pfx + "corner_taker").c_str(), std::min(7, starterCount - 1)) %
      starterCount;

  auto labelFor = [&](const std::string& role, int idx) {
    return role + ": " + pd.at(idx)->GetLastName() + " (OVR " +
           int_to_str(pd.at(idx)->GetOverallRating()) + ")";
  };

  const Vector3 btnColor = windowManager->GetStyle()->GetColor(e_DecorationType_Bright1);
  Gui2Button* btnPen =
      takersMenu->AddButton("taker_pen", labelFor("Pênalti", penaltyTakerIdx), 0, 0, btnColor);
  Gui2Button* btnFk =
      takersMenu->AddButton("taker_fk", labelFor("Falta", freekickTakerIdx), 1, 0, btnColor);
  Gui2Button* btnCor =
      takersMenu->AddButton("taker_cor", labelFor("Escanteio", cornerTakerIdx), 2, 0, btnColor);

  btnPen->sig_OnClick.connect([this, btnPen, starterCount, pfx, labelFor](...) {
    penaltyTakerIdx = (penaltyTakerIdx + 1) % starterCount;
    GetConfiguration()->SetInt((pfx + "penalty_taker").c_str(), penaltyTakerIdx);
    GetConfiguration()->SaveFile(GetConfigFilename());
    btnPen->SetCaption(labelFor("Pênalti", penaltyTakerIdx));
  });
  btnFk->sig_OnClick.connect([this, btnFk, starterCount, pfx, labelFor](...) {
    freekickTakerIdx = (freekickTakerIdx + 1) % starterCount;
    GetConfiguration()->SetInt((pfx + "freekick_taker").c_str(), freekickTakerIdx);
    GetConfiguration()->SaveFile(GetConfigFilename());
    btnFk->SetCaption(labelFor("Falta", freekickTakerIdx));
  });
  btnCor->sig_OnClick.connect([this, btnCor, starterCount, pfx, labelFor](...) {
    cornerTakerIdx = (cornerTakerIdx + 1) % starterCount;
    GetConfiguration()->SetInt((pfx + "corner_taker").c_str(), cornerTakerIdx);
    GetConfiguration()->SaveFile(GetConfigFilename());
    btnCor->SetCaption(labelFor("Escanteio", cornerTakerIdx));
  });

  btnPen->SetFocus();
  takersMenu->Show();
}
