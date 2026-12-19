class AgyBridgeInfo extends GSInfo {
    function GetAuthor()      { return "Arnav Bansal"; }
    function GetName()        { return "AGY Bridge"; }
    function GetDescription() { return "Open-source Admin Port JSON bridge connecting OpenTTD directly to agy."; }
    function GetVersion()     { return 1; }
    function GetDate()        { return "2026-12-20"; }
    function CreateInstance() { return "AgyBridge"; }
    function GetShortName()   { return "AGYB"; }
    function GetAPIVersion()  { return "14"; }
    function GetURL()         { return "https://github.com/arnavbansal172/openttd-mcp"; }
}

RegisterGS(AgyBridgeInfo());
