"""生成中国境内 16 组模拟 RadiationSourceDesc，参数对应现有数据库演示特征。"""

from __future__ import annotations

import argparse
from bisect import bisect_left
import csv
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path

from generate_radiation_sources import (
    RECORD_SIZE,
    RadiationSourceDesc,
    check_layout,
    haversine_km,
    make_record,
    record_bytes,
    source_baseline,
)


BASE_UTC = int(datetime(2026, 10, 29, 4, 0, tzinfo=timezone.utc).timestamp())

# 航点和速度均为虚构演示值。舰船位于渤海；卫星位置是中国上空的星下点。
# bounds=(west,south,east,north) 只用于防止生成轨迹意外走出规划区域。
# 每组依次为区域、速度(km/h)、高度(m)、航点(lon, lat)、允许范围。
SOURCE_PLANS = (
    ("河北", 650, 9200, ((114.5, 39.7), (115.5, 39.2), (116.4, 39.8), (117.2, 39.0), (116.5, 38.3), (115.6, 38.9)), (113, 37, 119, 41)),
    ("陕西", 700, 8500, ((108.7, 34.0), (109.8, 34.4), (110.7, 33.9), (111.5, 34.5), (112.3, 33.8)), (107, 32.5, 113, 35.5)),
    ("渤海周边", 560, 7300, ((119.1, 38.7), (118.3, 39.1), (119.0, 39.5), (119.9, 39.1), (119.4, 38.4), (118.7, 38.6)), (116, 37.5, 120, 41)),
    ("四川", 620, 9800, ((103.5, 30.5), (104.4, 31.2), (105.3, 30.6), (106.3, 31.3), (106.0, 30.2)), (102, 29.5, 108, 32)),
    ("天津周边", 180, 900, ((117.7, 39.0), (118.1, 39.2), (118.4, 38.9), (118.0, 38.6), (117.6, 38.9)), (116, 38, 120, 40)),
    ("新疆", 160, 4800, ((86.0, 42.7), (87.0, 42.4), (87.5, 43.0), (88.0, 42.5), (87.2, 42.1)), (84.5, 41, 89, 44)),
    ("甘肃", 120, 1800, ((103.7, 35.5), (104.3, 35.8), (104.8, 35.4), (104.2, 35.1), (103.7, 35.5)), (102, 34, 106, 37)),
    ("渤海", 28, 5, ((119.25, 38.45), (119.5, 38.55), (119.7, 38.45), (119.6, 38.25), (119.3, 38.3)), (118, 37, 121, 40)),
    ("渤海", 25, 5, ((119.85, 38.95), (119.7, 38.75), (119.45, 38.7), (119.3, 38.9), (119.55, 39.1)), (118, 37, 121, 40)),
    ("渤海", 22, 5, ((119.5, 37.95), (119.7, 38.1), (119.8, 37.85), (119.55, 37.75), (119.35, 37.9)), (118, 37, 121, 40)),
    ("渤海", 12, 2, ((119.0, 38.2), (119.15, 38.3), (119.3, 38.2), (119.1, 38.1), (118.95, 38.25)), (118, 37, 121, 40)),
    ("河南", 35, 220, ((112.5, 32.3), (112.8, 32.4), (113.0, 32.1), (112.75, 31.9), (112.4, 32.2)), (111, 31, 114, 34)),
    ("河北", 0, 180, ((115.7, 39.0),), (114, 38, 117, 40)),
    ("辽宁沿海", 0, 35, ((120.8, 39.0),), (119, 38, 122, 40)),
    ("陕西", 25, 600, ((106.9, 34.3), (107.15, 34.4), (107.3, 34.15), (107.1, 34.0), (106.85, 34.2)), (105, 33, 108, 36)),
    ("中国上空", 26000, 550000, ((99.0, 32.0), (103.0, 31.6), (107.0, 31.0), (111.0, 30.5), (115.0, 30.0), (117.0, 29.6)), (98, 29, 119, 34)),
)


def source_count(source_id: int) -> int:
    """移动载体增加采样密度，以便多次转向在地球上清晰可见。"""
    return 24 if source_id in (13, 14) else 44 + (source_id * 7) % 13


def read_device_names(image_manifest: Path) -> dict[int, dict[str, str]]:
    """从现有图片清单取得 1–16 号设备名称和演示类别。"""
    with image_manifest.open("r", encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    devices = {int(row["radiationSourceIndex"]): row for row in rows}
    if set(devices) != set(range(1, 17)):
        raise ValueError("数据库图片清单应包含 1–16 号设备")
    return devices


def smooth_route(waypoints: tuple[tuple[float, float], ...]) -> list[tuple[float, float]]:
    """用 Catmull–Rom 曲线平滑航点转角，保留原始航点的路线形态。"""
    if len(waypoints) == 1:
        return list(waypoints)
    dense = []
    for segment in range(len(waypoints) - 1):
        p0 = waypoints[max(0, segment - 1)]
        p1 = waypoints[segment]
        p2 = waypoints[segment + 1]
        p3 = waypoints[min(len(waypoints) - 1, segment + 2)]
        for step in range(64):
            t = step / 64
            coords = tuple(0.5 * (2 * p1[axis] + (-p0[axis] + p2[axis]) * t
                                  + (2 * p0[axis] - 5 * p1[axis] + 4 * p2[axis] - p3[axis]) * t * t
                                  + (-p0[axis] + 3 * p1[axis] - 3 * p2[axis] + p3[axis]) * t * t * t)
                           for axis in (0, 1))
            dense.append(coords)
    dense.append(waypoints[-1])
    return dense


def evenly_spaced_route(route: list[tuple[float, float]], count: int) -> tuple[list[tuple[float, float]], float]:
    """沿曲线按地表距离等距取样，避免航点附近出现不真实的速度突变。"""
    if len(route) == 1:
        return [route[0]] * count, 0.0
    distance = [0.0]
    for previous, current in zip(route, route[1:]):
        distance.append(distance[-1] + haversine_km(*previous, *current))
    total = distance[-1]
    samples = [route[0]]
    for step in range(1, count - 1):
        target = total * step / (count - 1)
        right = bisect_left(distance, target)
        fraction = (target - distance[right - 1]) / (distance[right] - distance[right - 1])
        samples.append(tuple(route[right - 1][axis] + fraction * (route[right][axis] - route[right - 1][axis])
                             for axis in (0, 1)))
    samples.append(route[-1])
    return samples, total


def samples_for_source(source_id: int) -> tuple[list[tuple[float, float, int, int]], int, float]:
    """生成多航点轨迹和由航程、载体速度推算的等间隔 TOA。"""
    _, speed, altitude, waypoints, bounds = SOURCE_PLANS[source_id - 1]
    positions, route_km = evenly_spaced_route(smooth_route(waypoints), source_count(source_id))
    interval = max(1, round(route_km * 3600 / (speed * (len(positions) - 1)))) if speed else 120
    west, south, east, north = bounds
    samples = []
    for step, (lon, lat) in enumerate(positions):
        if not (west <= lon <= east and south <= lat <= north):
            raise ValueError(f"第 {source_id} 组轨迹越出规划区域: {lon:.5f}, {lat:.5f}")
        samples.append((lon, lat, altitude, BASE_UTC + source_id * 300 + step * interval))
    return samples, interval, route_km


def validate(binary_path: Path, sources: list[dict]) -> None:
    """按协议重新解析输出，检查 348 字节布局、组号、位置、时间和模拟速度。"""
    check_layout()
    assert len(sources) == 16
    assert binary_path.stat().st_size == sum(item["count"] for item in sources) * RECORD_SIZE
    with binary_path.open("rb") as stream:
        for item in sources:
            previous = None
            for observation in range(1, item["count"] + 1):
                blob = stream.read(RECORD_SIZE)
                assert len(blob) == RECORD_SIZE
                record = RadiationSourceDesc.from_buffer_copy(blob)
                assert (record.startCode, record.endCode) == (0x55AA, 0xAA55)
                assert (record.radiationSourceIndex, record.batchNumber) == (item["id"], observation)
                assert record.locationInfo.locationValidFlag == 1
                rf, pw, pri, az, el = source_baseline(item["id"])
                assert (record.rfNominal, record.pwNominal, record.priNominal) == (rf, pw, pri)
                assert abs(record.azimuth - az) <= 7 and abs(record.elevation - el) <= 2
                lon, lat = record.locationInfo.longitude / 1e6, record.locationInfo.latitude / 1e6
                west, south, east, north = item["bounds"]
                assert west <= lon <= east and south <= lat <= north
                if previous:
                    old_lon, old_lat, old_time = previous
                    elapsed = record.firstInterceptTime - old_time
                    assert elapsed == item["sampleIntervalSeconds"]
                    actual_speed = haversine_km(old_lon, old_lat, lon, lat) * 3600 / elapsed
                    expected_speed = item["speedKmh"]
                    if expected_speed == 0:
                        assert actual_speed <= 0.01
                    else:
                        assert 0.9 * expected_speed <= actual_speed <= 1.1 * expected_speed
                previous = lon, lat, record.firstInterceptTime
        assert stream.read(1) == b""


def generate(binary_path: Path, csv_path: Path, manifest_path: Path, image_manifest: Path) -> None:
    """生成可直接由“读取数据”加载的独立二进制文件、逐条 CSV 和组清单。"""
    check_layout()
    devices = read_device_names(image_manifest)
    for path in (binary_path, csv_path, manifest_path):
        path.parent.mkdir(parents=True, exist_ok=True)
    binary_part = binary_path.with_name(binary_path.name + ".part")
    csv_part = csv_path.with_name(csv_path.name + ".part")
    try:
        sources = []
        record_cursor = 0
        with binary_part.open("wb") as binary, csv_part.open("w", encoding="utf-8-sig", newline="") as readable:
            writer = csv.writer(readable)
            writer.writerow(("source_id", "device_name", "device_category", "region", "observation",
                             "RF_MHz", "PW_ns", "PRI_ns", "DOA_azimuth_deg", "DOA_elevation_deg",
                             "longitude_deg", "latitude_deg", "altitude_m", "UTC_seconds"))
            for source_id, plan in enumerate(SOURCE_PLANS, start=1):
                region, speed, _, waypoints, bounds = plan
                device = devices[source_id]
                points, interval, route_km = samples_for_source(source_id)
                for observation, (lon, lat, altitude, timestamp) in enumerate(points, start=1):
                    record = make_record(source_id, observation, lon, lat, altitude, timestamp)
                    binary.write(record_bytes(record))
                    writer.writerow((source_id, device["deviceNameZh"], device["deviceCategory"],
                                     region, observation, record.rfValues[0] / 10, record.pwValues[0],
                                     record.priValues[0], record.azimuth / 10, record.elevation / 10,
                                     record.locationInfo.longitude / 1e6, record.locationInfo.latitude / 1e6,
                                     altitude, timestamp))
                rf, pw, pri, az, el = source_baseline(source_id)
                sources.append({
                    "id": source_id, "deviceName": device["deviceNameZh"],
                    "deviceCategory": device["deviceCategory"], "region": region,
                    "count": len(points), "startRecord": record_cursor,
                    "sampleIntervalSeconds": interval, "speedKmh": speed,
                    "routeDistanceKm": round(route_km, 2),
                    "waypoints": waypoints,
                    "startTimeUtc": points[0][3], "endTimeUtc": points[-1][3],
                    "bounds": bounds,
                    "startLon": round(points[0][0], 6), "startLat": round(points[0][1], 6),
                    "endLon": round(points[-1][0], 6), "endLat": round(points[-1][1], 6),
                    "metrics": {"rfMHz": rf / 10, "pwNs": pw, "priNs": pri,
                                "doaAzDeg": az / 10, "doaElDeg": el / 10},
                })
                record_cursor += len(points)
        validate(binary_part, sources)
        sha256 = hashlib.sha256(binary_part.read_bytes()).hexdigest()
        manifest = {"recordSize": RECORD_SIZE, "sourceCount": len(sources),
                    "totalRecords": record_cursor, "sha256": sha256,
                    "synthetic": True, "trajectoryModel": "multi-waypoint Catmull-Rom curve, equal-distance samples",
                    "featureReference": "realtime_gis_map 1–16 演示特征",
                    "sources": sources}
        manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        binary_part.replace(binary_path)
        csv_part.replace(csv_path)
    finally:
        binary_part.unlink(missing_ok=True)
        csv_part.unlink(missing_ok=True)
    print(f"generated {len(sources)} sources, {record_cursor} records, SHA-256 {sha256}")
    print(f"binary: {binary_path} ({binary_path.stat().st_size} bytes)")
    print(f"csv: {csv_path}")
    print(f"manifest: {manifest_path}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=root / "data" / "radiation_sources_china_16.bin")
    parser.add_argument("--csv", type=Path, default=root / "data" / "radiation_sources_china_16.csv")
    parser.add_argument("--manifest", type=Path, default=root / "data" / "radiation_sources_china_16_manifest.json")
    parser.add_argument("--images", type=Path, default=root / "data" / "radiation_source_images" / "manifest.csv")
    args = parser.parse_args()
    generate(args.binary, args.csv, args.manifest, args.images)
