class AgyCoPilot extends AIController {
    built_towns = null;
    built_routes = null;

    constructor() {
        this.built_towns = {};
        this.built_routes = {};
    }

    function Start() {
        AILog.Info("AgyCoPilot AI started!");
        AICompany.SetName("AGY Co-Pilot");
        AICompany.SetPresidentName("AGY Bot");
        AIRoad.SetCurrentRoadType(AIRoad.ROADTYPE_ROAD);

        local tick = 0;
        while (true) {
            this.ManageFinances();

            if (tick % 2 == 0) {
                if (!this.TryBuildCargoRoute()) {
                    this.TryBuildBusRoute();
                }
            } else {
                this.TryBuildBusRoute();
            }

            tick++;
            this.Sleep(150);
        }
    }

    function ManageFinances() {
        local bal = AICompany.GetBankBalance(AICompany.COMPANY_SELF);
        local loan = AICompany.GetLoanAmount();
        local max_loan = AICompany.GetMaxLoanAmount();

        if (bal < 25000 && loan < max_loan) {
            local want = loan + 30000;
            if (want > max_loan) want = max_loan;
            AICompany.SetLoanAmount(want);
        } else if (bal > 120000 && loan > 0) {
            local repay = loan - 20000;
            if (repay < 0) repay = 0;
            AICompany.SetLoanAmount(repay);
        }
    }

    function GetPassengerCargoID() {
        local list = AICargoList();
        foreach (cid, _ in list) {
            if (AICargo.HasCargoClass(cid, AICargo.CC_PASSENGERS)) return cid;
        }
        return 0;
    }

    function FindBestEngine(cargo_id) {
        local list = AIEngineList(AIVehicle.VT_ROAD);
        local best_id = -1;
        local best_score = -1;

        foreach (eid, _ in list) {
            if (!AIEngine.IsValidEngine(eid) || !AIEngine.IsBuildable(eid)) continue;
            if (!AIEngine.CanRefitCargo(eid, cargo_id) && AIEngine.GetCargoType(eid) != cargo_id) continue;
            local cap = AIEngine.GetCapacity(eid);
            local spd = AIEngine.GetMaxSpeed(eid);
            local score = cap * spd;
            if (score > best_score) {
                best_score = score;
                best_id = eid;
            }
        }
        return best_id;
    }

    function FindRoadAdjacentTile(center_tile, radius) {
        local cx = AIMap.GetTileX(center_tile);
        local cy = AIMap.GetTileY(center_tile);
        for (local r = 1; r <= radius; r++) {
            for (local dx = -r; dx <= r; dx++) {
                for (local dy = -r; dy <= r; dy++) {
                    local tx = cx + dx;
                    local ty = cy + dy;
                    if (!AIMap.IsValidTile(AIMap.GetTileIndex(tx, ty))) continue;
                    local t = AIMap.GetTileIndex(tx, ty);
                    if (!AITile.IsBuildable(t)) continue;
                    if (AITile.GetSlope(t) != AITile.SLOPE_FLAT) continue;

                    local neighbors = [
                        AIMap.GetTileIndex(tx + 1, ty),
                        AIMap.GetTileIndex(tx - 1, ty),
                        AIMap.GetTileIndex(tx, ty + 1),
                        AIMap.GetTileIndex(tx, ty - 1)
                    ];
                    foreach (nt in neighbors) {
                        if (AIMap.IsValidTile(nt) && AIRoad.IsRoadTile(nt)) {
                            return { tile = t, front = nt };
                        }
                    }
                }
            }
        }
        return null;
    }

    function FindFlatTileNear(center_tile, min_r, max_r) {
        local cx = AIMap.GetTileX(center_tile);
        local cy = AIMap.GetTileY(center_tile);
        for (local r = min_r; r <= max_r; r++) {
            for (local dx = -r; dx <= r; dx++) {
                for (local dy = -r; dy <= r; dy++) {
                    local tx = cx + dx;
                    local ty = cy + dy;
                    local t = AIMap.GetTileIndex(tx, ty);
                    if (!AIMap.IsValidTile(t)) continue;
                    if (!AITile.IsBuildable(t)) continue;
                    if (AITile.GetSlope(t) != AITile.SLOPE_FLAT) continue;
                    local front = AIMap.GetTileIndex(tx + 1, ty);
                    if (AIMap.IsValidTile(front) && (AITile.IsBuildable(front) || AIRoad.IsRoadTile(front)) && AITile.GetSlope(front) == AITile.SLOPE_FLAT) {
                        return { tile = t, front = front };
                    }
                }
            }
        }
        return null;
    }

    function BuildStraightRoad(a, b) {
        local ax = AIMap.GetTileX(a);
        local ay = AIMap.GetTileY(a);
        local bx = AIMap.GetTileX(b);
        local by = AIMap.GetTileY(b);

        local cur_x = ax;
        local cur_y = ay;
        local steps = 0;

        while ((cur_x != bx || cur_y != by) && steps < 200) {
            steps++;
            local next_x = cur_x;
            local next_y = cur_y;
            if (cur_x < bx) next_x++;
            else if (cur_x > bx) next_x--;
            else if (cur_y < by) next_y++;
            else if (cur_y > by) next_y--;

            local t1 = AIMap.GetTileIndex(cur_x, cur_y);
            local t2 = AIMap.GetTileIndex(next_x, next_y);
            if (!AIRoad.BuildRoad(t1, t2)) {
                /* Try detour on perpendicular axis if blocked */
                if (cur_x != bx && cur_y != by) {
                    local alt_y = (cur_y < by) ? (cur_y + 1) : (cur_y - 1);
                    local t_alt = AIMap.GetTileIndex(cur_x, alt_y);
                    if (AIRoad.BuildRoad(t1, t_alt)) {
                        cur_y = alt_y;
                        continue;
                    }
                }
                return false;
            }
            cur_x = next_x;
            cur_y = next_y;
        }
        return (cur_x == bx && cur_y == by);
    }

    function TryBuildBusRoute() {
        if (AICompany.GetBankBalance(AICompany.COMPANY_SELF) < 15000) return false;

        local pax_cid = this.GetPassengerCargoID();
        local bus_id = this.FindBestEngine(pax_cid);
        if (bus_id < 0) return false;

        local towns = AITownList();
        towns.Valuate(AITown.GetPopulation);
        towns.Sort(AIList.SORT_BY_VALUE, false);

        foreach (tid, pop in towns) {
            if (tid in this.built_towns) continue;
            if (pop < 250) break;

            local center = AITown.GetLocation(tid);
            local s1 = this.FindRoadAdjacentTile(center, 6);
            if (s1 == null) continue;

            local s2 = null;
            local cx = AIMap.GetTileX(center);
            local cy = AIMap.GetTileY(center);
            for (local r = 5; r <= 12 && s2 == null; r++) {
                for (local dx = -r; dx <= r && s2 == null; dx++) {
                    for (local dy = -r; dy <= r && s2 == null; dy++) {
                        local t = AIMap.GetTileIndex(cx + dx, cy + dy);
                        if (!AIMap.IsValidTile(t) || AIMap.DistanceManhattan(t, s1.tile) < 5) continue;
                        if (!AITile.IsBuildable(t) || AITile.GetSlope(t) != AITile.SLOPE_FLAT) continue;
                        local nt = AIMap.GetTileIndex(cx + dx + 1, cy + dy);
                        if (AIMap.IsValidTile(nt) && AIRoad.IsRoadTile(nt)) {
                            s2 = { tile = t, front = nt };
                        }
                    }
                }
            }
            if (s2 == null) continue;

            if (!AIRoad.BuildRoadStation(s1.tile, s1.front, AIRoad.ROADVEHTYPE_BUS, AIStation.STATION_NEW)) continue;
            if (!AIRoad.BuildRoadStation(s2.tile, s2.front, AIRoad.ROADVEHTYPE_BUS, AIStation.STATION_NEW)) continue;

            local dep = this.FindRoadAdjacentTile(s1.tile, 5);
            if (dep == null) continue;
            if (!AIRoad.BuildRoadDepot(dep.tile, dep.front)) continue;

            local veh = AIVehicle.BuildVehicle(dep.tile, bus_id);
            if (!AIVehicle.IsValidVehicle(veh)) continue;

            AIOrder.AppendOrder(veh, s1.tile, AIOrder.OF_NONE);
            AIOrder.AppendOrder(veh, s2.tile, AIOrder.OF_NONE);
            AIVehicle.StartStopVehicle(veh);

            this.built_towns[tid] <- true;
            AILog.Info("Built bus route in " + AITown.GetName(tid) + "!");
            return true;
        }
        return false;
    }

    function TryBuildCargoRoute() {
        if (AICompany.GetBankBalance(AICompany.COMPANY_SELF) < 35000) return false;

        local inds = AIIndustryList();
        foreach (p_id, _ in inds) {
            local p_type = AIIndustry.GetIndustryType(p_id);
            local prod_c = AIIndustryType.GetProducedCargo(p_type);
            foreach (cid, _ in prod_c) {
                if (AIIndustry.GetLastMonthProduction(p_id, cid) <= 0) continue;
                local truck_id = this.FindBestEngine(cid);
                if (truck_id < 0) continue;

                local p_tile = AIIndustry.GetLocation(p_id);
                foreach (c_id, _ in inds) {
                    if (p_id == c_id) continue;
                    local key = p_id + "_" + c_id + "_" + cid;
                    if (key in this.built_routes) continue;

                    local c_type = AIIndustry.GetIndustryType(c_id);
                    local acc_c = AIIndustryType.GetAcceptedCargo(c_type);
                    if (!acc_c.HasItem(cid)) continue;

                    local c_tile = AIIndustry.GetLocation(c_id);
                    local dist = AIMap.DistanceManhattan(p_tile, c_tile);
                    if (dist < 15 || dist > 55) continue;

                    local st1 = this.FindFlatTileNear(p_tile, 2, 6);
                    local st2 = this.FindFlatTileNear(c_tile, 2, 6);
                    if (st1 == null || st2 == null) continue;

                    if (!this.BuildStraightRoad(st1.front, st2.front)) {
                        this.built_routes[key] <- true;
                        continue;
                    }

                    if (!AIRoad.BuildRoadStation(st1.tile, st1.front, AIRoad.ROADVEHTYPE_TRUCK, AIStation.STATION_NEW)) continue;
                    if (!AIRoad.BuildRoadStation(st2.tile, st2.front, AIRoad.ROADVEHTYPE_TRUCK, AIStation.STATION_NEW)) continue;

                    local dep = this.FindRoadAdjacentTile(st1.front, 4);
                    if (dep == null) continue;
                    if (!AIRoad.BuildRoadDepot(dep.tile, dep.front)) continue;

                    for (local n = 0; n < 2; n++) {
                        local veh = AIVehicle.BuildVehicle(dep.tile, truck_id);
                        if (AIVehicle.IsValidVehicle(veh)) {
                            if (AIEngine.GetCargoType(truck_id) != cid) {
                                AIVehicle.RefitVehicle(veh, cid);
                            }
                            AIOrder.AppendOrder(veh, st1.tile, AIOrder.OF_FULL_LOAD_ANY);
                            AIOrder.AppendOrder(veh, st2.tile, AIOrder.OF_NONE);
                            AIVehicle.StartStopVehicle(veh);
                        }
                    }

                    this.built_routes[key] <- true;
                    AILog.Info("Built cargo truck route: " + AIIndustry.GetName(p_id) + " -> " + AIIndustry.GetName(c_id));
                    return true;
                }
            }
        }
        return false;
    }
}
