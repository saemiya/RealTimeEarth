/* ========================================
   sgp4Worker.js — SGP4 轨道传播 Web Worker

   职责：
     1. 接收主线程的卫星 SGP4 记录
     2. 每次 "update" 时并行传播所有卫星的 ECI 位置
     3. 批量回传位置更新，不阻塞 UI 渲染

   协议 (主线程 → Worker)：
     { type: "add",    satellites: [{id, sgp4rec}, ...] }
     { type: "remove", ids: [id, ...] }
     { type: "update", tsinceBase: number, gmst: number }
     { type: "buildOrbits", requestId: string, tsinceBase:number, gmst:number, orbits: [{id, a, e, inc, raan, argp, epochTime, periodMinutes, sgp4rec, lowRes:bool}, ...] }
     { type: "predictPasses", requestId:string, startUnixSeconds:number, durationSeconds:number, targetLat:number, targetLng:number, radiusKm:number, maxResults:number }
     { type: "clear" }

   协议 (Worker → 主线程)：
     { type: "positions",      updates: [{id, x, y, z}, ...] }
     { type: "orbitData",      requestId: string, data: [{id, positions: Float32Array}, ...] }
     { type: "passPrediction", requestId: string, passes: [{id, closestUnixSeconds, distanceKm}], scannedCount:number }
   ======================================== */

(function () {
    'use strict';

    // ═══════════════════════════════════════════════════
    //  地球物理常量 (WGS-84)
    // ═══════════════════════════════════════════════════
    var PI = Math.PI;
    var TWOPI = 2 * PI;
    var DEG2RAD = PI / 180;
    var RAD2DEG = 180 / PI;
    var MIN_PER_DAY = 1440;
    var XKE = 7.436691613317341e-2;     // √(GM) (earth radii)^1.5/min
    var XKM = 6378.137;                  // 地球赤道半径 km
    var J2 = 1.082629989051e-3;
    var J3 = -2.538828798556e-6;
    var J4 = -1.655753483393e-6;
    var CK2 = J2 / 2;
    var CK4 = -3 * J4 / 8;
    var QOMS2T = 1.880279e-9;
    var S = 1.012229;

    function sqr(x) { return x * x; }
    function cube(x) { return x * x * x; }

    // ═══════════════════════════════════════════════════
    //  SGP4 初始化
    // ═══════════════════════════════════════════════════
    function sgp4init(satrec, elements) {
        satrec.error = 0;
        var epoch  = elements.epochJD || 2451545.0;
        var bstar  = elements.bstar || 0;
        var ecco   = elements.ecco || 0;
        var inclo  = elements.inclo || 0;
        var nodeo  = elements.nodeo || 0;
        var argpo  = elements.argpo || 0;
        var mo     = elements.mo || 0;
        var no_kozai = elements.no_kozai || 0;

        if (ecco < 0 || ecco >= 1) { satrec.error = 1; return; }

        satrec.jdsatepoch = epoch;
        var epochDay = epoch - 2433281.5;
        satrec.epoch = epochDay * MIN_PER_DAY;

        var a1 = Math.pow(XKE / no_kozai, 2 / 3);
        var delta1 = 1.5 * CK2 * (3 * sqr(Math.cos(inclo)) - 1)
                    / (sqr(1 - ecco * ecco) * cube(a1));
        var a0 = a1 * (1 - delta1 * (1 / 3 + delta1 * 1.654320987654321));
        var delta0 = 1.5 * CK2 * (3 * sqr(Math.cos(inclo)) - 1)
                    / (sqr(1 - ecco * ecco) * cube(a0));
        var n0 = no_kozai / (1 + delta0);
        var a0dp = a0 / (1 - delta0);

        satrec.no_kozai = no_kozai;
        satrec.a0dp = a0dp;
        satrec.n0dp = n0;

        var perigee = (a0dp * (1 - ecco) - 1) * XKM;
        if (perigee < 98) {
            satrec.method = 'n';
            var s4 = S;
            var qoms24 = QOMS2T;
            if (perigee < 156) {
                s4 = perigee - 78;
                qoms24 = Math.pow((120 - s4) / XKM, 4);
                if (perigee <= 98) s4 = 20;
            }
            var pinv = 1 / (a0dp * sqr(1 - ecco));
            var tsi = 1 / (a0dp - s4);
            var eta = a0dp * ecco * tsi;
            var etasq = eta * eta;
            var eeta = ecco * eta;
            var psisq = Math.abs(1 - etasq);
            var coef = qoms24 * Math.pow(tsi, 4);
            var coef1 = coef / Math.pow(psisq, 3.5);
            var c2 = coef1 * n0 * (a0dp * (1 + 1.5 * etasq + eeta * (4 + etasq))
                + 0.375 * CK2 * tsi / psisq * (-3 * sqr(1 - 3 * sqr(Math.cos(inclo)))
                * (8 + 3 * etasq * (8 + etasq))));
            var c1 = bstar * c2;
            satrec.c1 = c1;
        } else {
            satrec.method = 'd';
            satrec.c1 = 0;
        }

        var cosio = Math.cos(inclo);
        satrec.bstar  = bstar;
        satrec.ecco   = ecco;
        satrec.inclo  = inclo;
        satrec.nodeo  = nodeo;
        satrec.argpo  = argpo;
        satrec.mo     = mo;
        satrec.n0dp   = n0;

        var theta = cosio;
        var eosq = sqr(ecco);
        var beta02 = 1 - eosq;
        satrec.nodeDot = -1.5 * CK2 * n0 * theta
                        / (a0dp * a0dp * beta02 * beta02);
        satrec.argpDot = 1.5 * CK2 * n0 * (3 * theta * theta - 1)
                        / (a0dp * a0dp * beta02 * beta02);
        satrec.mdott = n0;
    }

    // ═══════════════════════════════════════════════════
    //  SGP4 传播 → ECI 位置 (km)
    // ═══════════════════════════════════════════════════
    function sgp4(satrec, tsince) {
        if (satrec.error) return null;

        var ecco   = satrec.ecco;
        var inclo  = satrec.inclo;
        var nodeo  = satrec.nodeo;
        var argpo  = satrec.argpo;
        var mo     = satrec.mo;
        var n0dp   = satrec.n0dp;
        var c1     = satrec.c1 || 0;
        var a0dp   = satrec.a0dp;
        var nodeDot = satrec.nodeDot || 0;
        var argpDot = satrec.argpDot || 0;
        var mdott   = satrec.mdott || n0dp;

        var node = nodeo + nodeDot * tsince;
        var argp = argpo + argpDot * tsince;
        var M = mo + mdott * tsince;
        var e = ecco;

        if (Math.abs(c1) > 1e-12) {
            var delM = 1.5 * c1 * tsince * tsince;
            var delA = -2 * a0dp * c1 * tsince * (1 + 1.5 * c1 * tsince);
            var a = a0dp + delA;
            var delE = -c1 * tsince * (1 + c1 * tsince * 0.5);
            e = ecco + delE;
            if (e < 0) e = 0;
            if (e >= 1) return null;
            M += delM;
        }

        M = M % TWOPI;
        var E = M;
        for (var i = 0; i < 15; i++) {
            var dE = (M - E + e * Math.sin(E)) / (1 - e * Math.cos(E));
            E += dE;
            if (Math.abs(dE) < 1e-12) break;
        }

        var cosE = Math.cos(E), sinE = Math.sin(E);
        var beta = Math.sqrt(Math.max(1 - e * e, 0));
        var a_km = a0dp * XKM;

        // perifocal → ECI
        var x_pf = a_km * (cosE - e);
        var y_pf = a_km * beta * sinE;

        var cos_i = Math.cos(inclo), sin_i = Math.sin(inclo);
        var cos_w = Math.cos(argp), sin_w = Math.sin(argp);
        var cos_O = Math.cos(node), sin_O = Math.sin(node);

        var xp = x_pf * cos_w - y_pf * sin_w;
        var yp = x_pf * sin_w + y_pf * cos_w;
        var xi = xp;
        var yi = yp * cos_i;
        var zi = yp * sin_i;

        return {
            x: xi * cos_O - yi * sin_O,
            y: xi * sin_O + yi * cos_O,
            z: zi
        };
    }

    // ═══════════════════════════════════════════════════
    //  Kepler 轨道 → 轨道环位置数组 (ECEF km)
    // ═══════════════════════════════════════════════════
    function computeOrbitPositions(a_km, e, inc_deg, raan_deg, argp_deg, epochTime, lowRes, gmstOverride) {
        var b = a_km * Math.sqrt(Math.max(1 - e * e, 0));
        var gmstRad = isFinite(gmstOverride) ? gmstOverride : gmstFromUnixSeconds(epochTime);
        var cos_g = Math.cos(gmstRad), sin_g = Math.sin(gmstRad);

        var incRad = inc_deg * DEG2RAD;
        var raanRad = raan_deg * DEG2RAD;
        var argpRad = argp_deg * DEG2RAD;
        var cos_i = Math.cos(incRad), sin_i = Math.sin(incRad);
        var cos_O = Math.cos(raanRad), sin_O = Math.sin(raanRad);
        var cos_w = Math.cos(argpRad), sin_w = Math.sin(argpRad);

        var steps = lowRes ? 13 : 73;
        var positions = new Float32Array(steps * 3);

        for (var i = 0; i < steps; i++) {
            var M = (i / (steps - 1)) * TWOPI;
            var E = M;
            for (var j = 0; j < 8; j++) E = M + e * Math.sin(E);
            var cosE = Math.cos(E), sinE = Math.sin(E);
            var x_orb = a_km * (cosE - e);
            var y_orb = b * sinE;

            var xp = x_orb * cos_w - y_orb * sin_w;
            var yp = x_orb * sin_w + y_orb * cos_w;
            var zi = yp * sin_i;
            var xi = xp;
            var yi = yp * cos_i;
            var x_eci = xi * cos_O - yi * sin_O;
            var y_eci = xi * sin_O + yi * cos_O;

            positions[i * 3]     = x_eci * cos_g + y_eci * sin_g;
            positions[i * 3 + 1] = -x_eci * sin_g + y_eci * cos_g;
            positions[i * 3 + 2] = zi;
        }
        return positions;
    }

    function gmstFromUnixSeconds(epochTime) {
        var jd2000 = 2451545.0;
        var jd = (epochTime / 86400.0) + 2440587.5;
        return ((280.4606 + 360.9856123 * (jd - jd2000)) % 360) * DEG2RAD;
    }

    function eciToFixedKm(eci, gmstRad, positions, offset) {
        var cos_g = Math.cos(gmstRad), sin_g = Math.sin(gmstRad);
        positions[offset]     = eci.x * cos_g + eci.y * sin_g;
        positions[offset + 1] = -eci.x * sin_g + eci.y * cos_g;
        positions[offset + 2] = eci.z;
    }

    function sgp4PeriodMinutes(rec, fallbackPeriodMinutes) {
        if (isFinite(fallbackPeriodMinutes) && fallbackPeriodMinutes > 0) return fallbackPeriodMinutes;
        var n = rec && (rec.n0dp || rec.no_kozai);
        if (isFinite(n) && n > 0) return TWOPI / n;
        return 96;
    }

    function computeSgp4OrbitPositions(rec, tsinceBase, gmstRad, periodMinutes, lowRes) {
        if (!rec || rec.error || !isFinite(tsinceBase)) return null;
        var steps = lowRes ? 13 : 73;
        var positions = new Float32Array(steps * 3);
        var startTsince = tsinceBase - (rec.epoch || 0);
        var period = sgp4PeriodMinutes(rec, periodMinutes);
        var valid = 0;

        for (var i = 0; i < steps; i++) {
            var tsince = startTsince + period * (i / (steps - 1));
            var eci = sgp4(rec, tsince);
            if (!eci) return null;
            eciToFixedKm(eci, gmstRad, positions, i * 3);
            valid++;
        }
        return valid >= 2 ? positions : null;
    }

    // ═══════════════════════════════════════════════════
    //  卫星存储
    // ═══════════════════════════════════════════════════
    var _satellites = {};  // { id: sgp4rec }

    function addSatellites(list) {
        for (var i = 0; i < list.length; i++) {
            var item = list[i];
            // 初始化或更新 SGP4 记录
            if (item.sgp4rec) {
                if (item.sgp4rec.ecco == null && item.elements) {
                    // 首次初始化 (来自 OMM 导入)
                    sgp4init(item.sgp4rec, item.elements);
                }
                if (!item.sgp4rec.error) {
                    _satellites[item.id] = item.sgp4rec;
                }
            }
        }
    }

    function removeSatellites(ids) {
        for (var i = 0; i < ids.length; i++) {
            delete _satellites[ids[i]];
        }
    }

    function clearAll() {
        _satellites = {};
    }

    // ═══════════════════════════════════════════════════
    //  批量传播所有卫星
    // ═══════════════════════════════════════════════════
    function propagateAll(tsinceBase, gmst) {
        var ids = Object.keys(_satellites);
        var updates = [];
        var cos_g = Math.cos(gmst), sin_g = Math.sin(gmst);

        for (var i = 0; i < ids.length; i++) {
            var id = ids[i];
            var rec = _satellites[id];
            var tsince = tsinceBase - (rec.epoch || 0);
            var eci = sgp4(rec, tsince);
            if (!eci) continue;

            // ECI → ECEF
            var ex = eci.x * cos_g + eci.y * sin_g;
            var ey = -eci.x * sin_g + eci.y * cos_g;

            updates.push({
                id: parseInt(id, 10),
                x: ex,
                y: ey,
                z: eci.z
            });
        }
        return updates;
    }

    // ═══════════════════════════════════════════════════
    //  批量构建轨道环
    // ═══════════════════════════════════════════════════
    function buildOrbits(orbits, tsinceBase, gmstRad) {
        var data = [];
        for (var i = 0; i < orbits.length; i++) {
            var o = orbits[i];
            try {
                var positions = computeSgp4OrbitPositions(
                    o.sgp4rec, tsinceBase, gmstRad, o.periodMinutes, !!o.lowRes
                );
                if (!positions) {
                    positions = computeOrbitPositions(
                        o.a, o.e, o.inc, o.raan, o.argp, o.epochTime, !!o.lowRes, gmstRad
                    );
                }
                data.push({ id: o.id, positions: positions });
            } catch (e) {
                // skip corrupt entries
            }
        }
        return data;
    }

    function greatCircleDistanceKm(lat1, lng1, lat2, lng2) {
        var dLat = (lat2 - lat1) * DEG2RAD;
        var dLng = (lng2 - lng1) * DEG2RAD;
        var a = sqr(Math.sin(dLat / 2))
            + Math.cos(lat1 * DEG2RAD) * Math.cos(lat2 * DEG2RAD) * sqr(Math.sin(dLng / 2));
        return XKM * 2 * Math.atan2(Math.sqrt(a), Math.sqrt(Math.max(1 - a, 0)));
    }

    function satelliteSubpoint(eci, unixSeconds) {
        var gmst = gmstFromUnixSeconds(unixSeconds);
        var cosG = Math.cos(gmst), sinG = Math.sin(gmst);
        var x = eci.x * cosG + eci.y * sinG;
        var y = -eci.x * sinG + eci.y * cosG;
        var z = eci.z;
        return {
            lat: Math.atan2(z, Math.sqrt(x * x + y * y)) * RAD2DEG,
            lng: Math.atan2(y, x) * RAD2DEG
        };
    }

    function distanceAtTime(rec, unixSeconds, targetLat, targetLng) {
        var jd = unixSeconds / 86400.0 + 2440587.5;
        var tsinceBase = (jd - 2433281.5) * MIN_PER_DAY;
        var eci = sgp4(rec, tsinceBase - (rec.epoch || 0));
        if (!eci) return Infinity;
        var subpoint = satelliteSubpoint(eci, unixSeconds);
        return greatCircleDistanceKm(targetLat, targetLng, subpoint.lat, subpoint.lng);
    }

    function predictPasses(msg) {
        var ids = Object.keys(_satellites);
        var passes = [];
        var start = Number(msg.startUnixSeconds) || Date.now() / 1000;
        var duration = Math.max(900, Math.min(Number(msg.durationSeconds) || 10800, 86400));
        var end = start + duration;
        var targetLat = Number(msg.targetLat);
        var targetLng = Number(msg.targetLng);
        var radiusKm = Math.max(20, Math.min(Number(msg.radiusKm) || 300, 2000));
        var maxResults = Math.max(1, Math.min(Number(msg.maxResults) || 30, 100));
        var coarseStep = 120;
        var refineStep = 15;
        var coarseMarginKm = Math.max(900, radiusKm * 2);

        for (var i = 0; i < ids.length; i++) {
            var id = ids[i];
            var rec = _satellites[id];
            var coarseBestDistance = Infinity;
            var coarseBestTime = start;

            for (var t = start; t <= end; t += coarseStep) {
                var coarseDistance = distanceAtTime(rec, t, targetLat, targetLng);
                if (coarseDistance < coarseBestDistance) {
                    coarseBestDistance = coarseDistance;
                    coarseBestTime = t;
                }
            }

            if (coarseBestDistance > radiusKm + coarseMarginKm) continue;

            var refineStart = Math.max(start, coarseBestTime - coarseStep);
            var refineEnd = Math.min(end, coarseBestTime + coarseStep);
            var bestDistance = coarseBestDistance;
            var bestTime = coarseBestTime;
            for (var rt = refineStart; rt <= refineEnd; rt += refineStep) {
                var distance = distanceAtTime(rec, rt, targetLat, targetLng);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestTime = rt;
                }
            }

            if (bestDistance <= radiusKm) {
                passes.push({
                    id: parseInt(id, 10),
                    closestUnixSeconds: Math.round(bestTime),
                    distanceKm: Math.round(bestDistance * 10) / 10
                });
            }
        }

        passes.sort(function (a, b) {
            if (a.closestUnixSeconds !== b.closestUnixSeconds) return a.closestUnixSeconds - b.closestUnixSeconds;
            return a.distanceKm - b.distanceKm;
        });
        return {
            passes: passes.slice(0, maxResults),
            scannedCount: ids.length
        };
    }

    // ═══════════════════════════════════════════════════
    //  消息分发
    // ═══════════════════════════════════════════════════
    self.onmessage = function (e) {
        var msg = e.data;

        switch (msg.type) {
            case 'add':
                if (msg.satellites && msg.satellites.length > 0) {
                    addSatellites(msg.satellites);
                }
                break;

            case 'remove':
                if (msg.ids && msg.ids.length > 0) {
                    removeSatellites(msg.ids);
                }
                break;

            case 'update':
                if (Object.keys(_satellites).length > 0) {
                    var updates = propagateAll(msg.tsinceBase, msg.gmst || 0);
                    if (updates.length > 0) {
                        self.postMessage({
                            type: 'positions',
                            updates: updates
                        });
                    }
                }
                break;

            case 'buildOrbits':
                if (msg.orbits && msg.orbits.length > 0) {
                    var orbitData = buildOrbits(msg.orbits, msg.tsinceBase, msg.gmst || 0);
                    self.postMessage({
                        type: 'orbitData',
                        requestId: msg.requestId,
                        data: orbitData
                    });
                }
                break;

            case 'predictPasses':
                var prediction = predictPasses(msg);
                self.postMessage({
                    type: 'passPrediction',
                    requestId: msg.requestId,
                    passes: prediction.passes,
                    scannedCount: prediction.scannedCount
                });
                break;

            case 'clear':
                clearAll();
                break;

            case 'stats':
                self.postMessage({
                    type: 'stats',
                    count: Object.keys(_satellites).length
                });
                break;
        }
    };

})();
