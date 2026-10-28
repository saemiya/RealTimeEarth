"""按 include/LoadData.h 的 RadiationSourceDesc 布局生成模拟辐射源数据。"""

from __future__ import annotations

import argparse
import csv
import ctypes
from datetime import datetime, timezone
import json
import math
from pathlib import Path
import struct


SOURCE_COUNT = 32
MIN_RECORDS = 12
MAX_RECORDS = 30
RECORD_SIZE = 348
BASE_UTC = int(datetime(2026, 10, 28, tzinfo=timezone.utc).timestamp())
EARTH_RADIUS_KM = 6371.0088

# 起点和航向均为虚构演示值。舰船起点位于开放水域，其他载体选在全球不同地区。
CARRIER_GROUPS = (
    ("aircraft", "飞机", 60, 690, 10200, 2.0, (
        (-122.4, 37.8, 68), (-74.0, 40.7, 245), (-0.1, 51.5, 125), (10.0, 50.0, 285),
        (121.5, 31.2, 110), (139.7, 35.7, 238), (151.2, -33.8, 315), (77.2, 28.6, 170),
    )),
    ("ship", "舰船", 300, 30, 15, 3.0, (
        (-40.0, 35.0, 75), (-140.0, 20.0, 290), (75.0, -10.0, 42), (15.0, 35.5, 255),
        (115.0, 15.0, 190), (88.0, 12.0, 335), (155.0, -40.0, 50), (-70.0, 18.0, 115),
    )),
    ("uav", "无人机", 90, 135, 1500, 5.0, (
        (-116.0, 35.0, 60), (-96.0, 31.0, 140), (2.0, 47.0, 250), (28.0, -25.0, 35),
        (35.0, 30.0, 125), (72.0, 31.0, 300), (105.0, 34.0, 85), (117.0, -31.0, 215),
    )),
    ("helicopter", "直升机", 60, 220, 900, 4.0, (
        (-118.0, 34.0, 105), (-80.0, 26.0, 310), (-3.0, 54.0, 60), (8.0, 47.0, 195),
        (31.0, 30.0, 270), (100.0, 14.0, 40), (120.0, 23.0, 155), (145.0, -37.0, 325),
    )),
)


def source_count(source_index: int) -> int:
    """稳定地覆盖 12..30，使每次重新生成的记录数和偏移都可复现。"""
    return MIN_RECORDS + (source_index * 7) % (MAX_RECORDS - MIN_RECORDS + 1)


def destination(lon: float, lat: float, heading_deg: float, distance_km: float) -> tuple[float, float]:
    """沿球面大圆前进，避免直接叠加经纬度造成高纬度速度失真。"""
    latitude = math.radians(lat)
    longitude = math.radians(lon)
    bearing = math.radians(heading_deg)
    angular_distance = distance_km / EARTH_RADIUS_KM
    new_latitude = math.asin(math.sin(latitude) * math.cos(angular_distance) +
                             math.cos(latitude) * math.sin(angular_distance) * math.cos(bearing))
    new_longitude = longitude + math.atan2(
        math.sin(bearing) * math.sin(angular_distance) * math.cos(latitude),
        math.cos(angular_distance) - math.sin(latitude) * math.sin(new_latitude),
    )
    return ((math.degrees(new_longitude) + 180) % 360 - 180, math.degrees(new_latitude))


def trajectory(source_index: int, count: int):
    group_index, carrier_index = divmod(source_index - 1, 8)
    kind, name, interval, base_speed, base_altitude, turn_amplitude, starts = CARRIER_GROUPS[group_index]
    lon, lat, heading = starts[carrier_index]
    speed_base = base_speed * (0.92 + carrier_index * 0.023)
    for step in range(count):
        phase = step / max(1, count - 1)
        speed = speed_base * (1 + 0.035 * math.sin(phase * math.pi * 1.5 + source_index * 0.4))
        altitude = max(0, round(base_altitude * (1 + 0.025 * math.sin(phase * math.pi + source_index))))
        timestamp = BASE_UTC + source_index * 180 + step * interval
        yield lon, lat, speed, altitude, timestamp
        # 航向缓变且连续；舰船比飞机慢，采样间隔也更长。
        heading_now = heading + turn_amplitude * math.sin(phase * math.pi * 1.4 + source_index * 0.3)
        lon, lat = destination(lon, lat, heading_now, speed * interval / 3600)


class LocationInfo(ctypes.BigEndianStructure):
    _pack_ = 1
    _fields_ = [
        ("locationValidFlag", ctypes.c_uint8),
        ("locationType", ctypes.c_uint8),
        ("reserved0", ctypes.c_uint8 * 2),
        ("longitude", ctypes.c_int32),
        ("latitude", ctypes.c_int32),
        ("altitude", ctypes.c_uint32),
        ("locationError", ctypes.c_uint32 * 3),
        ("reserved1", ctypes.c_uint8 * 4),
    ]


class SignalQualityInfo(ctypes.BigEndianStructure):
    _pack_ = 1
    _fields_ = [
        ("azimuthRmsError", ctypes.c_uint32),
        ("elevationRmsError", ctypes.c_uint32),
        ("amplitudeRmsError", ctypes.c_uint32),
        ("rfRmsError", ctypes.c_uint32),
        ("priRmsError", ctypes.c_uint32),
        ("pulseWidthRmsError", ctypes.c_uint32),
        ("signalConfidence", ctypes.c_uint32),
    ]


class RadiationSourceDesc(ctypes.BigEndianStructure):
    _pack_ = 1
    _fields_ = [
        ("startCode", ctypes.c_uint16),
        ("radiationSourceIndex", ctypes.c_uint16),
        ("batchNumber", ctypes.c_uint32),
        ("firstInterceptTime", ctypes.c_uint32),
        ("latestInterceptTime", ctypes.c_uint32),
        ("processStartSecond", ctypes.c_uint16),
        ("processStartMs", ctypes.c_uint16),
        ("processEndSecond", ctypes.c_uint16),
        ("processEndMs", ctypes.c_uint16),
        ("interceptCount", ctypes.c_uint32),
        ("signalPower", ctypes.c_uint16),
        ("sourceFlag", ctypes.c_uint8),
        ("targetType", ctypes.c_uint8),
        ("rfType", ctypes.c_uint8),
        ("rfCount", ctypes.c_uint8),
        ("rfPulseCount", ctypes.c_uint16),
        ("rfNominal", ctypes.c_uint32),
        ("rfUpper", ctypes.c_uint32),
        ("rfLower", ctypes.c_uint32),
        ("rfValues", ctypes.c_uint32 * 8),
        ("priType", ctypes.c_uint8),
        ("priCount", ctypes.c_uint8),
        ("priPulseCount", ctypes.c_uint16),
        ("priNominal", ctypes.c_uint32),
        ("priUpper", ctypes.c_uint32),
        ("priLower", ctypes.c_uint32),
        ("priValues", ctypes.c_uint32 * 32),
        ("pwType", ctypes.c_uint8),
        ("pwCount", ctypes.c_uint8),
        ("pwPulseCount", ctypes.c_uint16),
        ("pwNominal", ctypes.c_uint32),
        ("pwUpper", ctypes.c_uint32),
        ("pwLower", ctypes.c_uint32),
        ("pwValues", ctypes.c_uint32 * 8),
        ("reserved2", ctypes.c_uint8),
        ("reserved3", ctypes.c_uint8),
        ("reserved4", ctypes.c_uint8 * 2),
        ("interceptPulseCount", ctypes.c_uint32),
        ("azimuth", ctypes.c_int16),
        ("elevation", ctypes.c_int16),
        ("locationInfo", LocationInfo),
        ("signalQuality", SignalQualityInfo),
        ("reserved5", ctypes.c_uint8 * 2),
        ("endCode", ctypes.c_uint16),
    ]


def check_layout() -> None:
    """关键偏移来自头文件及既有解析器，防止字段改动后继续输出旧协议。"""
    assert ctypes.sizeof(LocationInfo) == 32
    assert ctypes.sizeof(SignalQualityInfo) == 28
    assert ctypes.sizeof(RadiationSourceDesc) == RECORD_SIZE
    expected_offsets = {
        "rfNominal": 36,
        "rfValues": 48,
        "priNominal": 84,
        "priValues": 96,
        "pwNominal": 228,
        "pwValues": 240,
        "azimuth": 280,
        "elevation": 282,
        "locationInfo": 284,
        "signalQuality": 316,
        "endCode": 346,
    }
    for name, expected in expected_offsets.items():
        actual = getattr(RadiationSourceDesc, name).offset
        assert actual == expected, f"{name}: expected {expected}, got {actual}"


def source_baseline(source_index: int) -> tuple[int, int, int, int, int]:
    """返回协议整数单位：RF=0.1MHz，PW/PRI=ns，角度=0.1°。"""
    ordinal = source_index - 1
    return (
        (900 + 210 * ordinal) * 10,
        500 + 80 * ordinal,
        50_000 + 8_000 * ordinal,
        (10 + 10 * ordinal) * 10,
        (5 + ordinal) * 10,
    )


def make_record(source_index: int, observation: int, lon: float, lat: float,
                altitude: int, first_time: int) -> RadiationSourceDesc:
    rf_base, pw_base, pri_base, az_base, el_base = source_baseline(source_index)
    ordinal = source_index - 1

    # 同组信号参数有轻微测量波动，组间基准保持可辨识。
    rf = rf_base + (observation * 37 + ordinal * 11) % 21 - 10
    pw = pw_base + (observation * 17 + ordinal * 7) % 41 - 20
    pri = pri_base + (observation * 137 + ordinal * 61) % 401 - 200
    az = az_base + (observation * 19 + ordinal * 13) % 15 - 7
    el = el_base + (observation * 7 + ordinal * 3) % 5 - 2

    record = RadiationSourceDesc()
    record.startCode = 0x55AA
    record.radiationSourceIndex = source_index
    record.batchNumber = observation
    record.firstInterceptTime = first_time
    record.latestInterceptTime = first_time + 1
    record.processStartSecond = first_time & 0xFFFF
    record.processStartMs = 100
    record.processEndSecond = (first_time + 1) & 0xFFFF
    record.processEndMs = 200
    record.interceptCount = observation
    # signalPower 的负 dBm 编码在头文件中未定义，模拟数据置零。
    record.signalPower = 0
    record.sourceFlag = 0
    record.targetType = 0

    record.rfType = 0
    record.rfCount = 1
    record.rfPulseCount = 64
    record.rfNominal = rf_base
    record.rfUpper = rf_base + 10
    record.rfLower = rf_base - 10
    record.rfValues[0] = rf

    record.priType = 0
    record.priCount = 1
    record.priPulseCount = 64
    record.priNominal = pri_base
    record.priUpper = pri_base + 200
    record.priLower = pri_base - 200
    record.priValues[0] = pri

    record.pwType = 0
    record.pwCount = 1
    record.pwPulseCount = 64
    record.pwNominal = pw_base
    record.pwUpper = pw_base + 20
    record.pwLower = pw_base - 20
    record.pwValues[0] = pw

    record.interceptPulseCount = 64
    record.azimuth = az
    record.elevation = el
    # 位置直接使用载体轨迹点，保留连续运动，不加入随机散点噪声。
    record.locationInfo.locationValidFlag = 1
    record.locationInfo.locationType = 0
    record.locationInfo.longitude = round(lon * 1_000_000)
    record.locationInfo.latitude = round(lat * 1_000_000)
    record.locationInfo.altitude = altitude
    record.signalQuality.azimuthRmsError = 2
    record.signalQuality.elevationRmsError = 2
    record.signalQuality.amplitudeRmsError = 2
    record.signalQuality.rfRmsError = 5
    record.signalQuality.priRmsError = 100
    record.signalQuality.pulseWidthRmsError = 10
    record.signalQuality.signalConfidence = 90
    record.endCode = 0xAA55
    return record


def record_bytes(record: RadiationSourceDesc) -> bytes:
    return ctypes.string_at(ctypes.addressof(record), RECORD_SIZE)


def generate(binary_path: Path, csv_path: Path, manifest_path: Path) -> None:
    check_layout()
    assert SOURCE_COUNT == sum(len(group[-1]) for group in CARRIER_GROUPS)
    for path in (binary_path, csv_path, manifest_path):
        path.parent.mkdir(parents=True, exist_ok=True)
    binary_part = binary_path.with_name(binary_path.name + ".part")
    csv_part = csv_path.with_name(csv_path.name + ".part")
    manifest_part = manifest_path.with_name(manifest_path.name + ".part")
    try:
        sources = []
        record_cursor = 0
        with binary_part.open("wb") as binary_output, \
                csv_part.open("w", encoding="utf-8-sig", newline="") as csv_output:
            writer = csv.writer(csv_output)
            writer.writerow(("source_id", "carrier_type", "carrier_name", "observation", "RF_MHz",
                             "PW_ns", "PRI_ns", "DOA_azimuth_deg", "DOA_elevation_deg",
                             "longitude_deg", "latitude_deg", "altitude_m", "speed_kmh", "UTC_seconds"))
            for source_index in range(1, SOURCE_COUNT + 1):
                group_index, carrier_index = divmod(source_index - 1, 8)
                kind, kind_name, interval, base_speed, _, _, _ = CARRIER_GROUPS[group_index]
                name = f"{kind_name} {carrier_index + 1:02d}"
                count = source_count(source_index)
                samples = list(trajectory(source_index, count))
                for observation, (lon, lat, speed, altitude, timestamp) in enumerate(samples, start=1):
                    record = make_record(source_index, observation, lon, lat, altitude, timestamp)
                    binary_output.write(record_bytes(record))
                    writer.writerow((source_index, kind, name, observation,
                                     f"{record.rfValues[0] / 10:.1f}", record.pwValues[0],
                                     record.priValues[0], f"{record.azimuth / 10:.1f}",
                                     f"{record.elevation / 10:.1f}",
                                     f"{record.locationInfo.longitude / 1_000_000:.6f}",
                                     f"{record.locationInfo.latitude / 1_000_000:.6f}",
                                     record.locationInfo.altitude, f"{speed:.2f}", timestamp))
                longitudes = [point[0] for point in samples]
                latitudes = [point[1] for point in samples]
                rf, pw, pri, az, el = source_baseline(source_index)
                sources.append({
                    "id": source_index, "name": name, "carrierType": kind,
                    "count": count, "startRecord": record_cursor,
                    "centerLon": round((min(longitudes) + max(longitudes)) / 2, 6),
                    "centerLat": round((min(latitudes) + max(latitudes)) / 2, 6),
                    "lonRadius": round((max(longitudes) - min(longitudes)) / 2 + 0.02, 6),
                    "latRadius": round((max(latitudes) - min(latitudes)) / 2 + 0.02, 6),
                    "sampleIntervalSeconds": interval,
                    "speedKmh": round(base_speed * (0.92 + carrier_index * 0.023), 2),
                    "startTimeUtc": samples[0][4], "endTimeUtc": samples[-1][4],
                    "metrics": {"rfMHz": rf / 10, "pwNs": pw, "priUs": pri / 1000,
                                "doaAz": az / 10, "doaEl": el / 10},
                })
                record_cursor += count
        manifest = {
            "recordSize": RECORD_SIZE, "sourceCount": SOURCE_COUNT,
            "totalRecords": record_cursor, "syntheticLocations": True,
            "trajectoryModel": "smooth great-circle movement by carrier type",
            "sources": sources,
        }
        validate(binary_part, manifest)
        manifest_part.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        binary_part.replace(binary_path)
        csv_part.replace(csv_path)
        manifest_part.replace(manifest_path)
    finally:
        binary_part.unlink(missing_ok=True)
        csv_part.unlink(missing_ok=True)
        manifest_part.unlink(missing_ok=True)

    print(f"generated {SOURCE_COUNT} sources, {record_cursor} records")
    print(f"binary: {binary_path} ({binary_path.stat().st_size} bytes)")
    print(f"csv: {csv_path}")


def haversine_km(lon_a: float, lat_a: float, lon_b: float, lat_b: float) -> float:
    lat1, lat2 = math.radians(lat_a), math.radians(lat_b)
    delta_lat = lat2 - lat1
    delta_lon = math.radians(lon_b - lon_a)
    value = math.sin(delta_lat / 2) ** 2 + math.cos(lat1) * math.cos(lat2) * math.sin(delta_lon / 2) ** 2
    return 2 * EARTH_RADIUS_KM * math.asin(min(1, math.sqrt(value)))


def validate(binary_path: Path, manifest: dict) -> None:
    """逐条校验协议字段、连续时间和各类载体合理的相邻点速度。"""
    assert manifest["sourceCount"] == SOURCE_COUNT == len(manifest["sources"])
    assert binary_path.stat().st_size == manifest["totalRecords"] * RECORD_SIZE
    cursor = 0
    with binary_path.open("rb") as input_file:
        for source in manifest["sources"]:
            source_id, count = source["id"], source["count"]
            assert 1 <= source_id <= SOURCE_COUNT
            assert MIN_RECORDS <= count <= MAX_RECORDS
            assert source["startRecord"] == cursor
            previous = None
            rf_base, pw_base, pri_base, az_base, el_base = source_baseline(source_id)
            for observation in range(1, count + 1):
                record = input_file.read(RECORD_SIZE)
                assert len(record) == RECORD_SIZE
                start, actual_id = struct.unpack_from(">HH", record, 0)
                batch, timestamp = struct.unpack_from(">II", record, 4)
                rf_nominal, rf_upper, rf_lower, rf_value = struct.unpack_from(">IIII", record, 36)
                pri_nominal, pri_upper, pri_lower, pri_value = struct.unpack_from(">IIII", record, 84)
                pw_nominal, pw_upper, pw_lower, pw_value = struct.unpack_from(">IIII", record, 228)
                azimuth, elevation = struct.unpack_from(">hh", record, 280)
                lon_raw, lat_raw, altitude = struct.unpack_from(">iiI", record, 288)
                lon, lat = lon_raw / 1_000_000, lat_raw / 1_000_000
                assert (start, actual_id, batch) == (0x55AA, source_id, observation)
                assert struct.unpack_from(">H", record, 346)[0] == 0xAA55
                assert (rf_nominal, pw_nominal, pri_nominal) == (rf_base, pw_base, pri_base)
                assert rf_lower <= rf_value <= rf_upper
                assert pri_lower <= pri_value <= pri_upper
                assert pw_lower <= pw_value <= pw_upper
                assert az_base - 7 <= azimuth <= az_base + 7
                assert el_base - 2 <= elevation <= el_base + 2
                assert record[284] == 1 and altitude >= 0
                assert abs(lon - source["centerLon"]) <= source["lonRadius"]
                assert abs(lat - source["centerLat"]) <= source["latRadius"]
                if previous:
                    previous_lon, previous_lat, previous_time = previous
                    delta_seconds = timestamp - previous_time
                    assert delta_seconds == source["sampleIntervalSeconds"]
                    speed = haversine_km(previous_lon, previous_lat, lon, lat) * 3600 / delta_seconds
                    assert source["speedKmh"] * 0.9 <= speed <= source["speedKmh"] * 1.1
                previous = lon, lat, timestamp
            cursor += count
        assert input_file.read(1) == b""
    assert cursor == manifest["totalRecords"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument("--binary", type=Path, default=root / "data" / "radiation_sources_desc.bin")
    parser.add_argument("--csv", type=Path, default=root / "data" / "radiation_sources.csv")
    parser.add_argument("--manifest", type=Path, default=root / "data" / "radiation_sources_manifest.json")
    arguments = parser.parse_args()
    generate(arguments.binary, arguments.csv, arguments.manifest)
