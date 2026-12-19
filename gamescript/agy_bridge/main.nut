class AgyBridge extends GSController {
    function Start() {
        GSLog.Info("AGY Bridge GameScript v2 started.");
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

    function GetProducedCargo(ind_id) {
        local itype = GSIndustry.GetIndustryType(ind_id);
        local clist = GSIndustryType.GetProducedCargo(itype);
        local out = [];
        foreach (cid, _ in clist) {
            out.append({ id = cid, label = GSCargo.GetCargoLabel(cid) });
        }
        return out;
    }

    function GetAcceptedCargo(ind_id) {
        local itype = GSIndustry.GetIndustryType(ind_id);
        local clist = GSIndustryType.GetAcceptedCargo(itype);
        local out = [];
        foreach (cid, _ in clist) {
            out.append({ id = cid, label = GSCargo.GetCargoLabel(cid) });
        }
        return out;
    }

    function FindBestRoutes(limit) {
        local inds = GSIndustryList();
        local producers = [];
        local consumers = [];

        foreach (iid, _ in inds) {
            local tile = GSIndustry.GetLocation(iid);
            local x = GSMap.GetTileX(tile);
            local y = GSMap.GetTileY(tile);
            local itype = GSIndustry.GetIndustryType(iid);
            local prod_c = GSIndustryType.GetProducedCargo(itype);
            local acc_c = GSIndustryType.GetAcceptedCargo(itype);

            foreach (cid, _ in prod_c) {
                local prod_amt = GSIndustry.GetLastMonthProduction(iid, cid);
                producers.append({
                    id = iid,
                    name = GSIndustry.GetName(iid),
                    x = x,
                    y = y,
                    cid = cid,
                    cargo = GSCargo.GetCargoLabel(cid),
                    amt = prod_amt
                });
            }
            foreach (cid, _ in acc_c) {
                consumers.append({
                    id = iid,
                    name = GSIndustry.GetName(iid),
                    x = x,
                    y = y,
                    cid = cid
                });
            }
        }

        local routes = [];
        foreach (p in producers) {
            if (p.amt <= 0) continue;
            foreach (c in consumers) {
                if (p.id == c.id || p.cid != c.cid) continue;
                local dx = p.x - c.x;
                local dy = p.y - c.y;
                if (dx < 0) dx = -dx;
                if (dy < 0) dy = -dy;
                local dist = dx + dy;
                if (dist < 18 || dist > 110) continue;
                local score = p.amt * dist;
                routes.append({
                    cargo = p.cargo,
                    from = p.name,
                    fx = p.x,
                    fy = p.y,
                    to = c.name,
                    tx = c.x,
                    ty = c.y,
                    dist = dist,
                    amt = p.amt,
                    score = score
                });
            }
        }

        routes.sort(function(a, b) {
            if (a.score > b.score) return -1;
            if (a.score < b.score) return 1;
            return 0;
        });

        if (routes.len() > limit) {
            routes.resize(limit);
        }
        return routes;
    }

    function HandleCommand(cmd) {
        if (!("op" in cmd)) {
            GSAdmin.Send({ ok = false, error = "missing op" });
            return;
        }
        local op = cmd.op;

        if (op == "ping") {
            GSAdmin.Send({ ok = true, op = "ping", pong = true, version = 2 });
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
            local limit = ("limit" in cmd) ? cmd.limit : 8;
            if (limit > 12) limit = 12;
            local out = [];
            foreach (tid, pop in list) {
                if (out.len() >= limit) break;
                local tile = GSTown.GetLocation(tid);
                out.append({
                    id = tid,
                    name = GSTown.GetName(tid),
                    pop = pop,
                    x = GSMap.GetTileX(tile),
                    y = GSMap.GetTileY(tile)
                });
            }
            GSAdmin.Send({ ok = true, op = "towns", towns = out });
        } else if (op == "industries") {
            local list = GSIndustryList();
            local limit = ("limit" in cmd) ? cmd.limit : 8;
            if (limit > 10) limit = 10;
            local out = [];
            foreach (iid, _ in list) {
                if (out.len() >= limit) break;
                local tile = GSIndustry.GetLocation(iid);
                out.append({
                    id = iid,
                    name = GSIndustry.GetName(iid),
                    x = GSMap.GetTileX(tile),
                    y = GSMap.GetTileY(tile)
                });
            }
            GSAdmin.Send({ ok = true, op = "industries", industries = out });
        } else if (op == "best_routes") {
            local limit = ("limit" in cmd) ? cmd.limit : 4;
            if (limit > 5) limit = 5;
            local routes = this.FindBestRoutes(limit);
            GSAdmin.Send({ ok = true, op = "best_routes", routes = routes });
        } else if (op == "mark_route" && ("fx" in cmd) && ("fy" in cmd) && ("tx" in cmd) && ("ty" in cmd)) {
            local cargo = ("cargo" in cmd) ? cmd.cargo : "CARGO";
            local s1 = GSSign.BuildSign(GSMap.GetTileIndex(cmd.fx, cmd.fy), "LOAD: " + cargo);
            local s2 = GSSign.BuildSign(GSMap.GetTileIndex(cmd.tx, cmd.ty), "DROP: " + cargo);
            GSAdmin.Send({
                ok = (GSSign.IsValidSign(s1) && GSSign.IsValidSign(s2)),
                op = "mark_route",
                s1 = s1,
                s2 = s2
            });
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
