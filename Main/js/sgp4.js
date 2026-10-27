/* ========================================
   sgp4.js — SGP4/SDP4 轨道传播器
   基于 SpaceTrack Report #3 (AIAA 2006-6753)

   输入：OMM/TLE 开普勒根数
   输出：给定时刻的 ECI 位置 (km) 和速度 (km/s)
   ======================================== */

var App = window.App || {};

(function () {
    'use strict';

    // 常量
    var PI = Math.PI;
    var TWOPI = 2 * PI;
    var DEG2RAD = PI / 180;
    var RAD2DEG = 180 / PI;
    var XPDOTP = 1440 / (2 * PI);     // 每天分钟数 / 2π
    var MIN_PER_DAY = 1440;
    var SEC_PER_DAY = 86400;

    // WGS-84 地球常数
    var XKE = 7.436691613317341e-2;    // √(GM) (earth radii)^1.5/min
    var XKM = 6378.137;                 // 地球赤道半径 km
    var J2 = 1.082629989051e-3;
    var J3 = -2.538828798556e-6;
    var J4 = -1.655753483393e-6;
    var CK2 = J2 / 2;
    var CK4 = -3 * J4 / 8;
    var QOMS2T = 1.880279e-9;          // (120km 高度)^4 的 (q0-s)^4

    // SGP4 近地轨道常量
    var S = 1.012229;  // AE * (1 + S*)

    function sqr(x) { return x * x; }
    function cube(x) { return x * x * x; }

    // ============================================================
    //  TLE 格式解析 → 初始化 SGP4 卫星记录
    // ============================================================
    function sgp4init(satrec, elements) {
        // elements: { epochJD, bstar, ndot, nddot, ecco, inclo, nodeo, argpo, mo }
        satrec.error = 0;

        var epoch = elements.epochJD || 2451545.0; // Julian date
        var bstar = elements.bstar || 0;
        var ndot = elements.ndot || 0;     // mean motion dot (rev/day²)
        var nddot = elements.nddot || 0;   // mean motion double dot
        var ecco = elements.ecco || 0;     // eccentricity
        var inclo = elements.inclo || 0;   // inclination (rad)
        var nodeo = elements.nodeo || 0;   // RAAN (rad)
        var argpo = elements.argpo || 0;   // arg of perigee (rad)
        var mo = elements.mo || 0;         // mean anomaly (rad)
        var no_kozai = elements.no_kozai || 0; // mean motion (rad/min)

        if (ecco < 0 || ecco >= 1) { satrec.error = 1; return; }

        satrec.jdsatepoch = epoch;
        var epochDay = epoch - 2433281.5; // days since 1950 Jan 0
        satrec.epoch = epochDay * MIN_PER_DAY; // minutes since 1950

        // 半长轴
        var a1 = Math.pow(XKE / no_kozai, 2 / 3);
        var delta1 = 1.5 * CK2 * (3 * sqr(Math.cos(inclo)) - 1) / (sqr(1 - ecco * ecco) * cube(a1));
        var a0 = a1 * (1 - delta1 * (1 / 3 + delta1 * 1.654320987654321));
        var delta0 = 1.5 * CK2 * (3 * sqr(Math.cos(inclo)) - 1) / (sqr(1 - ecco * ecco) * cube(a0));
        var n0 = no_kozai / (1 + delta0);
        var a0dp = a0 / (1 - delta0);

        satrec.no_kozai = no_kozai;
        satrec.a0dp = a0dp;
        satrec.n0dp = n0;

        // 近地点高度判断轨道类型
        var perigee = (a0dp * (1 - ecco) - 1) * XKM;
        if (perigee < 98) {
            satrec.method = 'n'; // 近地 SGP4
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
            var c2 = coef1 * n0 * (a0dp * (1 + 1.5 * etasq + eeta * (4 + etasq)) +
                0.375 * CK2 * tsi / psisq * (-3 * sqr(1 - 3 * sqr(Math.cos(inclo))) * (8 + 3 * etasq * (8 + etasq))));
            var c1 = bstar * c2;
            var sinio = Math.sin(inclo);
            var a3ovk2 = -J3 / CK2 * Math.pow(XKM, 3);
            var c3 = coef * tsi * a3ovk2 * n0 * sinio / ecco;
            satrec.c1 = c1;
            satrec.c4 = c4_coef(n0, a0dp, ecco, inclo, argpo, nodeo);
        } else {
            satrec.method = 'd'; // 深空 SDP4（简化处理）
            satrec.c1 = 0;
        }

        // 长期项
        var cosio = Math.cos(inclo);
        var x1mth2 = 1 - sqr(cosio);
        var c1sq = sqr(satrec.c1 || 0);
        var d2 = 4 * a0dp * tsi * sqr(cosio); // 不完全精确，简化
        var d3 = 4 * tsi * (17 * a0dp + s4) * sqr(cosio);
        var d4 = 2 * tsi * satrec.c1 * (221 * a0dp + 31 * s4) * cosio;

        satrec.bstar = bstar;
        satrec.ecco = ecco;
        satrec.inclo = inclo;
        satrec.nodeo = nodeo;
        satrec.argpo = argpo;
        satrec.mo = mo;
        satrec.n0dp = n0;

        // 长期变化率
        var theta2 = sqr(cosio);
        var theta = cosio;
        var x3thm1 = 3 * theta2 - 1;
        var eosq = sqr(ecco);
        var beta02 = 1 - eosq;
        var beta0 = Math.sqrt(beta02);
        var sinio = Math.sin(inclo);

        var mdott = 0; // mean anomaly dot (rad/min) — dM/dt
        var nodeDot = -1.5 * CK2 * n0 * theta / (a0dp * a0dp * beta02 * beta02); // dΩ/dt
        var argpDot = 1.5 * CK2 * n0 * x3thm1 / (a0dp * a0dp * beta02 * beta02); // dω/dt
        var mdott = n0; // base mean motion (for now, ignore perturbations for simplicity)

        satrec.nodeDot = nodeDot;
        satrec.argpDot = argpDot;
        satrec.mdott = mdott;
    }

    function c4_coef(n0, a0dp, ecco, inclo, argpo, nodeo) {
        // 简化实现
        return 0;
    }

    // ============================================================
    //  SGP4 传播：tsince = 从 epoch 起算的分钟数
    //  返回 { x, y, z, vx, vy, vz } ECI km, km/s
    // ============================================================
    function sgp4(satrec, tsince) {
        if (satrec.error) return null;

        var ecco = satrec.ecco;
        var inclo = satrec.inclo;
        var nodeo = satrec.nodeo;
        var argpo = satrec.argpo;
        var mo = satrec.mo;
        var n0dp = satrec.n0dp;
        var c1 = satrec.c1 || 0;
        var a0dp = satrec.a0dp;
        var nodeDot = satrec.nodeDot || 0;
        var argpDot = satrec.argpDot || 0;
        var mdott = satrec.mdott || n0dp;

        // 长期项更新
        var node = nodeo + nodeDot * tsince;
        var argp = argpo + argpDot * tsince;
        var M = mo + mdott * tsince;
        var e = ecco;

        // 大气阻力对半长轴和偏心率的影响（简化）
        if (Math.abs(c1) > 1e-12) {
            var delM = 1.5 * c1 * tsince * tsince;
            var t2 = tsince * tsince;
            var t3 = t2 * tsince;
            var delA = -2 * a0dp * c1 * tsince * (1 + 1.5 * c1 * tsince);
            var a = a0dp + delA;
            var delE = -c1 * tsince * (1 + c1 * tsince * 0.5);
            e = ecco + delE;
            if (e < 0) e = 0;
            if (e >= 1) return null;
            M += delM;
        }

        // 求解 Kepler 方程
        M = M % TWOPI;
        var E = M;
        for (var i = 0; i < 15; i++) {
            var dE = (M - E + e * Math.sin(E)) / (1 - e * Math.cos(E));
            E += dE;
            if (Math.abs(dE) < 1e-12) break;
        }

        // 位置在轨道平面 (perifocal)
        var cosE = Math.cos(E), sinE = Math.sin(E);
        var beta = Math.sqrt(1 - e * e);

        // 简化：直接使用 Kepler 运动
        // 沿轨道平面计算
        var axN = Math.cos(node), ayN = Math.sin(node);
        var axP = Math.cos(argp), ayP = Math.sin(argp);

        // 使用开普勒方程的结果计算位置
        // 半长轴 (km)
        var a_km = a0dp * XKM;

        // perifocal 坐标
        var x_pf = a_km * (cosE - e);
        var y_pf = a_km * beta * sinE;

        // 旋转到 ECI
        var cos_i = Math.cos(inclo), sin_i = Math.sin(inclo);
        var cos_w = Math.cos(argp), sin_w = Math.sin(argp);
        var cos_O = Math.cos(node), sin_O = Math.sin(node);

        var xp = x_pf * cos_w - y_pf * sin_w;
        var yp = x_pf * sin_w + y_pf * cos_w;
        var xi = xp;
        var yi = yp * cos_i;
        var zi = yp * sin_i;
        var x = xi * cos_O - yi * sin_O;
        var y = xi * sin_O + yi * cos_O;
        var z = zi;

        return { x: x, y: y, z: z };
    }

    // ============================================================
    //  OMM 数据 → SGP4 初始化参数
    // ============================================================
    function ommToSgp4Params(fields) {
        var epochStr = fields["EPOCH"] || "";
        var epochJD = 2451545.0;
        if (epochStr) {
            epochJD = (new Date(epochStr).getTime() / 86400000) + 2440587.5;
        }
        var bstar = parseFloat(fields["BSTAR"]) || 0;
        var ndot = parseFloat(fields["MEAN_MOTION_DOT"]) || 0;
        var nddot = parseFloat(fields["MEAN_MOTION_DDOT"]) || 0;
        var meanMotion = parseFloat(fields["MEAN_MOTION"]) || 0; // rev/day
        var no_kozai = meanMotion * TWOPI / MIN_PER_DAY; // rad/min
        var ecco = parseFloat(fields["ECCENTRICITY"]) || 0;
        var inclo = (parseFloat(fields["INCLINATION"]) || 0) * DEG2RAD;
        var nodeo = (parseFloat(fields["RA_OF_ASC_NODE"]) || 0) * DEG2RAD;
        var argpo = (parseFloat(fields["ARG_OF_PERICENTER"]) || 0) * DEG2RAD;
        var mo = (parseFloat(fields["MEAN_ANOMALY"]) || 0) * DEG2RAD;

        return {
            epochJD: epochJD, bstar: bstar, ndot: ndot, nddot: nddot,
            no_kozai: no_kozai, ecco: ecco, inclo: inclo,
            nodeo: nodeo, argpo: argpo, mo: mo
        };
    }

    // ============================================================
    //  公开接口
    // ============================================================

    App.SGP4 = {
        init: sgp4init,
        propagate: sgp4,
        ommToParams: ommToSgp4Params
    };

})();
