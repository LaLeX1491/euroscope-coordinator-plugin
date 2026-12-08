#pragma once

#include <windows.h>
#include <string>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
#include "es/EuroscopePlugIn.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace CoordinatorPlugin {

enum class Role { Off, Operator, Coordinator };

// Tag-Items. CFL..TXT sind direkt hintereinander (Index = Item - TAG_CFL).
enum TagItem {
    TAG_STATUS = 1,   // "OP"/"CO", "*" = Befehl wartet auf den Operator
    TAG_CALLSIGN,     // Callsign, eingefärbt nach Assumed/Transfer-Status des Operators
    TAG_CFL,
    TAG_HDG,
    TAG_SPD,
    TAG_SQK,
    TAG_DCT,
    TAG_TXT,          // Scratchpad-Freitext
    TAG_ASSUME,       // "ASM"
    TAG_RELEASE,      // "REL"
    TAG_HANDOFF,      // "HO>"
    TAG_COORD         // "CRD", "CRD!" = eingehende Koordination
};

// Funktions-IDs. Datenfelder: Open = 100 + 2*i, Set = 101 + 2*i (i = 0..5)
enum Func {
    FN_FIELD_BASE = 100,
    FN_ASSUME = 120,
    FN_RELEASE,
    FN_HANDOFF_OPEN,
    FN_HANDOFF_SET,
    FN_COORD_OPEN,
    FN_COORD_ACCEPT,
    FN_COORD_REFUSE,
    FN_COORD_PROPOSE_OPEN,
    FN_COORD_PROPOSE_SET,
    FN_HANDOFF_REFUSE
};

class CoordinatorPlugin : public EuroScopePlugIn::CPlugIn {
public:
    CoordinatorPlugin();
    ~CoordinatorPlugin() override = default;

    void OnGetTagItem(EuroScopePlugIn::CFlightPlan FlightPlan,
                      EuroScopePlugIn::CRadarTarget RadarTarget,
                      int ItemCode, int TagData,
                      char sItemString[16], int* pColorCode,
                      COLORREF* pRGB, double* pFontSize) override;

    void OnFunctionCall(int FunctionId, const char* sItemString,
                        POINT Pt, RECT Area) override;

    void OnFlightPlanControllerAssignedDataUpdate(
        EuroScopePlugIn::CFlightPlan FlightPlan, int DataType) override;

    bool OnCompileCommand(const char* sCommandLine) override;

private:
    Role role_ = Role::Off;
    std::string partner_;       // callsign of the paired controller
    bool processing_ = false;  // Re-Entrancy-Schutz beim Umschreiben des Scratchpads

    void SetRole(Role r);
    void LoadSettings();
    void SaveSettings();
    void Msg(const std::string& text, bool urgent = false);
    bool CheckPartnerFrequency(std::string& error) const;

    // Operator führt direkt aus, Coordinator sendet einen Token via Scratchpad
    bool Execute(EuroScopePlugIn::CFlightPlan fp, char code, const std::string& arg);
    bool ApplyAsOperator(EuroScopePlugIn::CFlightPlan fp, char code, const std::string& arg);
    bool SendAsCoordinator(EuroScopePlugIn::CFlightPlan fp, char code, const std::string& arg);

    void ProcessTokens(EuroScopePlugIn::CFlightPlan fp);

    static bool HasPendingToken(EuroScopePlugIn::CFlightPlan fp);

    void OpenHandoffList(const RECT &area);
    std::string PositionIdOfCallsign(const std::string& callsign) const;
};

}  // namespace Coord
