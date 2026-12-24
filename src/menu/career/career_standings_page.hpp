#ifndef CAREER_STANDINGS_PAGE_HPP
#define CAREER_STANDINGS_PAGE_HPP

#include "career_database.hpp"
#include "career_sim.hpp"
#include "utils/gui2/page.hpp"
#include "utils/gui2/widgets/button.hpp"
#include "utils/gui2/widgets/caption.hpp"
#include "utils/gui2/widgets/frame.hpp"
#include "utils/gui2/widgets/grid.hpp"
#include "utils/gui2/widgets/table.hpp"
#include "utils/gui2/windowmanager.hpp"

namespace blunted {

class CareerStandingsPage : public Gui2Page {
public:
  CareerStandingsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  ~CareerStandingsPage() override;
  void ProcessJoystickEvent(JoystickEvent* event) override;

private:
  void SwitchTab(int tabIndex);
  void PopulateActiveTab();
  void PopulateStandingsGrid();
  void PopulateNationalCupTab();
  void PopulateIntlCupTab();
  void PopulateClubWorldCupTab();
  void PopulateScorersTab();
  void GoBack();
  void GoMatchday();
  void GoSeason();

  Gui2Frame* frame;
  Gui2Frame* contentFrame;
  Gui2Table* standingsTable;
  Gui2Table* scorersTable;
  Gui2Caption* tabHint;
  std::vector<Gui2Button*> tabButtons;
  int m_activeTab = 0;  // 0=Liga, 1=Copa Nac, 2=Continental, 3=Mundial, 4=Artilharia
  bool m_fromMenu;
};

}  // namespace blunted

#endif  // CAREER_STANDINGS_PAGE_HPP
