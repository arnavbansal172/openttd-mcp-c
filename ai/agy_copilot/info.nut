class AgyCoPilotInfo extends AIInfo {
    function GetAuthor()      { return "Arnav Bansal"; }
    function GetName()        { return "AgyCoPilot"; }
    function GetDescription() { return "Autonomous OpenTTD AI Co-Pilot that builds profitable bus and cargo truck networks."; }
    function GetVersion()     { return 1; }
    function GetDate()        { return "2026-12-20"; }
    function CreateInstance() { return "AgyCoPilot"; }
    function GetShortName()   { return "AGYC"; }
    function GetAPIVersion()  { return "14"; }
    function MinVersionToLoad() { return 1; }
    function UseAsRandomAI()  { return true; }
    function GetURL()         { return "https://github.com/arnavbansal172/openttd-mcp"; }
}

RegisterAI(AgyCoPilotInfo());
