"""生成东南亚海域密集分布的模拟 RadiationSourceDesc 点位文件。"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import json
import math
from pathlib import Path
import random

from generate_radiation_sources import (
    RadiationSourceDesc, check_layout, haversine_km, record_bytes,
)


BASE_TIME = int(datetime(2026, 10, 28, tzinfo=timezone.utc).timestamp())
RECORD_SIZE = 348
SEED = 20261028


@dataclass(frozen=True)
class Group:
    id: int
    carrier: str
    count: int
    route: tuple[tuple[float, float], ...]
    speed_kmh: float
    altitude_m: int
    jitter_km: float


GROUPS = (
    # 绿色系密集航路：多个独立源分别沿海峡、海岸与外海移动。
    Group(3, "ship", 820, ((103.8, 1.2), (107, 4), (110, 8), (112.5, 12), (114.5, 18)), 32, 12, 2.2),
    Group(8, "ship", 780, ((110.5, 19), (113, 15), (116, 10), (118, 5), (120, 1)), 30, 10, 2.4),
    Group(13, "ship", 730, ((103.7, 1.3), (109, 2), (114, 4), (118, 8), (121, 13)), 28, 8, 2.0),
    Group(19, "ship", 680, ((105, 10), (107, 13), (109, 16), (110.5, 19), (113, 21)), 24, 10, 1.7),
    Group(22, "ship", 630, ((118, 22), (120, 18), (121, 15), (122, 12), (124, 9)), 31, 12, 1.8),
    Group(27, "ship", 580, ((117.5, 8), (118, 11), (119, 14), (120, 17), (121, 20)), 26, 9, 2.0),
    Group(35, "ship", 530, ((114, 4), (117, 6), (120, 8), (123, 10), (125, 14)), 34, 11, 2.1),
    Group(40, "ship", 500, ((107, -6), (111, -4), (115, -2), (119, 0), (123, 3)), 27, 8, 2.2),
    Group(48, "ship", 470, ((118, 5), (122, 4), (126, 5), (128, 9), (127, 14)), 29, 10, 2.3),
    Group(56, "ship", 440, ((97, 12), (100, 8), (101.5, 4), (103.8, 1.2)), 25, 8, 1.8),
    Group(61, "ship", 410, ((108, 12), (112, 11), (117, 12), (121, 14)), 30, 9, 2.0),
    Group(32, "ship", 350, ((103.2, 1.2), (103.9, 1), (104.4, 1.5), (103.7, 2), (103.2, 1.2)), 8, 8, 2.5),
    Group(43, "ship", 340, ((109, 18), (110, 19), (111, 18.8), (110.5, 17.5), (109, 18)), 8, 8, 2.6),
    Group(53, "ship", 330, ((119, 13), (121, 14), (122, 12), (120, 11), (119, 13)), 9, 8, 3.0),
    Group(64, "ship", 320, ((115, 5), (117, 6), (118, 4), (116, 3), (115, 5)), 9, 8, 2.8),
    # 蓝色系与橙色系较稀疏的航空、无人机观测，形成截图中的点位层次。
    Group(4, "aircraft", 270, ((122, 13), (124, 11), (127, 8), (130, 5)), 540, 8600, 4.5),
    Group(10, "uav", 240, ((116, 6), (119, 4), (122, 2), (124, -1)), 155, 1800, 3.5),
    Group(20, "aircraft", 220, ((104, 12), (108, 8), (113, 6), (118, 3)), 620, 10200, 4.8),
    Group(33, "uav", 200, ((121, 21), (123, 17), (125, 13)), 170, 2400, 3.0),
    Group(2, "helicopter", 230, ((107, 16), (111, 14), (115, 11), (119, 8)), 210, 900, 3.0),
    Group(7, "helicopter", 210, ((103, 4), (106, 7), (108, 11), (109, 15)), 195, 1100, 3.1),
    Group(12, "uav", 180, ((124, 6), (127, 3), (129, -2)), 145, 1600, 3.8),
)


def route_segments(route: tuple[tuple[float, float], ...]) -> tuple[list[float], float]:
    distances = [0.0]
    for start, end in zip(route, route[1:]):
        distances.append(distances[-1] + haversine_km(*start, *end))
    return distances, distances[-1]


def interpolate(route: tuple[tuple[float, float], ...], distances: list[float], progress: float) -> tuple[float, float]:
    distance = progress * distances[-1]
    for index in range(len(distances) - 1):
        if distance <= distances[index + 1] or index == len(distances) - 2:
            length = distances[index + 1] - distances[index]
            fraction = (distance - distances[index]) / length if length else 0
            start, end = route[index], route[index + 1]
            return (start[0] + (end[0] - start[0]) * fraction,
                    start[1] + (end[1] - start[1]) * fraction)
    raise AssertionError("route interpolation failed")


def points_for_group(group: Group, rng: random.Random):
    distances, total_km = route_segments(group.route)
    anchors = [distance / total_km for distance in distances]
    progress = [0.0, 1.0]
    # 基础均匀采样保持连贯航迹，港口及转向处叠加停留密集区。
    for index in range(1, group.count - 1):
        if index % 4 == 0:
            fraction = rng.gauss(rng.choice(anchors), 0.015)
        else:
            fraction = index / (group.count - 1)
        progress.append(max(0.0, min(1.0, fraction)))
    progress.sort()
    interval = max(30, round(total_km / group.speed_kmh * 3600 / (group.count - 1)))
    for observation, fraction in enumerate(progress, 1):
        lon, lat = interpolate(group.route, distances, fraction)
        # 小尺度位置误差让点群具有宽度；所有位置仍属合成演示数据。
        spread_km = group.jitter_km * (9 if rng.random() < 0.25 else 2.5)
        lat += rng.gauss(0, spread_km / 111.0)
        lon += rng.gauss(0, spread_km / (111.0 * max(0.2, math.cos(math.radians(lat)))))
        yield observation, lon, lat, BASE_TIME + group.id * 10000 + observation * interval, interval


def bearing_degrees(start: tuple[float, float], end: tuple[float, float]) -> float:
    east = (end[0] - start[0]) * math.cos(math.radians(start[1]))
    north = end[1] - start[1]
    return (math.degrees(math.atan2(east, north)) + 360) % 360


def create_record(group: Group, observation: int, lon: float, lat: float,
                  timestamp: int, heading: float, rng: random.Random) -> RadiationSourceDesc:
    record = RadiationSourceDesc()
    record.startCode = 0x55AA
    record.endCode = 0xAA55
    record.radiationSourceIndex = group.id
    record.batchNumber = observation
    record.firstInterceptTime = timestamp
    record.latestInterceptTime = timestamp + 1
    record.processStartSecond = timestamp & 0xFFFF
    record.processEndSecond = (timestamp + 1) & 0xFFFF
    record.processStartMs = 100
    record.processEndMs = 200
    record.interceptCount = observation
    record.rfType = record.priType = record.pwType = 0
    record.rfCount = record.priCount = record.pwCount = 1
    record.rfPulseCount = record.priPulseCount = record.pwPulseCount = 64
    rf = (760 + group.id * 157) * 10  # 0.1 MHz
    pw = 500 + group.id * 47          # ns
    pri = 45_000 + group.id * 3200    # ns
    record.rfNominal, record.rfLower, record.rfUpper = rf, rf - 30, rf + 30
    record.priNominal, record.priLower, record.priUpper = pri, pri - 500, pri + 500
    record.pwNominal, record.pwLower, record.pwUpper = pw, pw - 30, pw + 30
    record.rfValues[0] = rf + rng.randint(-20, 20)
    record.priValues[0] = pri + rng.randint(-350, 350)
    record.pwValues[0] = pw + rng.randint(-20, 20)
    record.interceptPulseCount = 64
    record.azimuth = round(((heading + group.id * 5.1) % 360) * 10)
    record.elevation = 50 if group.carrier == "ship" else 120
    record.locationInfo.locationValidFlag = 1
    record.locationInfo.locationType = 0
    record.locationInfo.longitude = round(lon * 1_000_000)
    record.locationInfo.latitude = round(lat * 1_000_000)
    record.locationInfo.altitude = group.altitude_m
    record.locationInfo.locationError[0] = round(group.jitter_km * 1000)
    record.locationInfo.locationError[1] = round(group.jitter_km * 1000)
    record.signalQuality.azimuthRmsError = 2
    record.signalQuality.elevationRmsError = 2
    record.signalQuality.amplitudeRmsError = 2
    record.signalQuality.rfRmsError = 5
    record.signalQuality.priRmsError = 100
    record.signalQuality.pulseWidthRmsError = 10
    record.signalQuality.signalConfidence = 92
    return record


def preview(path: Path, tracks: list[tuple[Group, list[tuple[float, float]]]]) -> None:
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        print("Pillow 未安装，已生成二进制数据，跳过 PNG 预览")
        return
    width, height = 1200, 1100
    bounds = (96.0, -10.0, 132.0, 24.0)
    image = Image.new("RGB", (width, height), "#061221")
    draw = ImageDraw.Draw(image)
    def xy(lon: float, lat: float) -> tuple[int, int]:
        return (round((lon - bounds[0]) / (bounds[2] - bounds[0]) * width),
                round((bounds[3] - lat) / (bounds[3] - bounds[1]) * height))
    for lon in range(100, 133, 5):
        x, _ = xy(lon, 0)
        draw.line((x, 0, x, height), fill="#183148", width=1)
    for lat in range(-10, 25, 5):
        _, y = xy(100, lat)
        draw.line((0, y, width, y), fill="#183148", width=1)
    colors = {3: "#06d6a0", 8: "#a7c957", 13: "#80ed99", 4: "#4cc9f0", 10: "#7aa2ff",
              2: "#ffd166", 7: "#f4a261", 12: "#ffb703"}
    for group, track in tracks:
        hue = (group.id * 137.508) % 360
        if group.id in colors:
            color = colors[group.id]
        else:
            import colorsys
            red, green, blue = colorsys.hls_to_rgb(hue / 360, 0.68, 0.8)
            color = tuple(round(value * 255) for value in (red, green, blue))
        for lon, lat in track:
            x, y = xy(lon, lat)
            radius = 2 if group.carrier == "ship" else 3
            draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=color)
    draw.rectangle((0, 0, width - 1, height - 1), outline="#405974", width=2)
    font = ImageFont.load_default()
    draw.text((20, 18), "SYNTHETIC RADIATION SOURCES  |  96-132 E, 10 S-24 N", fill="#c7e1f5", font=font)
    image.save(path)


def generate(binary_path: Path, manifest_path: Path, preview_path: Path) -> None:
    check_layout()
    assert len(GROUPS) <= 64 and max(group.count for group in GROUPS) <= 3000
    for target in (binary_path, manifest_path, preview_path):
        target.parent.mkdir(parents=True, exist_ok=True)
    rng = random.Random(SEED)
    sources = []
    tracks = []
    cursor = 0
    with binary_path.open("wb") as output:
        for group in GROUPS:
            samples = list(points_for_group(group, rng))
            positions = [(lon, lat) for _, lon, lat, _, _ in samples]
            route_heading = bearing_degrees(group.route[0], group.route[-1])
            for observation, lon, lat, timestamp, _ in samples:
                record = create_record(group, observation, lon, lat, timestamp, route_heading, rng)
                output.write(record_bytes(record))
            tracks.append((group, positions))
            sources.append({
                "id": group.id, "name": f"模拟{group.carrier} {group.id:02d}", "carrierType": group.carrier,
                "count": group.count, "startRecord": cursor,
                "centerLon": round(sum(lon for lon, _ in positions) / group.count, 6),
                "centerLat": round(sum(lat for _, lat in positions) / group.count, 6),
                "sampleIntervalSeconds": samples[0][4],
                "rfMHz": (760 + group.id * 157), "pwNs": 500 + group.id * 47,
                "priNs": 45_000 + group.id * 3200,
                "startTimeUtc": samples[0][3], "endTimeUtc": samples[-1][3],
            })
            cursor += group.count
    manifest = {"recordSize": RECORD_SIZE, "sourceCount": len(GROUPS), "totalRecords": cursor,
                "syntheticLocations": True, "region": "Southeast Asia maritime demonstration",
                "sources": sources}
    assert binary_path.stat().st_size == cursor * RECORD_SIZE
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    preview(preview_path, tracks)
    print(f"生成 {len(GROUPS)} 组 / {cursor:,} 条记录：{binary_path}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=root / "data" / "radiation_sources_maritime.bin")
    parser.add_argument("--manifest", type=Path, default=root / "data" / "radiation_sources_maritime_manifest.json")
    parser.add_argument("--preview", type=Path, default=root / "data" / "radiation_sources_maritime_preview.png")
    options = parser.parse_args()
    generate(options.binary, options.manifest, options.preview)
