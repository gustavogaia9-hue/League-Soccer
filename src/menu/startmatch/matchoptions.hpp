#ifndef _HPP_MENU_MATCHOPTIONS
#define _HPP_MENU_MATCHOPTIONS

#include "utils/gui2/widgets/button.hpp"
#include "utils/gui2/widgets/caption.hpp"
#include "utils/gui2/widgets/frame.hpp"
#include "utils/gui2/widgets/grid.hpp"
#include "utils/gui2/widgets/iconselector.hpp"
#include "utils/gui2/widgets/image.hpp"
#include "utils/gui2/widgets/menu.hpp"
#include "utils/gui2/widgets/root.hpp"
#include "utils/gui2/widgets/slider.hpp"
#include "utils/gui2/windowmanager.hpp"

using namespace blunted;

class MatchOptionsPage : public Gui2Page {
public:
  MatchOptionsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~MatchOptionsPage();

  virtual void Process();
  void ProcessJoystickEvent(JoystickEvent* event) override;
  void GoGamePlan(int teamIndex = 0);
  void GoCameraSettings();
  void GoLoadingMatchPage();

  Gui2Button* buttonStart;

protected:
  void UpdateMatchDurationCaption();
  void UpdateDifficultyCaption();
  void RefreshKitPreview(int teamIndex);
  void RefreshLineupColumns();
  void ToggleGeneralSettingsModal(bool show);

  Gui2Slider* difficultySlider = nullptr;
  Gui2Slider* matchDurationSlider = nullptr;
  Gui2Frame* settingsModal = nullptr;
  Gui2Button* btnStadium = nullptr;
  Gui2Button* btnKitToggle[2] = {nullptr, nullptr};
  Gui2Image* kitPreview[2] = {nullptr, nullptr};
  Gui2Caption* colHeader[2] = {nullptr, nullptr};
  Gui2Caption* lineupRows[2][11] = {{nullptr}};
  int m_shownTeam = 0;
  int m_stadiumIndex = 0;
  unsigned long pageCreatedTime_ms;
  bool autoAdvanceTriggered;
};

#endif
