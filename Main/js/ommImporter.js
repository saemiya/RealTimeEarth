/* ========================================
   ommImporter.js 鈥?CCSDS OMM 鏂囦欢瑙ｆ瀽涓庡鍏?
   鑱岃矗锛?     1. 瑙ｆ瀽 OMM 2.0 鏍煎紡鍗槦鐩綍鏂囦欢
     2. 寮€鏅嫆杞ㄩ亾鏍规暟 鈫?鍦板績鍦板浐鍧愭爣 (lat/lng/alt)
     3. 鎺ㄥ杞ㄩ亾瀵煎嚭閲忥紙鍗婇暱杞淬€佸懆鏈熴€佽繎杩滃湴鐐光€︼級
     4. 杞崲涓?target JSON 鏍煎紡锛岀洿鎺ユ敞鍏?handleTargetData
   ======================================== */

var App = window.App || {};

(function () {

    var GM = 398600.4418;   // 鍦扮悆寮曞姏甯告暟 km鲁/s虏
    var EARTH_R = 6371.0;   // 鍦扮悆骞冲潎鍗婂緞 km

    /**
     * 寮€鏅嫆鏂圭▼姹傝В E - e*sin(E) = M
     */
    function solveKepler(M, e) {
        var E = M;
        for (var i = 0; i < 10; i++) {
            E = M + e * Math.sin(E);
        }
        return E;
    }

    /**
     * 杞ㄩ亾鏍规暟 鈫?WGS84 缁忕含搴﹂珮搴?     * ECI (鎯€х郴) 杞?ECEF (鍦板浐绯?锛屽噺鍘诲湴鐞冭嚜杞搴?     * @returns {{ lat: number, lng: number, alt: number }}
     */
    function keplerToLatLngAlt(a_km, e, inc_deg, raan_deg, argp_deg, M_deg, epochTime) {
        var inc = Cesium.Math.toRadians(inc_deg);
        var raan = Cesium.Math.toRadians(raan_deg);
        var argp = Cesium.Math.toRadians(argp_deg);
        var M = Cesium.Math.toRadians(M_deg);

        var E = solveKepler(M, e);
        var cosE = Math.cos(E), sinE = Math.sin(E);
        var b = a_km * Math.sqrt(Math.max(1 - e * e, 0));

        // 杞ㄩ亾骞抽潰鍧愭爣
        var x_orb = a_km * (cosE - e);
        var y_orb = b * sinE;

        // 杩戝湴鐐瑰箙瑙掓棆杞?        var cos_w = Math.cos(argp), sin_w = Math.sin(argp);
        var xp = x_orb * cos_w - y_orb * sin_w;
        var yp = x_orb * sin_w + y_orb * cos_w;

        // 鍊捐鏃嬭浆
        var cos_i = Math.cos(inc), sin_i = Math.sin(inc);
        var xi = xp;
        var yi = yp * cos_i;
        var zi = yp * sin_i;

        // RAAN 鏃嬭浆
        var cos_O = Math.cos(raan), sin_O = Math.sin(raan);
        var x_eci = xi * cos_O - yi * sin_O;
        var y_eci = xi * sin_O + yi * cos_O;
        var z_eci = zi;

        // 鈽?ECI 鈫?ECEF锛氭牸鏋楀▉娌绘亽鏄熸椂淇
        var gmstAngle = 0;
        if (epochTime > 0) {
            var jd2000 = 2451545.0;
            var jd = (epochTime / 86400.0) + 2440587.5;
            var daysSinceJ2000 = jd - jd2000;
            gmstAngle = Cesium.Math.toRadians((280.4606 + 360.9856123 * daysSinceJ2000) % 360);
        }
        var cos_g = Math.cos(gmstAngle), sin_g = Math.sin(gmstAngle);
        var x_ecef = x_eci * cos_g + y_eci * sin_g;
        var y_ecef = -x_eci * sin_g + y_eci * cos_g;

        // WGS84 澶у湴鍧愭爣
        var ecefVec = new Cesium.Cartesian3(x_ecef * 1000, y_ecef * 1000, z_eci * 1000);
        var cartographic = Cesium.Cartographic.fromCartesian(ecefVec);
        var lat = Cesium.Math.toDegrees(cartographic.latitude);
        var lng = Cesium.Math.toDegrees(cartographic.longitude);
        var alt = cartographic.height / 1000; // m 鈫?km

        return { lat: lat, lng: lng, alt: alt };
    }

    /**
     * 浠?OBJECT_NAME 鎺ㄦ柇鍗槦绫诲瀷锛堢敤浜庨鑹插垎缁勶級
     */
    function inferSatType(name) {
        if (!name) return "未分类";
        var n = name.toUpperCase();
        if (n.indexOf("DEB") !== -1 || n.indexOf("DEBRIS") !== -1 || n.indexOf("FRAGMENT") !== -1) return "碎片";
        if (n.indexOf("R/B") !== -1 || n.indexOf("ROCKET") !== -1) return "火箭体";
        if (n.indexOf("ISS") !== -1 || n.indexOf("CSS") !== -1 || n.indexOf("TIANGONG") !== -1 ||
            n.indexOf("TIANHE") !== -1 || n.indexOf("WENTIAN") !== -1 || n.indexOf("MENGTIAN") !== -1 ||
            n.indexOf("空间站") !== -1) return "空间站";
        if (n.indexOf("STARLINK") !== -1) return "星链";
        if (n.indexOf("ONEWEB") !== -1) return "OneWeb";
        if (n.indexOf("BEIDOU") !== -1 || n.indexOf("BD-") !== -1) return "北斗";
        if (n.indexOf("GPS") !== -1 && n.indexOf("GPS B") !== -1) return "GPS";
        if (n.indexOf("GLONASS") !== -1) return "GLONASS";
        if (n.indexOf("GALILEO") !== -1) return "Galileo";
        if (n.indexOf("IRIDIUM") !== -1) return "铱星";
        if (n.indexOf("ORBSTAR") !== -1 || n.indexOf("ORBCOMM") !== -1) return "Orbcomm";
        if (n.indexOf("YAOGAN") !== -1 || n.indexOf("遥感") !== -1) return "遥感卫星";
        if (n.indexOf("FENGYUN") !== -1 || n.indexOf("风云") !== -1) return "气象卫星";
        if (n.indexOf("CBERS") !== -1 || n.indexOf("资源") !== -1) return "资源卫星";
        return "其他卫星";
    }
    /**
     * 解析单条 OMM 璁板綍 鈫?target JSON 瀵硅薄
     */
    function parseOmmRecord(lines, startIdx) {
        var fields = {};
        // 璇诲彇瀛楁琛岋紙META_START 鍒?META_STOP 涔嬮棿鐨勫唴瀹癸級
        var inMeta = false;
        for (var i = startIdx; i < lines.length; i++) {
            var line = lines[i].trim();
            if (!line) continue;
            if (line === "META_START") { inMeta = true; continue; }
            if (line === "META_STOP") { inMeta = false; continue; }
            if (line.indexOf("CCSDS_OMM_VERS") === 0 && i > startIdx) {
                // 涓嬩竴鏉¤褰曞紑濮?                return { fields: fields, endIdx: i };
            }

            var eqIdx = line.indexOf("=");
            if (eqIdx === -1) continue;

            var key = line.substring(0, eqIdx).trim();
            var valPart = line.substring(eqIdx + 1).trim();
            // 鍘绘帀鍊煎悗闈㈢殑鍗曚綅娉ㄩ噴 [xxx]
            var bracketIdx = valPart.indexOf("[");
            var val = (bracketIdx !== -1) ? valPart.substring(0, bracketIdx).trim() : valPart.trim();

            if (inMeta) {
                fields[key] = val;
            } else {
                fields[key] = val;
            }
        }
        return { fields: fields, endIdx: lines.length };
    }

    /**
     * OMM 瀛楁 鈫?target JSON
     */
    function ommToTarget(fields, idx) {
        var objectName = fields["OBJECT_NAME"] || ("SAT-" + (fields["NORAD_CAT_ID"] || idx));
        var objectId = fields["OBJECT_ID"] || "";        // e.g. "1958-002B"
        var noradId = parseInt(fields["NORAD_CAT_ID"]) || idx;

        // 瑙ｆ瀽 COSPAR ID
        var cosparParts = objectId.split("-");
        var cosparYear = parseInt(cosparParts[0]) || 0;
        var cosparLaunchNo = parseInt(cosparParts[1]) || 0;
        var cosparPart = (cosparParts.length > 2) ? cosparParts[2].charAt(0) : "";

        // 杞ㄩ亾鏍规暟
        var meanMotion = parseFloat(fields["MEAN_MOTION"]) || 0;         // rev/day
        var eccentricity = parseFloat(fields["ECCENTRICITY"]) || 0;
        var inclination = parseFloat(fields["INCLINATION"]) || 0;
        var raan = parseFloat(fields["RA_OF_ASC_NODE"]) || 0;
        var argPerigee = parseFloat(fields["ARG_OF_PERICENTER"]) || 0;
        var meanAnomaly = parseFloat(fields["MEAN_ANOMALY"]) || 0;
        var bstar = parseFloat(fields["BSTAR"]) || 0;
        var mmDot = parseFloat(fields["MEAN_MOTION_DOT"]) || 0;

        // 鍗婇暱杞?(寮€鏅嫆绗笁瀹氬緥)
        var n_revPerSec = meanMotion / 86400.0;
        var a_km = Math.pow(GM / (4 * Math.PI * Math.PI * n_revPerSec * n_revPerSec), 1 / 3);

        // 杞ㄩ亾瀵煎嚭閲?        var period_sec = meanMotion > 0 ? (86400.0 / meanMotion) : 0;
        var perigeeAlt_km = a_km * (1 - eccentricity) - EARTH_R;
        var apogeeAlt_km = a_km * (1 + eccentricity) - EARTH_R;
        var velocity_ms = meanMotion > 0 ?
            Math.sqrt(GM * (2 / a_km - 1 / a_km)) * 1000 : 0; // rough average

        // 褰撳墠浣嶇疆锛堝紑鏅嫆浼犳挱锛屽惈 GMST 淇锛?        var pos = keplerToLatLngAlt(a_km, eccentricity, inclination, raan, argPerigee, meanAnomaly, epochTime);

        // 杞ㄩ亾绫诲瀷
        var orbitType = 0;
        if (period_sec > 0 && period_sec < 13500) orbitType = 0;       // LEO
        else if (period_sec >= 13500 && period_sec < 72000) orbitType = 1; // MEO
        else if (period_sec >= 82800 && period_sec <= 100800) orbitType = 2; // GEO
        else if (eccentricity > 0.2) orbitType = 3;                      // HEO
        else if (Math.abs(inclination - 63.4) < 2) orbitType = 6;        // Molniya

        // 瀵硅薄绫诲瀷锛堜粠 COSPAR Part 鎺ㄦ柇锛?        var objectType = 1; // 榛樿鏈夋晥杞借嵎
        if (cosparPart === "B") objectType = 2;       // 鐏浣?        else if (cosparPart === "C" || cosparPart === "D") objectType = 3; // 纰庣墖

        // 鏄熷骇/绫诲瀷鎺ㄦ柇
        var satType = inferSatType(objectName);

        // EPOCH 瑙ｆ瀽
        var epochStr = fields["EPOCH"] || "";
        var epochTime = 0;
        if (epochStr) {
            epochTime = Math.floor(new Date(epochStr).getTime() / 1000);
        }

        // 鈽?鍒濆鍖?SGP4 杞ㄩ亾浼犳挱鍣?        var sgp4rec = {};
        if (App.SGP4 && fields["MEAN_MOTION"]) {
            App.SGP4.init(sgp4rec, App.SGP4.ommToParams(fields));
        }

        var target = {
            id: noradId,
            _sgp4: sgp4rec,  // SGP4 浼犳挱鍣ㄧ姸鎬?            noradId: noradId,
            cosparYear: cosparYear,
            cosparLaunchNo: cosparLaunchNo,
            cosparPart: cosparPart,
            alias: objectName,
            name: objectName,
            source: 1,  // TLE鍏紑
            confidence: 70,
            deviceType: 2,
            typeIdx: 2,
            objectType: objectType,
            countryCode: 0,
            missionStatus: 1,
            // 杞ㄩ亾
            semiMajorAxis: a_km,
            eccentricity: eccentricity,
            inclination: inclination,
            raan: raan,
            argPerigee: argPerigee,
            meanAnomaly: meanAnomaly,
            epochTime: epochTime,
            perigeeAlt: perigeeAlt_km,
            apogeeAlt: apogeeAlt_km,
            period: Math.round(period_sec),
            velocity: velocity_ms,
            orbitType: orbitType,
            orbitAge: 0,
            orbitUncertainty: 10,
            // 褰撳墠浣嶇疆锛堢粡绾害浠呯敤浜庤鎯呴潰鏉挎樉绀猴紝3D 鐐逛綅鐢?computeSatEcef 璁＄畻锛?            lat: pos.lat,
            lng: pos.lng,
            alt: pos.alt,
            // 浠诲姟
            type: satType,
            missionPurpose: satType,
            missionOwner: "",
            // 鏄熷骇
            constellation: (satType !== "其他卫星" && satType !== "碎片" && satType !== "火箭体") ? satType : "",
            // 鏃堕棿鎴?            createTime: Math.floor(Date.now() / 1000),
            updateTime: Math.floor(Date.now() / 1000),
            dataReceiveTime: Math.floor(Date.now() / 1000),
            // 榛樿鍊?            launchMass: 0, dryMass: 0, length: 0, diameter: 0,
            wingspan: 0, payloadMass: 0, powerBudget: 0, designLife: 0,
            propulsionType: 0, attitudeControl: 0,
            launchVehicle: "", launchSiteId: 0,
            radarCrossSection: 0, opticalMagnitude: 0, spinRate: 0,
            constellationSlot: 0, constellationRole: 0
        };

        return target;
    }

    // ============================================================
    //  鍏紑鎺ュ彛
    // ============================================================

    // 鍓嶇娓叉煋瀹夊叏涓婇檺
    var MAX_SATELLITES = 50000;
    // 鍗曟壒娓叉煋鏁伴噺
    var RENDER_BATCH = 5000;
    // 鎵规闂村欢杩?(ms)锛氱粰 GPU 瓒冲鏃堕棿瀹屾垚寮傛 Primitive 鏋勫缓
    var RENDER_BATCH_DELAY = 200;
    // 鍚庣瀛樺偍鎵规澶у皬
    var UPLOAD_BATCH = 2000;

    // ============================================================
    //  鍏变韩涓婁紶 + 娓叉煋绠＄嚎锛坕mportOmmFile 鍜?importOmmText 鍏辩敤锛?    // ============================================================
    var _uploadQueue = [];
    var _uploading = false;

    function uploadChunk(targets) {
        _uploadQueue.push(targets);
        pumpUpload();
    }

    function pumpUpload() {
        if (_uploading || _uploadQueue.length === 0) return;
        _uploading = true;
        var targets = _uploadQueue.shift();

        function sendSlice(offset) {
            if (offset >= targets.length) {
                _uploading = false;
                targets = null;
                pumpUpload();
                return;
            }
            var end = Math.min(offset + UPLOAD_BATCH, targets.length);
            var slice = targets.slice(offset, end);
            var xhr = new XMLHttpRequest();
            xhr.open("POST", "/api/satellites", true);
            xhr.setRequestHeader("Content-Type", "application/json");
            xhr.onload = function () {
                sendSlice(end);
            };
            xhr.onerror = function () {
                console.warn("[OMM] 涓婁紶澶辫触, 閲嶈瘯...");
                setTimeout(function () { sendSlice(offset); }, 500);
            };
            xhr.send(JSON.stringify(slice));
        }
        sendSlice(0);
    }

    var _renderBusy = false;
    var _pendingRender = [];

    function feedToRenderer(batch) {
        _pendingRender.push(batch);
        pumpRender();
    }

    function pumpRender() {
        if (_renderBusy || _pendingRender.length === 0) return;
        _renderBusy = true;
        var batch = _pendingRender.shift();

        if (typeof App.handleTargetData === "function") {
            try {
                App.handleTargetData(batch);
            } catch (e) {
                console.warn("[OMM] 娓叉煋鎵规寮傚父:", e.message);
            }
        }

        setTimeout(function () {
            _renderBusy = false;
            batch = null;
            pumpRender();
        }, RENDER_BATCH_DELAY);
    }

    /**
     * 瀵煎叆 OMM 鏂囦欢锛堟祦寮忚В鏋愶紝杈硅杈瑰鐞嗭紝閬垮厤鍏ㄩ噺鍐呭瓨鍫嗙Н锛?     */
    App.importOmmFile = function (event) {
        var file = event.target.files[0];
        if (!file) return;

        console.log("[OMM] 寮€濮嬫祦寮忚В鏋?", file.name, "澶у皬:", (file.size / 1024 / 1024).toFixed(1), "MB");
        App.showToast("馃摜 姝ｅ湪娴佸紡瑙ｆ瀽 OMM 鏂囦欢...", "info");

        var reader = new FileReader();
        reader.onload = function (e) {
            var text = e.target.result;
            var lines = text.split(/\r?\n/);
            // 鈽?閲婃斁澶у瓧绗︿覆寮曠敤锛岄檷浣?GC 鍘嬪姏
            text = null;
            e.target.result = null;

            var startTime = Date.now();

            // 鈹€鈹€ 绗竴閬嶏細鎵弿璁板綍杈圭晫 鈹€鈹€
            var recordStarts = [];
            for (var i = 0; i < lines.length; i++) {
                var line = lines[i].trim();
                if (line && line.indexOf("CCSDS_OMM_VERS") === 0) {
                    recordStarts.push(i);
                }
            }

            var totalRecords = recordStarts.length;
            var processed = 0;
            var skipped = 0;
            var renderBuffer = [];

            console.log("[OMM] 扫描完成: " + totalRecords + " 条记录，开始流式解析");

            // 鈹€鈹€ 娴佸紡澶勭悊鍥炶皟锛氳В鏋愪竴鎵?鈫?涓婁紶鍚庣 鈫?绱Н娓叉煋缂撳啿鍖?鈫?娓叉煋 鈫?閲婃斁 鈹€鈹€
            var parseIdx = 0;
            var PARSE_CHUNK = 1000; // 姣忔瑙ｆ瀽 1000 鏉?
            function processNextChunk() {
                if (parseIdx >= totalRecords) {
                    // 鈹€鈹€ 鎵€鏈夎褰曡В鏋愬畬鎴愶紝鍒锋柊娈嬬暀娓叉煋缂撳啿鍖?鈹€鈹€
                    flushRenderBuffer(true);
                    return;
                }

                var endIdx = Math.min(parseIdx + PARSE_CHUNK, totalRecords);
                var chunkTargets = [];

                for (var j = parseIdx; j < endIdx; j++) {
                    try {
                        var result = parseOmmRecord(lines, recordStarts[j]);
                        if (result.fields && Object.keys(result.fields).length > 3) {
                            var target = ommToTarget(result.fields, j + 1);
                            chunkTargets.push(target);
                            if (chunkTargets.length % 500 === 0) processed += 500;
                        } else {
                            skipped++;
                        }
                    } catch (err) {
                        skipped++;
                    }
                }
                processed += chunkTargets.length;

                // 涓婁紶鍚庣锛堝紓姝ュ彂閫侊紝涓嶉樆濉炶В鏋愶級
                if (chunkTargets.length > 0) {
                    uploadChunk(chunkTargets.slice());
                }

                // 累积渲染缓冲区
                for (var k = 0; k < chunkTargets.length; k++) {
                    renderBuffer.push(chunkTargets[k]);
                    // 杈惧埌鎵规澶у皬鏃跺杺缁欐覆鏌撳櫒
                    if (renderBuffer.length >= RENDER_BATCH) {
                        var batch = renderBuffer.splice(0, RENDER_BATCH);
                        feedToRenderer(batch);
                    }
                }
                chunkTargets = null;

                parseIdx = endIdx;

                // 杩涘害鎻愮ず
                if (parseIdx % 10000 === 0 || parseIdx >= totalRecords) {
                    console.log("[OMM] 瑙ｆ瀽杩涘害: " + processed + "/" + totalRecords
                        + " (" + (processed / Math.max(totalRecords, 1) * 100).toFixed(0) + "%)");
                }

                // 浣跨敤 setTimeout 璁╁嚭涓荤嚎绋嬶紝閬垮厤闀夸换鍔￠樆濉?UI
                setTimeout(processNextChunk, 0);
            }

            function flushRenderBuffer(isLast) {
                if (renderBuffer.length > 0) {
                    feedToRenderer(renderBuffer.splice(0, renderBuffer.length));
                }
                if (isLast) {
                    var elapsed = ((Date.now() - startTime) / 1000).toFixed(1);
                    console.log("[OMM] 娴佸紡瀵煎叆瀹屾垚: " + processed + " 棰? 璺宠繃 " + skipped
                        + ", 鑰楁椂 " + elapsed + "s");
                    App.showToast("鉁?OMM 瀵煎叆瀹屾垚: " + processed + " 棰楀崼鏄?(鑰楁椂 " + elapsed + "s)", "success");
                    if (typeof App.updateConstellationList === "function") App.updateConstellationList();
                }
            }

            // 鈽?鍚姩娴佸紡澶勭悊 (棣栨寤惰繜 10ms 纭繚 UI 宸插搷搴?
            setTimeout(processNextChunk, 10);
        };

        reader.onerror = function () {
            App.showToast("鉂?鏂囦欢璇诲彇澶辫触", "error");
        };

        reader.readAsText(file);
        // 閲嶇疆 input锛屽厑璁搁噸澶嶅鍏ュ悓涓€鏂囦欢
        event.target.value = "";
    };

    /**
     * 閫氳繃鏂囨湰鍐呭瀵煎叆 OMM锛堢敤浜庡惎鍔ㄦ椂鑷姩鍔犺浇锛屾棤闇€鐢ㄦ埛閫夋嫨鏂囦欢锛?     * @param {string} text 鈥?OMM 鏂囦欢鐨勫叏閮ㄦ枃鏈唴瀹?     */
    App.importOmmText = function (text) {
        var lines = text.split(/\r?\n/);
        console.log("[OMM] 鏂囨湰瀵煎叆: " + (text.length / 1024 / 1024).toFixed(1) + " MB");

        var startTime = Date.now();

        // 鎵弿璁板綍杈圭晫
        var recordStarts = [];
        for (var i = 0; i < lines.length; i++) {
            if (lines[i].trim().indexOf("CCSDS_OMM_VERS") === 0) {
                recordStarts.push(i);
            }
        }

        var totalRecords = recordStarts.length;
        var processed = 0;
        var skipped = 0;
        var renderBuffer = [];

        console.log("[OMM] 扫描完成: " + totalRecords + " 条记录，开始流式解析");

        var parseIdx = 0;
        var PARSE_CHUNK = 1000;

        function processNextChunk() {
            if (parseIdx >= totalRecords) {
                flushRenderBuffer(true);
                lines = null;
                return;
            }

            var endIdx = Math.min(parseIdx + PARSE_CHUNK, totalRecords);
            var chunkTargets = [];

            for (var j = parseIdx; j < endIdx; j++) {
                try {
                    var result = parseOmmRecord(lines, recordStarts[j]);
                    if (result.fields && Object.keys(result.fields).length > 3) {
                        var target = ommToTarget(result.fields, j + 1);
                        chunkTargets.push(target);
                    } else {
                        skipped++;
                    }
                } catch (err) {
                    skipped++;
                }
            }
            processed += chunkTargets.length;

            // 涓婁紶鍚庣
            if (chunkTargets.length > 0) {
                uploadChunk(chunkTargets.slice());
            }

            // 累积渲染缓冲区
            for (var k = 0; k < chunkTargets.length; k++) {
                renderBuffer.push(chunkTargets[k]);
                if (renderBuffer.length >= RENDER_BATCH) {
                    feedToRenderer(renderBuffer.splice(0, RENDER_BATCH));
                }
            }
            chunkTargets = null;

            parseIdx = endIdx;

            if (parseIdx % 10000 === 0 || parseIdx >= totalRecords) {
                console.log("[OMM] 瑙ｆ瀽杩涘害: " + processed + "/" + totalRecords
                    + " (" + (processed / Math.max(totalRecords, 1) * 100).toFixed(0) + "%)");
            }

            setTimeout(processNextChunk, 0);
        }

        function flushRenderBuffer(isLast) {
            if (renderBuffer.length > 0) {
                feedToRenderer(renderBuffer.splice(0, renderBuffer.length));
            }
            if (isLast) {
                var elapsed = ((Date.now() - startTime) / 1000).toFixed(1);
                console.log("[OMM] 鑷姩瀵煎叆瀹屾垚: " + processed + " 棰? 璺宠繃 " + skipped
                    + ", 鑰楁椂 " + elapsed + "s");
                App.showToast("鉁?鍗槦鐩綍宸插姞杞? " + processed + " 棰?(鑰楁椂 " + elapsed + "s)", "success");
                if (typeof App.updateConstellationList === "function") App.updateConstellationList();
            }
        }

        setTimeout(processNextChunk, 10);
    };

})();





