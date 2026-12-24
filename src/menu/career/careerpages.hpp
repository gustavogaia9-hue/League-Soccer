#pragma once

#include <string>
#include <vector>

#include "../../data/careerdata.hpp"
#include "career_hub_model.hpp"
#include "utils/gui2/page.hpp"
#include "utils/gui2/widgets/button.hpp"
#include "utils/gui2/widgets/caption.hpp"
#include "utils/gui2/widgets/editline.hpp"
#include "utils/gui2/widgets/frame.hpp"
#include "utils/gui2/widgets/grid.hpp"
#include "utils/gui2/widgets/iconselector.hpp"
#include "utils/gui2/widgets/image.hpp"
#include "utils/gui2/widgets/pulldown.hpp"
#include "utils/gui2/widgets/table.hpp"
#include "utils/gui2/widgets/text.hpp"
#include "utils/gui2/windowmanager.hpp"

using namespace blunted;

// Mode selection: Owner/GM / Coach / Player
class CareerMenuPage : public Gui2Page {
public:
  CareerMenuPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerMenuPage();
  virtual void Process();

protected:
  void GoMyCoach();
  void GoPlayerCareer();
  void GoOwnerCareer();
  void GoContinueCareer();

private:
  void GoCareerMode(const std::string& mode);
  unsigned long pageCreatedTime_ms;
  bool autoAdvanceTriggered;
};

// New career setup: pick team and identity
class CareerNewGamePage : public Gui2Page {
public:
  CareerNewGamePage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerNewGamePage();

protected:
  void StartCareer();
  void RefreshTeamSelect();
  void UpdateClubCard();

private:
  std::string m_mode;
  Gui2IconSelector* competitionSelector = nullptr;
  Gui2IconSelector* teamSelector = nullptr;
  Gui2Pulldown* budgetSelectPulldown = nullptr;
  Gui2EditLine* managerNameInput = nullptr;
  Gui2Image* clubCrestImage = nullptr;
  Gui2Caption* clubTitleCaption = nullptr;
  Gui2Caption* clubStatsCaption = nullptr;
  std::string m_selectedLeagueID = "0";
  std::string m_selectedTeamID = "0";
  int m_budgetMultiplier = 1;
};

// Career hub: PES Master League layout with 6 tabs, spotlight, status, mini-calendar & job offers
class CareerHubPage : public Gui2Page {
public:
  CareerHubPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerHubPage();
  void ProcessJoystickEvent(JoystickEvent* event) override;

private:
  int m_tab = 0;  // 0=Avançar, 1=Time, 2=Negociação, 3=Info Clube, 4=Base Dados, 5=Sistema
  int m_newsPage = 0;
  CareerHubSection m_section = CareerHubSection::OVERVIEW;
  Gui2Caption* m_feedback = nullptr;
  Gui2Caption* m_newsHeadline = nullptr;
  Gui2Text* m_newsBody = nullptr;
  Gui2Caption* m_newsPageBadge = nullptr;
  Gui2Grid* m_messages = nullptr;
  Gui2Text* m_unreadSummary = nullptr;
  void SwitchTab(int tabIndex);
  void ToggleNewsPage();
  void AdvanceTime();
  void ShowJobOfferDialog();
  void ShowInboxDialog();
  void AcceptJobOffer();
  void DeclineJobOffer();
  void OpenSection(CareerHubSection section);
  void OpenTool(CareerHubAction action);
  void OpenInboxItem(size_t index);
  void GoMatchday();
};

// Transfer market browser (FIFA 15 player search across all clubs)
class CareerTransferMarketPage : public Gui2Page {
public:
  CareerTransferMarketPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerTransferMarketPage();

private:
  void ReloadMarket();
  std::string m_filterLeagueID = "0";
  std::string m_filterTeamID = "0";
  std::string m_filterPos = "ALL";
  int m_filterMinOvr = 0;
  int m_filterAgeBucket = 0;
  std::string m_filterName;
  Gui2EditLine* m_nameInput = nullptr;
};

class CareerTransferBidsPage : public Gui2Page {
public:
  CareerTransferBidsPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerTransferBidsPage();

protected:
  void NegotiateBid(const std::string& playerName);
};

class CareerTransferBidDetailPage : public Gui2Page {
public:
  CareerTransferBidDetailPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerTransferBidDetailPage();

protected:
  void PlaceBidForPlayer(long long amount);
  void UpdateDraftLabels();
  std::string m_playerName;
  std::string m_clubName;
  std::string m_clubLogo;
  std::string m_pos = "CM";
  int m_ovr = 72;
  int m_pot = 78;
  int m_age = 24;
  long long m_marketValue = 0;
  long long m_askingPrice = 0;
  long long m_playerWage = 0;
  long long m_offerAmount = 0;
  long long m_offerWage = 0;
  int m_offerYears = 3;
  long long m_releaseClause = 0;
  long long m_goalBonus = 0;
  Gui2Caption* m_draftCaption = nullptr;
  Gui2Caption* m_bookSummaryCaption = nullptr;
};

// 6.13 – Press conference / media interactions
class CareerPressConferencePage : public Gui2Page {
public:
  CareerPressConferencePage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerPressConferencePage();

protected:
  // Called when the user selects an answer (index 0-2)
  void SelectAnswer(int answerIndex);

  // Reputation delta for each answer of the current question
  int m_reputationDeltas[3] = {5, 0, -5};
};

// 6.16 – League expansion / relegation configuration
class CareerLeagueExpansionPage : public Gui2Page {
public:
  CareerLeagueExpansionPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerLeagueExpansionPage();

protected:
  void EnableRelegation();
  void DisableRelegation();
  void AddDivision();
};

// 6.17 – Custom league creation
class CareerCustomLeaguePage : public Gui2Page {
public:
  CareerCustomLeaguePage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerCustomLeaguePage();

protected:
  void CreateCustomLeague();
};

// Recruiting / Free Agency
class CareerFreeAgencyPage : public Gui2Page {
public:
  CareerFreeAgencyPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerFreeAgencyPage();

protected:
  void RecruitPlayer(const std::string& playerName);
  std::vector<Gui2Button*> playerButtons;
};

// Squad Training
class CareerTrainingPage : public Gui2Page {
public:
  CareerTrainingPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerTrainingPage();

protected:
  void TrainSquad();
  void TrainFocus(const std::string& focusArea);
};

// Youth Academy
class CareerYouthAcademyPage : public Gui2Page {
public:
  CareerYouthAcademyPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerYouthAcademyPage();

protected:
  void ScoutPlayer();
  void PromotePlayer(const std::string& playerName);
};

// Strategy / Tactics
class CareerStrategyPage : public Gui2Page {
public:
  CareerStrategyPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerStrategyPage();

protected:
  void SetStrategy(const std::string& strategyName);
};

// Full Squad Roster view
class CareerSquadRosterPage : public Gui2Page {
public:
  CareerSquadRosterPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerSquadRosterPage();

protected:
  void InspectPlayer(const PlayerCareerState& player);
  void ExtendContract(const std::string& playerName);
  void ToggleTransferList(const std::string& playerName);
  void ReleasePlayer(const std::string& playerName);
  void MotivatePlayer(const std::string& playerName);
  void DrillPlayer(const std::string& playerName);
  Gui2Table* m_rosterTable = nullptr;
};

// Season End / Advance
class CareerSeasonPage : public Gui2Page {
public:
  CareerSeasonPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerSeasonPage();

private:
  int m_season = 0;

protected:
  void AdvanceSeason();
  void GoToHub();
};

class CareerCalendarPage : public Gui2Page {
public:
  CareerCalendarPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerCalendarPage();
  void ProcessJoystickEvent(JoystickEvent* event) override;

private:
  void ReloadCalendar(int month, int filter);
  int m_selectedMonth = -1;  // -1 = Todos, 0..11 = Jan..Dez
  int m_compFilter = 0;      // 0=Todas, 1=Liga, 2=Copa Nac, 3=Continental, 4=Mundial
};

// Matchday Simulation
class CareerMatchdayPage : public Gui2Page {
public:
  CareerMatchdayPage(Gui2WindowManager* windowManager, const Gui2PageData& pageData);
  virtual ~CareerMatchdayPage();
  virtual void Process();

protected:
  void BuildFixtures();
  void PopulateGrid();
  void UpdateSummary();
  void SimulateMatch(int fixtureIndex);
  void SimulateAll();
  void PlayMatch();
  void PlayMatchFixture(int fixtureIndex);
  void GoBack();

  Gui2Frame* frame;
  Gui2Grid* fixtureGrid;
  Gui2Caption* summaryCaption;
  Gui2Frame* m_card = nullptr;  // the fixture preview / result
  Gui2Button* m_back = nullptr;
  std::vector<Gui2Caption*> fixtureScoreCaps;
  std::vector<std::string> m_opponents;
  std::vector<int> m_opponentDBIDs;
  std::vector<bool> m_isHome;
  std::vector<SimulatedMatch> m_results;
  int m_week;
  int m_season = 0;
  unsigned long smokeMatchAt_ms = 0;  // career_match smoke route: when to kick off
};

// ---------------------------------------------------------------------------
// Owner Mode Pages have been moved to ownerpages.hpp
// ---------------------------------------------------------------------------
