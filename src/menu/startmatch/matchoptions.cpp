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

// Draws a crisp, proportional featured player silhouette wearing the selected kit (Home or Away).
void DrawFeaturedPlayerKit(const boost::intrusive_ptr<Image2D>& img, const Vector3& c1,
                           const Vector3& c2, int kitNum) {
  if (!img)
    return;
  const int w = static_cast<int>(img->GetSize().coords[0]);
  const int h = static_cast<int>(img->GetSize().coords[1]);
  if (w <= 4 || h <= 4)
    return;

  // Background subtle spotlight gradient
  img->DrawRectangle(0, 0, w, h, Vector3(10, 34, 22), 180);
  img->DrawRectangle(0, h - 4, w, 4, Vector3(236, 48, 132), 255);

  // Swap primary/secondary for Away kit (kitNum == 2) with high contrast fallback
  Vector3 primary = (kitNum == 1) ? c1 : c2;
  Vector3 secondary = (kitNum == 1) ? c2 : c1;
  if ((primary - secondary).GetLength() < 40.0f) {
    secondary = (primary.coords[0] + primary.coords[1] + primary.coords[2] > 380.0f)
                    ? Vector3(18, 28, 24)
                    : Vector3(245, 248, 246);
  }

  const int cx = w / 2;
  const Vector3 skin(210, 165, 130);
  const Vector3 hair(28, 22, 20);

  // Head & hair
  const int headW = std::max(14, w / 5);
  const int headH = std::max(16, h / 6);
  const int headY = h / 12;
  img->DrawRectangle(cx - headW / 2, headY, headW, headH, skin, 255);
  img->DrawRectangle(cx - headW / 2, headY, headW, std::max(4, headH / 3), hair, 255);

  // Neck
  const int neckW = std::max(8, headW / 2);
  img->DrawRectangle(cx - neckW / 2, headY + headH, neckW, std::max(6, h / 24), skin, 255);

  // Jersey torso & sleeves
  const int torsoY = headY + headH + std::max(6, h / 24);
  const int torsoW = std::max(30, static_cast<int>(w * 0.44f));
  const int torsoH = std::max(36, static_cast<int>(h * 0.34f));
  const int sleeveW = std::max(12, static_cast<int>(w * 0.14f));
  const int sleeveH = std::max(22, static_cast<int>(torsoH * 0.52f));

  // Left & Right sleeves + arms
  img->DrawRectangle(cx - torsoW / 2 - sleeveW, torsoY, sleeveW, sleeveH, primary, 255);
  img->DrawRectangle(cx - torsoW / 2 - sleeveW, torsoY + sleeveH - 4, sleeveW, 4, secondary, 255);
  img->DrawRectangle(cx - torsoW / 2 - sleeveW + 2, torsoY + sleeveH, std::max(6, sleeveW - 4),
                     torsoH - sleeveH + 8, skin, 255);

  img->DrawRectangle(cx + torsoW / 2, torsoY, sleeveW, sleeveH, primary, 255);
  img->DrawRectangle(cx + torsoW / 2, torsoY + sleeveH - 4, sleeveW, 4, secondary, 255);
  img->DrawRectangle(cx + torsoW / 2 + 2, torsoY + sleeveH, std::max(6, sleeveW - 4),
                     torsoH - sleeveH + 8, skin, 255);

  // Torso body + collar + chest stripe
  img->DrawRectangle(cx - torsoW / 2, torsoY, torsoW, torsoH, primary, 255);
  img->DrawRectangle(cx - neckW / 2 - 2, torsoY, neckW + 4, 5, secondary, 255);
  img->DrawRectangle(cx - torsoW / 2, torsoY + torsoH / 3, torsoW, std::max(6, torsoH / 7),
                     secondary, 235);

  // Shorts
  const int shortsY = torsoY + torsoH;
  const int shortsH = std::max(18, static_cast<int>(h * 0.16f));
  img->DrawRectangle(cx - torsoW / 2, shortsY, torsoW, shortsH, secondary, 255);
  img->DrawRectangle(cx - 2, shortsY + shortsH / 2, 4, shortsH / 2, Vector3(10, 34, 22), 200);

  // Legs & socks
  const int legY = shortsY + shortsH;
  const int legW = std::max(8, torsoW / 3);
  const int legH = std::max(16, h - legY - 8);
  const int sockTop = legY + legH / 3;
  img->DrawRectangle(cx - torsoW / 2 + 3, legY, legW, legH / 3, skin, 255);
  img->DrawRectangle(cx - torsoW / 2 + 3, sockTop, legW, std::max(6, legH * 2 / 3), primary, 255);
  img->DrawRectangle(cx + torsoW / 2 - legW - 3, legY, legW, legH / 3, skin, 255);
  img->DrawRectangle(cx + torsoW / 2 - legW - 3, sockTop, legW, std::max(6, legH * 2 / 3), primary,
                     255);

  img->OnChange();
}

const char* kStadiumNames[] = {"Maracanã (Noite)", "Morumbi (Dia)", "Santiago Bernabéu (Noite)",
                               "Wembley (Tarde)"};

}  // namespace

MatchOptionsPage::MatchOptionsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData)
    : Gui2Page(windowManager, pageData),
      buttonStart(nullptr),
      pageCreatedTime_ms(EnvironmentManager::GetInstance().GetTime_ms()),
      autoAdvanceTriggered(false) {
  const int tid0 = GetMenuTask()->GetTeamID(0);
  const int tid1 = GetMenuTask()->GetTeamID(1);
  TeamData td0(tid0 > 0 ? tid0 : 1);
  TeamData td1(tid1 > 0 ? tid1 : 2);

  // --- TOP CENTRAL HEADER: Competition, Crests & Club Names ---
  Gui2Frame* topBar = new Gui2Frame(windowManager, "prematch_topbar", 2, 1.5f, 96, 12.5f, true);
  this->AddView(topBar);
  topBar->Show();

  Gui2Caption* compCap =
      new Gui2Caption(windowManager, "pm_comp", 30, 0.8f, 36, 2.8f, "PARTIDA OFICIAL  •  PRÉ-JOGO");
  compCap->SetTextType(e_TextType_Title);
  compCap->SetColor(Vector3(255, 95, 165));
  compCap->SetPosition(48.0f - compCap->GetTextWidthPercent() * 0.5f, 0.8f);
  topBar->AddView(compCap);
  compCap->Show();

  Gui2Image* logo0 = new Gui2Image(windowManager, "pm_logo_0", 11, 3.8f, 5.2f, 7.6f);
  logo0->LoadImage(ResolvePrematchLogo(td0.GetLogoUrl()));
  topBar->AddView(logo0);
  logo0->Show();

  Gui2Caption* name0 =
      new Gui2Caption(windowManager, "pm_name_0", 18, 5.2f, 24, 4.2f, td0.GetName());
  name0->SetTextType(e_TextType_Title);
  name0->SetColor(Vector3(255, 255, 255));
  topBar->AddView(name0);
  name0->Show();

  Gui2Caption* vsCap = new Gui2Caption(windowManager, "pm_vs", 45, 5.0f, 6, 4.4f, "X");
  vsCap->SetTextType(e_TextType_Title);
  vsCap->SetColor(Vector3(255, 95, 165));
  vsCap->SetPosition(48.0f - vsCap->GetTextWidthPercent() * 0.5f, 5.0f);
  topBar->AddView(vsCap);
  vsCap->Show();

  Gui2Caption* name1 =
      new Gui2Caption(windowManager, "pm_name_1", 54, 5.2f, 24, 4.2f, td1.GetName());
  name1->SetTextType(e_TextType_Title);
  name1->SetColor(Vector3(255, 255, 255));
  topBar->AddView(name1);
  name1->Show();

  Gui2Image* logo1 = new Gui2Image(windowManager, "pm_logo_1", 79.5f, 3.8f, 5.2f, 7.6f);
  logo1->LoadImage(ResolvePrematchLogo(td1.GetLogoUrl()));
  topBar->AddView(logo1);
  logo1->Show();

  // --- LEFT & RIGHT SIDES: Large Featured Player + Live Selected Uniform ---
  for (int t = 0; t < 2; t++) {
    const float px = (t == 0) ? 2.0f : 76.0f;
    TeamData& td = (t == 0) ? td0 : td1;

    Gui2Frame* kitBox =
        new Gui2Frame(windowManager, "pm_kitbox_" + int_to_str(t), px, 15.2f, 22, 55, true);
    this->AddView(kitBox);
    kitBox->Show();

    std::string starName = td.GetName();
    int starOvr = 75;
    if (td.GetPlayerNum() > 0) {
      int bestIdx = 0;
      for (int p = 0; p < std::min(11, td.GetPlayerNum()); p++) {
        if (td.GetPlayerData(p)->GetOverallRating() >
            td.GetPlayerData(bestIdx)->GetOverallRating()) {
          bestIdx = p;
        }
      }
      starName = td.GetPlayerData(bestIdx)->GetLastName();
      starOvr = td.GetPlayerData(bestIdx)->GetOverallRating();
    }

    Gui2Caption* starCap = new Gui2Caption(windowManager, "pm_star_" + int_to_str(t), 1.5f, 1.2f,
                                           19, 3.0f, starName + "  •  OVR " + int_to_str(starOvr));
    starCap->SetColor(Vector3(255, 195, 225));
    kitBox->AddView(starCap);
    starCap->Show();

    kitPreview[t] = new Gui2Image(windowManager, "pm_kimg_" + int_to_str(t), 1.5f, 5.0f, 19, 41.5f);
    kitBox->AddView(kitPreview[t]);
    kitPreview[t]->Show();

    btnKitToggle[t] =
        new Gui2Button(windowManager, "pm_kbtn_" + int_to_str(t), 1.5f, 48.0f, 19, 5.2f, "");
    btnKitToggle[t]->SetCardStyle(true);
    btnKitToggle[t]->sig_OnClick.connect([this, t](...) {
      int cur = GetMenuTask()->GetTeamKitNum(t);
      GetMenuTask()->SetTeamKitNum(t, (cur == 1) ? 2 : 1);
      RefreshKitPreview(t);
    });
    kitBox->AddView(btnKitToggle[t]);
    btnKitToggle[t]->Show();

    RefreshKitPreview(t);
  }

  // --- CENTER PANEL: Perfectly Aligned Dual-Column 11 Starters ---
  Gui2Frame* centerBox = new Gui2Frame(windowManager, "pm_center", 25.2f, 15.2f, 49.6f, 55, true);
  this->AddView(centerBox);
  centerBox->Show();

  Gui2Caption* lineupHdr = new Gui2Caption(windowManager, "pm_lineup_hdr", 2, 1.0f, 45.6f, 3.0f,
                                           "11 TITULARES  •  L1 / R1 ALTERNAR FOCO");
  lineupHdr->SetTextType(e_TextType_Title);
  lineupHdr->SetColor(Vector3(255, 95, 165));
  centerBox->AddView(lineupHdr);
  lineupHdr->Show();

  for (int c = 0; c < 2; c++) {
    const float cx = (c == 0) ? 1.8f : 25.6f;
    colHeader[c] = new Gui2Caption(windowManager, "pm_colhdr_" + int_to_str(c), cx, 4.6f, 22.2f,
                                   3.0f, (c == 0) ? td0.GetName() : td1.GetName());
    centerBox->AddView(colHeader[c]);
    colHeader[c]->Show();

    for (int r = 0; r < 11; r++) {
      lineupRows[c][r] =
          new Gui2Caption(windowManager, "pm_row_" + int_to_str(c) + "_" + int_to_str(r), cx,
                          8.6f + static_cast<float>(r) * 4.0f, 22.2f, 2.8f, "");
      lineupRows[c][r]->SetColor(Vector3(255, 255, 255));
      centerBox->AddView(lineupRows[c][r]);
      lineupRows[c][r]->Show();
    }
  }

  RefreshLineupColumns();

  // --- BOTTOM BAR: 5 Large Rectangular Cards (PES Reference) ---
  Gui2Frame* bottomBar = new Gui2Frame(windowManager, "pm_bottom", 2, 72.0f, 96, 17.0f, true);
  this->AddView(bottomBar);
  bottomBar->Show();

  btnStadium = new Gui2Button(windowManager, "pm_card_stadium", 1.5f, 2.2f, 17.6f, 12.6f,
                              std::string("Estádio: ") + kStadiumNames[m_stadiumIndex]);
  btnStadium->SetCardStyle(true);
  btnStadium->sig_OnClick.connect([this](...) {
    m_stadiumIndex = (m_stadiumIndex + 1) % 4;
    btnStadium->SetCaption(std::string("Estádio: ") + kStadiumNames[m_stadiumIndex]);
  });
  bottomBar->AddView(btnStadium);
  btnStadium->Show();

  buttonStart = new Gui2Button(windowManager, "matchoptions_button_start", 20.3f, 2.2f, 17.6f,
                               12.6f, "Início");
  buttonStart->SetCardStyle(true);
  buttonStart->sig_OnClick.connect([this](...) { GoLoadingMatchPage(); });
  bottomBar->AddView(buttonStart);
  buttonStart->Show();

  Gui2Button* btnPlan = new Gui2Button(windowManager, "matchoptions_button_gameplan1", 39.1f, 2.2f,
                                       17.6f, 12.6f, "Plano de Jogo");
  btnPlan->SetCardStyle(true);
  btnPlan->sig_OnClick.connect([this](...) { GoGamePlan(m_shownTeam); });
  bottomBar->AddView(btnPlan);
  btnPlan->Show();

  Gui2Button* btnGeneral =
      new Gui2Button(windowManager, "pm_card_general", 57.9f, 2.2f, 17.6f, 12.6f, "Config. Gerais");
  btnGeneral->SetCardStyle(true);
  btnGeneral->sig_OnClick.connect([this](...) { ToggleGeneralSettingsModal(true); });
  bottomBar->AddView(btnGeneral);
  btnGeneral->Show();

  Gui2Button* btnCamera =
      new Gui2Button(windowManager, "pm_card_camera", 76.7f, 2.2f, 17.8f, 12.6f, "Config. Câmera");
  btnCamera->SetCardStyle(true);
  btnCamera->sig_OnClick.connect([this](...) { GoCameraSettings(); });
  bottomBar->AddView(btnCamera);
  btnCamera->Show();

  // --- GENERAL SETTINGS MODAL OVERLAY (Difficulty & Match Duration) ---
  settingsModal = new Gui2Frame(windowManager, "pm_settings_modal", 22, 24, 56, 42, true);
  this->AddView(settingsModal);

  Gui2Caption* modalTitle = new Gui2Caption(windowManager, "pm_modal_title", 3, 2.5f, 50, 3.8f,
                                            "CONFIGURAÇÕES GERAIS DA PARTIDA");
  modalTitle->SetTextType(e_TextType_Title);
  modalTitle->SetColor(Vector3(255, 95, 165));
  settingsModal->AddView(modalTitle);
  modalTitle->Show();

  difficultySlider = new Gui2Slider(windowManager, "matchoptions_slider_difficulty", 4, 10, 48,
                                    6.0f, TR("match_difficulty"));
  difficultySlider->SetQuantization(5);
  difficultySlider->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                   _default_Difficulty);
  settingsModal->AddView(difficultySlider);
  difficultySlider->Show();

  matchDurationSlider = new Gui2Slider(windowManager, "matchoptions_slider_matchduration", 4, 20,
                                       48, 6.0f, TR("match_duration"));
  matchDurationSlider->SetQuantization(kMatchDurationSliderSteps);
  matchDurationSlider->AddHelperValue(Vector3(80, 80, 250), TR("settings_factory_default"),
                                      MatchDurationSliderFromMinutes(kDefaultMatchDurationMinutes));
  settingsModal->AddView(matchDurationSlider);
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

  Gui2Button* btnCloseModal =
      new Gui2Button(windowManager, "pm_modal_close", 16, 32, 24, 5.5f, "Confirmar e Fechar");
  btnCloseModal->SetCardStyle(true);
  btnCloseModal->sig_OnClick.connect([this](...) { ToggleGeneralSettingsModal(false); });
  settingsModal->AddView(btnCloseModal);
  btnCloseModal->Show();
  settingsModal->Hide();

  // --- FOOTER CONTROLLER LEGEND ---
  Gui2Frame* footerBar = new Gui2Frame(windowManager, "pm_footer", 2, 91.0f, 96, 6.5f, true);
  this->AddView(footerBar);
  footerBar->Show();

  Gui2Caption* legend = new Gui2Caption(
      windowManager, "pm_legend", 2, 1.6f, 92, 3.0f,
      "X Confirmar   |   O Voltar   |   L1 / R1 Alternar Time   |   Triângulo Modo treinador");
  legend->SetColor(Vector3(255, 255, 255));
  footerBar->AddView(legend);
  legend->Show();

  buttonStart->SetFocus();
  this->Show();
}

MatchOptionsPage::~MatchOptionsPage() {}

void MatchOptionsPage::ToggleGeneralSettingsModal(bool show) {
  if (!settingsModal)
    return;
  if (show) {
    settingsModal->Show();
    if (difficultySlider)
      difficultySlider->SetFocus();
  } else {
    settingsModal->Hide();
    if (buttonStart)
      buttonStart->SetFocus();
  }
}

void MatchOptionsPage::RefreshKitPreview(int teamIndex) {
  const int tid = GetMenuTask()->GetTeamID(teamIndex);
  TeamData td(tid > 0 ? tid : (teamIndex + 1));
  const int knum = GetMenuTask()->GetTeamKitNum(teamIndex);
  if (kitPreview[teamIndex]) {
    DrawFeaturedPlayerKit(kitPreview[teamIndex]->GetImage2D(), td.GetColor1(), td.GetColor2(),
                          knum);
  }
  if (btnKitToggle[teamIndex]) {
    btnKitToggle[teamIndex]->SetCaption(knum == 1 ? "Uniforme 1 (Titular)"
                                                  : "Uniforme 2 (Reserva)");
  }
}

void MatchOptionsPage::RefreshLineupColumns() {
  for (int c = 0; c < 2; c++) {
    const int tid = GetMenuTask()->GetTeamID(c);
    TeamData td(tid > 0 ? tid : (c + 1));
    if (colHeader[c]) {
      std::string prefix = (c == 0) ? "CASA: " : "FORA: ";
      colHeader[c]->SetCaption(prefix + td.GetName());
      colHeader[c]->SetColor((c == m_shownTeam) ? Vector3(255, 95, 165) : Vector3(220, 238, 228));
    }
    const auto& pds = td.GetPlayerData();
    const int count = std::min(11, static_cast<int>(pds.size()));
    for (int i = 0; i < 11; i++) {
      if (!lineupRows[c][i])
        continue;
      if (i < count) {
        const auto& pd = pds[i];
        std::string roleTag = (pd->GetRoleName() == "GK") ? " (GO)" : (i == 1 ? " (C)" : "");
        std::string numPad = (i + 1 < 10) ? (" " + int_to_str(i + 1)) : int_to_str(i + 1);
        lineupRows[c][i]->SetCaption(numPad + "  " + pd->GetLastName() + roleTag);
        lineupRows[c][i]->SetColor((c == m_shownTeam) ? Vector3(255, 255, 255)
                                                      : Vector3(200, 220, 210));
      } else {
        lineupRows[c][i]->SetCaption("");
      }
    }
  }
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
        RefreshLineupColumns();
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

void MatchOptionsPage::GoCameraSettings() {
  Properties properties;
  CreatePage((int)e_PageID_Camera, properties);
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
