#include "matchoptions.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "../../data/teamdata.hpp"
#include "../../hid/gamepad.hpp"
#include "../../managers/usereventmanager.hpp"
#include "../pagefactory.hpp"
#include "main.hpp"
#include "onthepitch/matchduration.hpp"
#include "utils/difficulty.hpp"
#include "utils/localization.hpp"

using namespace blunted;

namespace {

constexpr unsigned long kMenuSmokeAdvanceDelay_ms = 250;

bool MenuSmokeQuickMatchEnabled() {
  return GetConfiguration()->GetBool("menu_smoke_test_quick_match", false);
}

bool MenuSmokeFullMatchEnabled() {
  return GetConfiguration()->GetBool("menu_smoke_test_full_match", false);
}

bool MenuSmokeAutoQuickMatchEnabled() {
  return MenuSmokeQuickMatchEnabled() || MenuSmokeFullMatchEnabled();
}

std::string ResolvePrematchLogo(const std::string& rel) {
  if (!rel.empty()) {
    if (std::filesystem::is_regular_file(rel))
      return rel;
    std::filesystem::path p = std::filesystem::path("databases/default") / rel;
    if (std::filesystem::is_regular_file(p))
      return p.generic_string();
  }
  return "media/menu/league.png";
}

std::string ResolvePrematchKit(const std::string& kitUrl, int kitNum) {
  if (!kitUrl.empty()) {
    std::string candidate = kitUrl + "_kit_0" + int_to_str(kitNum) + ".png";
    if (std::filesystem::is_regular_file(candidate))
      return candidate;
    std::filesystem::path p = std::filesystem::path("databases/default") / candidate;
    if (std::filesystem::is_regular_file(p))
      return p.generic_string();
  }
  return "media/objects/players/textures/kit_template.png";
}

}  // namespace

MatchOptionsPage::MatchOptionsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      buttonStart(nullptr),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  const int tid0 = atoi(GetMenuTask()->GetTeamID(0).c_str());
  const int tid1 = atoi(GetMenuTask()->GetTeamID(1).c_str());
  TeamData td0(tid0 > 0 ? tid0 : 1);
  TeamData td1(tid1 > 0 ? tid1 : 2);

  // --- TOP HEADER: Competition & Clubs Side-by-Side ---
  Gui2Frame* topBar = new Gui2Frame(windowManager, "prematch_topbar", 2, 2, 96, 12, true);
  this->AddView(topBar);
  topBar->Show();

  Gui2Image* logo0 = new Gui2Image(windowManager, "pm_logo_0", 4, 1.5f, 6.5f, 9.0f);
  logo0->LoadImage(ResolvePrematchLogo(td0.GetLogoUrl()));
  topBar->AddView(logo0);
  logo0->Show();

  Gui2Caption* name0 =
      new Gui2Caption(windowManager, "pm_name_0", 12, 3.8f, 30, 4.0f, td0.GetName() + " (Casa)");
  name0->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  topBar->AddView(name0);
  name0->Show();

  Gui2Caption* vsCap = new Gui2Caption(windowManager, "pm_vs", 45, 3.5f, 6, 4.0f, "VS");
  vsCap->SetColor(Vector3(255, 255, 255));
  topBar->AddView(vsCap);
  vsCap->Show();

  Gui2Caption* name1 =
      new Gui2Caption(windowManager, "pm_name_1", 54, 3.8f, 30, 4.0f, td1.GetName() + " (Fora)");
  name1->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  topBar->AddView(name1);
  name1->Show();

  Gui2Image* logo1 = new Gui2Image(windowManager, "pm_logo_1", 86, 1.5f, 6.5f, 9.0f);
  logo1->LoadImage(ResolvePrematchLogo(td1.GetLogoUrl()));
  topBar->AddView(logo1);
  logo1->Show();

  // --- LEFT & RIGHT KIT PANELS ---
  for (int t = 0; t < 2; t++) {
    const float px = (t == 0) ? 2.0f : 74.0f;
    Gui2Frame* kitBox =
        new Gui2Frame(windowManager, "pm_kitbox_" + int_to_str(t), px, 15.5f, 24, 50, true);
    this->AddView(kitBox);
    kitBox->Show();

    Gui2Caption* kHdr = new Gui2Caption(windowManager, "pm_khdr_" + int_to_str(t), 1.5f, 1.5f, 21,
                                        3.0f, (t == 0) ? td0.GetName() : td1.GetName());
    kHdr->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
    kitBox->AddView(kHdr);
    kHdr->Show();

    kitPreview[t] = new Gui2Image(windowManager, "pm_kimg_" + int_to_str(t), 4.5f, 6.0f, 15, 20);
    kitBox->AddView(kitPreview[t]);
    kitPreview[t]->Show();

    kitLabel[t] =
        new Gui2Caption(windowManager, "pm_klbl_" + int_to_str(t), 1.5f, 28.0f, 21, 3.5f, "");
    kitBox->AddView(kitLabel[t]);
    kitLabel[t]->Show();

    Gui2Button* btnSwapKit = new Gui2Button(windowManager, "pm_kbtn_" + int_to_str(t), 1.5f, 34.0f,
                                            21, 4.0f, "Trocar Uniforme");
    btnSwapKit->sig_OnClick.connect([this, t](...) {
      int cur = GetMenuTask()->GetTeamKitNum(t);
      GetMenuTask()->SetTeamKitNum(t, (cur == 1) ? 2 : 1);
      RefreshKitPreview(t);
    });
    kitBox->AddView(btnSwapKit);
    btnSwapKit->Show();

    Gui2Button* btnPlan = new Gui2Button(windowManager, "pm_pbtn_" + int_to_str(t), 1.5f, 40.0f, 21,
                                         4.0f, "Plano de Jogo");
    btnPlan->sig_OnClick.connect([this, t](...) { GoGamePlan(t); });
    kitBox->AddView(btnPlan);
    btnPlan->Show();

    RefreshKitPreview(t);
  }

  // --- CENTER PANEL: 11 STARTERS LINEUP + SETTINGS ---
  Gui2Frame* centerBox = new Gui2Frame(windowManager, "pm_center", 27.5f, 15.5f, 45, 50, true);
  this->AddView(centerBox);
  centerBox->Show();

  lineupTitle = new Gui2Caption(windowManager, "pm_lineup_title", 2, 1.5f, 41, 3.0f, "");
  lineupTitle->SetColor(windowManager->GetStyle()->GetColor(e_DecorationType_Bright2));
  centerBox->AddView(lineupTitle);
  lineupTitle->Show();

  lineupCaption = new Gui2Caption(windowManager, "pm_lineup_list", 2, 5.5f, 41, 31, "");
  centerBox->AddView(lineupCaption);
  lineupCaption->Show();

  Gui2Button* btnToggleTeam = new Gui2Button(windowManager, "pm_toggle_team", 2, 38.0f, 41, 3.5f,
                                             "Alternar Time (L1 / R1)");
  btnToggleTeam->sig_OnClick.connect([this](...) {
    m_shownTeam = 1 - m_shownTeam;
    RefreshLineupList();
  });
  centerBox->AddView(btnToggleTeam);
  btnToggleTeam->Show();

  RefreshLineupList();

  // --- BOTTOM ACTION BAR & SLIDERS ---
  Gui2Frame* bottomBar = new Gui2Frame(windowManager, "pm_bottom", 2, 67.0f, 96, 26, true);
  this->AddView(bottomBar);
  bottomBar->Show();

  difficultySlider = new Gui2Slider(windowManager, "matchoptions_slider_difficulty", 2, 2, 44, 5.5f,
                                    TR("match_difficulty"));
  difficultySlider->SetQuantization(5);
  difficultySlider->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                   _default_Difficulty);
  bottomBar->AddView(difficultySlider);
  difficultySlider->Show();

  matchDurationSlider = new Gui2Slider(windowManager, "matchoptions_slider_matchduration", 50, 2,
                                       44, 5.5f, TR("match_duration"));
  matchDurationSlider->SetQuantization(kMatchDurationSliderSteps);
  matchDurationSlider->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                      MatchDurationSliderFromMinutes(kDefaultMatchDurationMinutes));
  bottomBar->AddView(matchDurationSlider);
  matchDurationSlider->Show();

  float difficulty = GetConfiguration()->GetReal("match_difficulty", _default_Difficulty);
  float matchDurationMinutes = kDefaultMatchDurationMinutes;
  if (GetConfiguration()->Exists("match_duration_minutes")) {
    matchDurationMinutes =
        GetConfiguration()->GetReal("match_duration_minutes", kDefaultMatchDurationMinutes);
  } else {
    matchDurationMinutes = MatchDurationMinutesFromLegacySlider(
        GetConfiguration()->GetReal("match_duration", _default_MatchDuration));
  }
  difficultySlider->SetValue(difficulty);
  matchDurationSlider->SetValue(MatchDurationSliderFromMinutes(matchDurationMinutes));
  UpdateDifficultyCaption();
  UpdateMatchDurationCaption();
  difficultySlider->sig_OnChange.connect([this](Gui2Slider*) { UpdateDifficultyCaption(); });
  matchDurationSlider->sig_OnChange.connect([this](Gui2Slider*) { UpdateMatchDurationCaption(); });

  Gui2Grid* btnGrid = new Gui2Grid(windowManager, "pm_btngrid", 2, 13.0f, 92, 8);
  buttonStart =
      new Gui2Button(windowManager, "matchoptions_button_start", 0, 0, 28, 4.5f, "INÍCIO (JOGAR)");
  buttonStart->SetColor(Vector3(255, 95, 165));
  buttonStart->sig_OnClick.connect([this](...) { GoLoadingMatchPage(); });

  Gui2Button* btnGP1 = new Gui2Button(windowManager, "matchoptions_button_gameplan1", 0, 0, 28,
                                      4.5f, "Plano de Jogo (Casa)");
  btnGP1->sig_OnClick.connect([this](...) { GoGamePlan(0); });

  Gui2Button* btnBack =
      new Gui2Button(windowManager, "matchoptions_button_back", 0, 0, 28, 4.5f, TR("action_back"));
  btnBack->sig_OnClick.connect([this](...) { GoBack(); });

  btnGrid->AddView(buttonStart, 0, 0);
  btnGrid->AddView(btnGP1, 0, 1);
  btnGrid->AddView(btnBack, 0, 2);
  btnGrid->UpdateLayout(0.5f);
  bottomBar->AddView(btnGrid);
  btnGrid->Show();

  Gui2Caption* legend = new Gui2Caption(windowManager, "pm_legend", 2, 94.5f, 96, 3.0f,
                                        "X Confirmar   |   O Voltar   |   L1 / R1 Alternar Elenco  "
                                        " |   Trocar Uniformes nas laterais");
  this->AddView(legend);
  legend->Show();

  buttonStart->SetFocus();
  this->Show();
}

MatchOptionsPage::~MatchOptionsPage() {}

void MatchOptionsPage::RefreshKitPreview(int teamIndex) {
  const int tid = atoi(GetMenuTask()->GetTeamID(teamIndex).c_str());
  TeamData td(tid > 0 ? tid : (teamIndex + 1));
  const int knum = GetMenuTask()->GetTeamKitNum(teamIndex);
  if (kitPreview[teamIndex])
    kitPreview[teamIndex]->LoadImage(ResolvePrematchKit(td.GetKitUrl(), knum));
  if (kitLabel[teamIndex])
    kitLabel[teamIndex]->SetCaption(knum == 1 ? "Uniforme 1 (Titular)" : "Uniforme 2 (Reserva)");
}

void MatchOptionsPage::RefreshLineupList() {
  const int tid = atoi(GetMenuTask()->GetTeamID(m_shownTeam).c_str());
  TeamData td(tid > 0 ? tid : (m_shownTeam + 1));
  if (lineupTitle)
    lineupTitle->SetCaption("11 TITULARES — " + td.GetName());

  std::string listStr;
  const auto& pds = td.GetPlayerData();
  const int count = std::min(11, static_cast<int>(pds.size()));
  for (int i = 0; i < count; i++) {
    const auto& pd = pds[i];
    std::string roleTag = (pd->GetRoleName() == "GK") ? " (GO)" : (i == 1 ? " (C)" : "");
    listStr += int_to_str(i + 1) + ". [" + pd->GetRoleName() + "] " + pd->GetLastName() + roleTag +
               "  OVR " + int_to_str(pd->GetOverallRating()) + "\n";
  }
  if (lineupCaption)
    lineupCaption->SetCaption(listStr);
}

void MatchOptionsPage::ProcessJoystickEvent(JoystickEvent* event) {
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
      if (l1 || r1) {
        m_shownTeam = 1 - m_shownTeam;
        RefreshLineupList();
        return;
      }
    }
  }
  Gui2Page::ProcessJoystickEvent(event);
}

void MatchOptionsPage::UpdateMatchDurationCaption() {
  const int minutes =
      static_cast<int>(std::round(MatchDurationMinutesFromSlider(matchDurationSlider->GetValue())));
  matchDurationSlider->SetCaption(TR("match_duration"));
  matchDurationSlider->SetValueText(TRF("match_duration_minutes_value", {std::to_string(minutes)}));
}

void MatchOptionsPage::UpdateDifficultyCaption() {
  difficultySlider->SetCaption(TR("match_difficulty"));
  difficultySlider->SetValueText(GetDifficultyName(difficultySlider->GetValue()));
}

void MatchOptionsPage::Process() {
  Gui2Page::Process();

  if (!autoAdvanceTriggered && MenuSmokeAutoQuickMatchEnabled() &&
      EnvironmentManager::GetInstance().GetTime_ms() >=
          pageCreatedTime_ms + kMenuSmokeAdvanceDelay_ms) {
    autoAdvanceTriggered = true;
    printf("[menu-smoke] Match options confirmed, starting match load\n");
    GoLoadingMatchPage();
  }
}

void MatchOptionsPage::GoGamePlan(int teamIndex) {
  Properties properties;
  properties.Set("teamID", teamIndex);
  properties.Set("teamDatabaseID", GetMenuTask()->GetTeamID(teamIndex));
  CreatePage((int)e_PageID_GamePlan, properties);
}

void MatchOptionsPage::GoLoadingMatchPage() {
  GetConfiguration()->Set("match_difficulty", difficultySlider->GetValue());
  GetConfiguration()->Set("match_duration_minutes",
                          MatchDurationMinutesFromSlider(matchDurationSlider->GetValue()));
  GetConfiguration()->SaveFile(GetConfigFilename());

  this->Exit();

  Properties properties;
  windowManager->GetPageFactory()->CreatePage((int)e_PageID_LoadingMatch, properties, 0);

  delete this;
}
