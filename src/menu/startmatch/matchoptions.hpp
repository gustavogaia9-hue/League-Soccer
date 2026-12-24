#ifndef _HPP_MENU_MATCHOPTIONS
#define _HPP_MENU_MATCHOPTIONS

#include "utils/gui2/widgets/button.hpp"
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
  void GoLoadingMatchPage();

  Gui2Button* buttonStart;

protected:
  void UpdateMatchDurationCaption();
  void UpdateDifficultyCaption();
  void RefreshKitPreview(int teamIndex);
  void RefreshLineupList();

  Gui2Slider* difficultySlider;
  Gui2Slider* matchDurationSlider;
  Gui2Image* kitPreview[2] = {nullptr, nullptr};
  Gui2Caption* kitLabel[2] = {nullptr, nullptr};
  Gui2Caption* lineupCaption = nullptr;
  Gui2Caption* lineupTitle = nullptr;
  int m_shownTeam = 0;
  unsigned long pageCreatedTime_ms;
  bool autoAdvanceTriggered;
};

#endif
