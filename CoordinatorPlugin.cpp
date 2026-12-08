#include "CoordinatorPlugin.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

#include "es/EuroscopePlugIn.h"

using namespace EuroScopePlugIn;

namespace CoordinatorPlugin {

namespace {

constexpr auto kName = "Coordinator Plugin";
constexpr auto kAutor = "Max Schroeder";
constexpr auto kVersion = "1.0.0 dev";
constexpr auto kCopyRight = "(c) 2026, MIT License";
constexpr auto kSettingRole = "CoordRole";
constexpr auto kSettingPartner = "CoordPartner";
constexpr COLORREF kPendingColor = RGB(255, 165, 0);

std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream is(s);
    std::string tok;
    while (is >> tok) out.push_back(tok);
    return out;
}

std::string Join(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& t : v) {
        if (!out.empty()) out += ' ';
        out += t;
    }
    return out;
}

// Dedicated scratchpad mailbox tokens: #A, #E, #R<position-id>.
bool IsCoordinatorCommandToken(const std::string& t) {
    if (t == "#A" || t == "#E") return true;
    return t.size() >= 3 && t.size() <= 5 && t[0] == '#' && t[1] == 'R' &&
           std::all_of(t.begin() + 2, t.end(), [](const unsigned char c) { return std::isalnum(c) != 0; });
}

std::string Upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](const unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// A = Assume, E = Release (Tracking beenden), R<PositionId> = Handoff
bool Normalize(const char code, std::string& arg, std::string& error) {
    arg = Upper(arg);
    switch (code) {
        case 'A':
        case 'E':
            if (!arg.empty()) {
                error = "Command does not expect an argument";
                return false;
            }
            return true;
        case 'R': {
            const bool ok = !arg.empty() && arg.size() <= 5 && arg.size() >= 3 &&
                      std::all_of(arg.begin(), arg.end(),
                                  [](const unsigned char c) { return std::isalnum(c) != 0; });
            if (!ok) error = "Handoff: ID (3-5 characters) expected";
            return ok;
        }
        default:
            error = "Unknown command";
            return false;
    }
}

}  // namespace

CoordinatorPlugin::CoordinatorPlugin()
    : CPlugIn(COMPATIBILITY_CODE, kName, kVersion, kAutor, kCopyRight) {
    RegisterTagItemType("Coord Status", TAG_STATUS);
    RegisterTagItemType("Coord Assume", TAG_ASSUME);
    RegisterTagItemType("Coord Release", TAG_RELEASE);
    RegisterTagItemType("Coord Handoff", TAG_HANDOFF);

    RegisterTagItemFunction("Coord Assume", FN_ASSUME);
    RegisterTagItemFunction("Coord Release", FN_RELEASE);
    RegisterTagItemFunction("Coord Handoff", FN_HANDOFF_OPEN);

    LoadSettings();
    Msg(std::string(kName) + " " + kVersion +
        " geladen. Befehle: .coordinator op | .coordinator co <Partner-Callsign> | .coordinator off | .coordinator status");
}

void CoordinatorPlugin::Msg(const std::string& text, const bool urgent) {
    DisplayUserMessage(kName, kName, text.c_str(), true, true, true, urgent, false);
}

void CoordinatorPlugin::LoadSettings() {
    const char* v = GetDataFromSettings(kSettingRole);
    if (v != nullptr) {
        if (std::strcmp(v, "OP") == 0) role_ = Role::Operator;
        else if (std::strcmp(v, "CO") == 0) role_ = Role::Coordinator;
        else role_ = Role::Off;
    }

    const char* partner = GetDataFromSettings(kSettingPartner);
    if (partner != nullptr) partner_ = partner;
}

void CoordinatorPlugin::SaveSettings() {
    const char* v = role_ == Role::Operator ? "OP" : role_ == Role::Coordinator ? "CO" : "OFF";
    SaveDataToSettings(kSettingRole, "Coord Plugin Role", v);
    SaveDataToSettings(kSettingPartner, "Coord Partner Callsign", partner_.c_str());
}

void CoordinatorPlugin::SetRole(const Role r) {
    role_ = r;
    SaveSettings();
    Msg(r == Role::Operator      ? "Role: OPERATOR (responsible for talking to the pilots)"
        : r == Role::Coordinator ? "Role: COORDINATOR (responsible for traffic planning and coordination)"
                                 : "Plugin disabled");
}

bool CoordinatorPlugin::OnCompileCommand(const char* sCommandLine) {
    if (sCommandLine == nullptr) return false;
    const std::string commandLine(sCommandLine);
    const bool command = _strnicmp(sCommandLine, ".coordinator", 12) == 0 &&
                             (commandLine.size() == 12 || std::isspace(static_cast<unsigned char>(commandLine[12])));
    if (!command) return false;

    const std::vector<std::string> p = Split(sCommandLine);
    const std::string sub = p.size() > 1 ? Upper(p[1]) : "STATUS";

    if (p.size() > 2) partner_ = Upper(p[2]);

    if (sub == "OP") SetRole(Role::Operator);
    else if (sub == "CO") SetRole(Role::Coordinator);
    else if (sub == "OFF") SetRole(Role::Off);
    else if (sub == "STATUS") {
        std::string status = std::string("Role: ") + (role_ == Role::Operator ? "Operator"
                                             : role_ == Role::Coordinator ? "Coordinator" : "off");
        if (!partner_.empty()) {
            status += "; Partner: " + partner_;
            std::string frequencyError;
            status += CheckPartnerFrequency(frequencyError) ? "; Frequency OK" : "; " + frequencyError;
        }
        Msg(status);
    } else {
        Msg("Usage: .coordinator op | .coordinator co <Operator-Callsign> | .coordinator off | .coordinator status");
    }
    return true;
}

bool CoordinatorPlugin::CheckPartnerFrequency(std::string& error) const {
    if (partner_.empty()) {
        error = "Partner fehlt. Nutze .coordinator co <Partner-Callsign>";
        return false;
    }

    const CController me = ControllerMyself();
    const CController partner = ControllerSelect(partner_.c_str());
    if (!me.IsValid() || !partner.IsValid() || !partner.IsController()) {
        error = "Partner " + partner_ + " ist nicht online";
        return false;
    }

    const double myFrequency = me.GetPrimaryFrequency();
    const double partnerFrequency = partner.GetPrimaryFrequency();
    if (myFrequency >= 199.979 || partnerFrequency >= 199.979) {
        error = "eigene Frequenz oder Partnerfrequenz ist nicht ausgewÃ¤hlt";
        return false;
    }

    if (std::lround(myFrequency * 1000.0) != std::lround(partnerFrequency * 1000.0)) {
        std::ostringstream message;
        message << "Frequenzen verschieden (du " << std::fixed << std::setprecision(3)
                << myFrequency << ", " << partner_ << ' ' << partnerFrequency << ')';
        error = message.str();
        return false;
    }
    return true;
}

bool CoordinatorPlugin::HasPendingToken(const CFlightPlan fp) {
    if (!fp.IsValid()) return false;
    const std::vector<std::string> tokens =
        Split(fp.GetControllerAssignedData().GetScratchPadString());
    return std::any_of(tokens.begin(), tokens.end(), IsCoordinatorCommandToken);
}

void CoordinatorPlugin::OnGetTagItem(const CFlightPlan FlightPlan, CRadarTarget /*RadarTarget*/,
                               const int ItemCode, int /*TagData*/, char sItemString[16],
                               int* pColorCode, COLORREF* pRGB, double* /*pFontSize*/) {
    sItemString[0] = '\0';
    if (role_ == Role::Off || !FlightPlan.IsValid()) return;

    auto text = "";
    switch (ItemCode) {
        case TAG_STATUS:
            text = role_ == Role::Operator ? "OP" : "CO";
            if (HasPendingToken(FlightPlan)) {
                text = role_ == Role::Operator ? "OP*" : "CO*";
                *pColorCode = TAG_COLOR_RGB_DEFINED;
                *pRGB = kPendingColor;
            }
            break;
        case TAG_ASSUME:  text = "ASM"; break;
        case TAG_RELEASE: text = "REL"; break;
        case TAG_HANDOFF: text = "HO>"; break;
        default: return;
    }
    const std::size_t length = std::min<std::size_t>(std::strlen(text), 15);
    std::memcpy(sItemString, text, length);
    sItemString[length] = '\0';
}

std::string CoordinatorPlugin::PositionIdOfCallsign(const std::string& callsign) const {
    for (CController c = ControllerSelectFirst(); c.IsValid(); c = ControllerSelectNext(c)) {
        if (callsign == c.GetCallsign()) return c.GetPositionId();
    }
    return "";
}

void CoordinatorPlugin::OpenHandoffList(const RECT &area) {
    const CController me = ControllerMyself();
    const std::string myCallsign = me.IsValid() ? me.GetCallsign() : "";

    OpenPopupList(area, "Handoff an", 2);
    int count = 0;
    for (CController c = ControllerSelectFirst(); c.IsValid(); c = ControllerSelectNext(c)) {
        if (!c.IsController()) continue;
        if (myCallsign == c.GetCallsign()) continue;
        if (std::strlen(c.GetPositionId()) == 0) continue;
        AddPopupListElement(c.GetCallsign(), c.GetPositionId(), FN_HANDOFF_SET);
        ++count;
    }
    if (count == 0) Msg("Keine Lotsen online fÃ¼r Handoff", true);
}

void CoordinatorPlugin::OnFunctionCall(const int FunctionId, const char* sItemString, POINT /*Pt*/, const RECT Area) {
    if (FunctionId == FN_HANDOFF_SET) {
        // Auswahl aus der Popup-Liste: sItemString = Callsign des Ziel-Lotsen
        const CFlightPlan fp = FlightPlanSelectASEL();
        if (!fp.IsValid() || sItemString == nullptr) return;
        const std::string id = PositionIdOfCallsign(sItemString);
        if (id.empty()) {
            Msg(std::string("Lotse nicht mehr online: ") + sItemString, true);
            return;
        }
        Execute(fp, 'R', id);
        return;
    }

    if (FunctionId != FN_ASSUME && FunctionId != FN_RELEASE && FunctionId != FN_HANDOFF_OPEN) return;

    const CFlightPlan fp = FlightPlanSelectASEL();
    if (!fp.IsValid()) return;

    if (role_ == Role::Off) {
        Msg("Plugin inaktiv. Rolle wÃ¤hlen: .coordinator op | .coordinator co <Partner-Callsign>");
        return;
    }

    switch (FunctionId) {
        case FN_ASSUME:       Execute(fp, 'A', ""); break;
        case FN_RELEASE:      Execute(fp, 'E', ""); break;
        case FN_HANDOFF_OPEN: OpenHandoffList(Area); break;
        default: break;
    }
}

bool CoordinatorPlugin::Execute(const CFlightPlan fp, const char code, const std::string& rawArg) {
    std::string arg = rawArg, error;
    if (!Normalize(code, arg, error)) {
        Msg(error, true);
        return false;
    }
    return role_ == Role::Operator ? ApplyAsOperator(fp, code, arg)
                                   : SendAsCoordinator(fp, code, arg);
}

bool CoordinatorPlugin::ApplyAsOperator(CFlightPlan fp, const char code, const std::string& arg) {
    if (!fp.IsValid()) return false;
    const std::string cs = fp.GetCallsign();

    if (code == 'A') {
        if (fp.GetTrackingControllerIsMe()) return true;  // bereits assumed
        if (!fp.StartTracking()) {
            Msg(cs + ": Assume nicht mÃ¶glich (von anderem Lotsen getrackt?)", true);
            return false;
        }
        return true;
    }

    // Release und Handoff nur fÃ¼r eigene Flugzeuge
    if (!fp.GetTrackingControllerIsMe()) {
        Msg(cs + ": nicht von dir getrackt", true);
        return false;
    }

    if (code == 'E') {
        if (!fp.EndTracking()) {
            Msg(cs + ": Release fehlgeschlagen", true);
            return false;
        }
        return true;
    }

    if (code == 'R') {
        const CController target = ControllerSelectByPositionId(arg.c_str());
        if (!target.IsValid() || !target.IsController()) {
            Msg(cs + ": Ziel-Lotse " + arg + " nicht online", true);
            return false;
        }
        if (!fp.InitiateHandoff(target.GetCallsign())) {
            Msg(cs + ": Handoff an " + target.GetCallsign() + " fehlgeschlagen", true);
            return false;
        }
        return true;
    }
    return false;
}

bool CoordinatorPlugin::SendAsCoordinator(const CFlightPlan fp, const char code, const std::string& arg) {
    if (!fp.IsValid()) return false;

    if (code == 'R' && arg.size() > 3) {
        Msg("Remote-Handoff: Position-ID darf wegen der EuroScope-Synchronisierung höchstens 3 Zeichen haben.", true);
        return false;
    }

    std::string frequencyError;
    if (!CheckPartnerFrequency(frequencyError)) {
        Msg(frequencyError, true);
        return false;
    }

    CFlightPlanControllerAssignedData cad = fp.GetControllerAssignedData();
    const std::vector<std::string> existing = Split(cad.GetScratchPadString());
    for (const auto& token : existing) {
        if (!IsCoordinatorCommandToken(token)) {
            Msg(std::string(fp.GetCallsign()) +
                ": Scratchpad belegt. Für den Coordinator-Befehl muss es leer sein.", true);
            return false;
        }
    }

    // Use the scratchpad as a single, short mailbox. The operator removes
    // the token immediately after receiving it, leaving the field empty.
    const std::string updatedScratchpad = std::string("#") + code + arg;
    processing_ = true;
    const bool ok = cad.SetScratchPadString(updatedScratchpad.c_str());
    processing_ = false;

    if (!ok) {
        Msg(std::string(fp.GetCallsign()) + ": EuroScope hat das Scratchpad abgelehnt (" +
            std::to_string(updatedScratchpad.size()) +
            " Zeichen; Schreibrecht oder Scratchpad-Limit)", true);
    }
    return ok;
}

void CoordinatorPlugin::OnFlightPlanControllerAssignedDataUpdate(const CFlightPlan FlightPlan, const int DataType) {
    if (role_ != Role::Operator || processing_) return;
    if (DataType != CTR_DATA_TYPE_SCRATCH_PAD_STRING) return;
    if (!FlightPlan.IsValid()) return;
    ProcessTokens(FlightPlan);
}

void CoordinatorPlugin::ProcessTokens(const CFlightPlan fp) {
    CFlightPlanControllerAssignedData cad = fp.GetControllerAssignedData();
    std::vector<std::string> rest, commands;

    for (const auto& t : Split(cad.GetScratchPadString())) {
        (IsCoordinatorCommandToken(t) ? commands : rest).push_back(t);
    }
    if (commands.empty()) return;

    // Tokens zuerst entfernen, dann ausfÃ¼hren
    processing_ = true;
    cad.SetScratchPadString(Join(rest).c_str());

    for (const auto& c : commands) {
        const char code = c[1];
        std::string arg = c.substr(2), error;
        if (!Normalize(code, arg, error)) {
            Msg(std::string(fp.GetCallsign()) + ": ungÃ¼ltiger Coordinator-Befehl " + c, true);
            continue;
        }
        if (ApplyAsOperator(fp, code, arg)) {
            Msg(std::string(fp.GetCallsign()) + ": Coordinator-Befehl " + c + " ausgefÃ¼hrt");
        }
    }
    processing_ = false;
}

}  // namespace Coord

// ---- Plugin-Einstiegspunkte (Signatur wie im offiziellen SDK-Beispiel, MSVC x86) ----
static CoordinatorPlugin::CoordinatorPlugin* gpCoordinatorPlugin = nullptr;

void __declspec(dllexport) EuroScopePlugInInit(EuroScopePlugIn::CPlugIn** ppPlugInInstance) {
    *ppPlugInInstance = gpCoordinatorPlugin = new CoordinatorPlugin::CoordinatorPlugin();
}

void __declspec(dllexport) EuroScopePlugInExit() {
    delete gpCoordinatorPlugin;
    gpCoordinatorPlugin = nullptr;
}
