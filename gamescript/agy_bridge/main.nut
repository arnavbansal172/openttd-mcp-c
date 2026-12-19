class AgyBridge extends GSController {
    function Start() {
        GSLog.Info("AGY Bridge GameScript started.");
        while (true) {
            while (GSEventController.IsEventWaiting()) {
                local ev = GSEventController.GetNextEvent();
                if (ev.GetEventType() == GSEvent.ET_ADMIN_PORT) {
                    local adm = GSEventAdminPort.Convert(ev);
                    local data = adm.GetObject();
                    if (typeof data == "table") {
                        this.HandleCommand(data);
                    }
                }
            }
            this.Sleep(5);
        }
    }

    function HandleCommand(cmd) {
        if (!("op" in cmd)) {
            GSAdmin.Send({ ok = false, error = "missing op" });
            return;
        }
        local op = cmd.op;

        if (op == "ping") {
            GSAdmin.Send({ ok = true, op = "ping", pong = true });
        } else if (op == "summary") {
            GSAdmin.Send({
                ok = true,
                op = "summary",
                map_x = GSMap.GetMapSizeX(),
                map_y = GSMap.GetMapSizeY(),
                towns = GSTown.GetTownCount(),
                industries = GSIndustry.GetIndustryCount(),
                date = GSDate.GetCurrentDate()
            });
        } else if (op == "towns") {
            local list = GSTownList();
            list.Valuate(GSTown.GetPopulation);
            list.Sort(GSList.SORT_BY_VALUE, false);
            local limit = ("limit" in cmd) ? cmd.limit : 10;
            local out = [];
            foreach (tid, pop in list) {
                if (out.len() >= limit) break;
                out.append({ id = tid, name = GSTown.GetName(tid), pop = pop });
            }
            GSAdmin.Send({ ok = true, op = "towns", towns = out });
        } else if (op == "sign" && ("x" in cmd) && ("y" in cmd) && ("text" in cmd)) {
            local tile = GSMap.GetTileIndex(cmd.x, cmd.y);
            local sid = GSSign.BuildSign(tile, cmd.text);
            GSAdmin.Send({ ok = GSSign.IsValidSign(sid), op = "sign", id = sid });
        } else if (op == "news" && ("text" in cmd)) {
            GSNews.Create(GSNews.NT_GENERAL, cmd.text, GSCompany.COMPANY_INVALID, GSNews.NR_NONE, 0);
            GSAdmin.Send({ ok = true, op = "news" });
        } else if (op == "fund_town" && ("name" in cmd) && ("x" in cmd) && ("y" in cmd)) {
            local tile = GSMap.GetTileIndex(cmd.x, cmd.y);
            local ok = GSTown.FoundTown(tile, GSTown.TOWN_SIZE_SMALL, false, GSTown.ROAD_LAYOUT_ORIGINAL, cmd.name);
            GSAdmin.Send({ ok = ok, op = "fund_town", name = cmd.name });
        } else {
            GSAdmin.Send({ ok = false, error = "unknown or incomplete op", op = op });
        }
    }
}
