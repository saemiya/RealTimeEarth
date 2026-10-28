"""将 16 张设备示意图和模拟 RadiationSourceDesc 特征导入 MySQL，并按参数检索图片。"""

from __future__ import annotations

import argparse
import csv
from dataclasses import dataclass, field
from decimal import Decimal
import hashlib
import math
from pathlib import Path
import shutil
import struct
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
IMAGE_DIR = ROOT / "data" / "radiation_source_images"
DEFAULT_BINARY = ROOT / "data" / "radiation_sources_desc.bin"
MYSQL_WINDOWS = Path(r"C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql.exe")
RECORD_SIZE = 348


@dataclass
class FeatureSamples:
    rf_tenth_mhz: list[int] = field(default_factory=list)
    pw_ns: list[int] = field(default_factory=list)
    pri_ns: list[int] = field(default_factory=list)
    az_tenth_deg: list[int] = field(default_factory=list)
    el_tenth_deg: list[int] = field(default_factory=list)


def sql_text(value: str) -> str:
    """以十六进制 UTF-8 字面量传入文字，文件名不会被解释为 SQL。"""
    return "CONVERT(0x" + value.encode("utf-8").hex() + " USING utf8mb4)"


def decimal_tenths(value: int) -> str:
    return str(Decimal(value) / 10)


def read_manifest(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    ids = [int(row["radiationSourceIndex"]) for row in rows]
    if ids != list(range(1, 17)):
        raise ValueError("图片清单必须按 1–16 号辐射源排列且不重复")
    for row in rows:
        image_path = IMAGE_DIR / row["imageFile"]
        if image_path.parent != IMAGE_DIR or not image_path.is_file():
            raise ValueError("图片不存在或路径不安全：" + row["imageFile"])
        if row["mimeType"] != "image/png" or image_path.read_bytes()[:8] != b"\x89PNG\r\n\x1a\n":
            raise ValueError("图片不是 PNG：" + row["imageFile"])
    return rows


def read_features(path: Path, wanted_ids: set[int]) -> tuple[dict[int, FeatureSamples], str]:
    data = path.read_bytes()
    if not data or len(data) % RECORD_SIZE:
        raise ValueError("辐射源文件长度必须为 348 字节的整数倍")
    samples = {source_id: FeatureSamples() for source_id in wanted_ids}
    for offset in range(0, len(data), RECORD_SIZE):
        if struct.unpack_from(">H", data, offset)[0] != 0x55AA or \
                struct.unpack_from(">H", data, offset + 346)[0] != 0xAA55:
            raise ValueError(f"第 {offset // RECORD_SIZE + 1} 条记录的起止码无效")
        source_id = struct.unpack_from(">H", data, offset + 2)[0]
        if source_id not in samples:
            continue
        item = samples[source_id]
        # 同时收集标称值和单次测量值，查询两种字段都能命中同一演示特征。
        item.rf_tenth_mhz.extend(struct.unpack_from(">I", data, offset + position)[0]
                                 for position in (36, 48))
        item.pri_ns.extend(struct.unpack_from(">I", data, offset + position)[0]
                           for position in (84, 96))
        item.pw_ns.extend(struct.unpack_from(">I", data, offset + position)[0]
                          for position in (228, 240))
        item.az_tenth_deg.append(struct.unpack_from(">h", data, offset + 280)[0])
        item.el_tenth_deg.append(struct.unpack_from(">h", data, offset + 282)[0])
    missing = sorted(source_id for source_id, item in samples.items() if not item.rf_tenth_mhz)
    if missing:
        raise ValueError("辐射源文件中缺少图片对应的编号：" + ", ".join(map(str, missing)))
    return samples, hashlib.sha256(data).hexdigest()


def angle_delta(a: float, b: float) -> float:
    return abs((a - b + 180) % 360 - 180)


def record_query_values(path: Path, index: int) -> tuple[int, str, str, str, str, str]:
    if index < 0:
        raise ValueError("记录序号不能为负数")
    with path.open("rb") as stream:
        stream.seek(index * RECORD_SIZE)
        record = stream.read(RECORD_SIZE)
    if len(record) != RECORD_SIZE or struct.unpack_from(">H", record, 0)[0] != 0x55AA or \
            struct.unpack_from(">H", record, 346)[0] != 0xAA55:
        raise ValueError("指定位置不是有效的 RadiationSourceDesc 记录")
    source_id = struct.unpack_from(">H", record, 2)[0]
    return (source_id,
            decimal_tenths(struct.unpack_from(">I", record, 48)[0]),
            str(struct.unpack_from(">I", record, 240)[0]),
            str(struct.unpack_from(">I", record, 96)[0]),
            decimal_tenths(struct.unpack_from(">h", record, 280)[0]),
            decimal_tenths(struct.unpack_from(">h", record, 282)[0]))


def profile_values(item: FeatureSamples) -> list[str]:
    azimuths = [angle / 10 for angle in item.az_tenth_deg]
    east = sum(math.sin(math.radians(angle)) for angle in azimuths)
    north = sum(math.cos(math.radians(angle)) for angle in azimuths)
    az_center = math.degrees(math.atan2(east, north)) % 360
    az_tolerance = min(180, max(angle_delta(angle, az_center) for angle in azimuths) + 2)
    return [
        decimal_tenths(min(item.rf_tenth_mhz) - 20),
        decimal_tenths(max(item.rf_tenth_mhz) + 20),
        str(max(0, min(item.pw_ns) - 20)), str(max(item.pw_ns) + 20),
        str(max(0, min(item.pri_ns) - 500)), str(max(item.pri_ns) + 500),
        f"{az_center:.2f}", f"{az_tolerance:.2f}",
        decimal_tenths(min(item.el_tenth_deg) - 15),
        decimal_tenths(max(item.el_tenth_deg) + 15),
        str(len(item.az_tenth_deg)),
    ]


def mysql_args(args: argparse.Namespace) -> list[str]:
    client = args.mysql_bin or shutil.which("mysql") or str(MYSQL_WINDOWS)
    if not Path(client).is_file():
        raise FileNotFoundError("未找到 mysql 客户端，请传入 --mysql-bin")
    command = [client]
    if args.defaults_extra_file:
        command.append("--defaults-extra-file=" + str(Path(args.defaults_extra_file).resolve()))
    if args.login_path:
        command.append("--login-path=" + args.login_path)
    command.extend(("--host=" + args.host, "--port=" + str(args.port),
                    "--database=realtime_gis_map", "--default-character-set=utf8mb4",
                    "--max-allowed-packet=64M", "--batch", "--raw", "--skip-column-names"))
    if args.user:
        command.append("--user=" + args.user)
    return command


def mysql_query(args: argparse.Namespace, statement: str) -> str:
    result = subprocess.run(mysql_args(args), input=statement.encode("utf-8"),
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if result.returncode:
        raise RuntimeError(result.stderr.decode("utf-8", errors="replace").strip())
    return result.stdout.decode("utf-8", errors="strict").strip()


def import_catalog(args: argparse.Namespace) -> None:
    rows = read_manifest(IMAGE_DIR / "manifest.csv")
    features, source_sha = read_features(args.binary, set(range(1, 17)))
    image_hashes = {int(row["radiationSourceIndex"]): hashlib.sha256(
        (IMAGE_DIR / row["imageFile"]).read_bytes()).hexdigest() for row in rows}
    # 先检查目标数据库，避免连接错实例时静默新建同名数据库。
    if mysql_query(args, "SELECT DATABASE();") != "realtime_gis_map":
        raise RuntimeError("当前连接的不是 realtime_gis_map，已中止导入")
    mysql_query(args, (ROOT / "db" / "radiation_source_catalog.sql").read_text(encoding="utf-8"))
    counts = mysql_query(args, "SELECT (SELECT COUNT(*) FROM radiation_source_device_images), "
                               "(SELECT COUNT(*) FROM radiation_source_feature_profiles);")
    if counts != "0\t0":
        existing_images = mysql_query(args,
            "SELECT image_id,image_sha256,image_bytes=OCTET_LENGTH(image_data) "
            "FROM radiation_source_device_images ORDER BY image_id;").splitlines()
        existing_features = mysql_query(args,
            "SELECT radiation_source_index,image_id,source_file_sha256,feature_origin,is_verified "
            "FROM radiation_source_feature_profiles ORDER BY radiation_source_index;").splitlines()
        expected_images = [f"{source_id}\t{image_hashes[source_id]}\t1" for source_id in range(1, 17)]
        expected_features = [f"{source_id}\t{source_id}\t{source_sha}\tsynthetic_demo\t0"
                             for source_id in range(1, 17)]
        if existing_images == expected_images and existing_features == expected_features:
            print("16 张图片及对应演示特征已存在，校验通过，无需重复写入")
            return
        raise RuntimeError("目标表已包含不同数据（图片数/特征数：" + counts.replace("\t", "/") +
                           "）；为保护现有记录，导入脚本不会覆盖，请先检查数据库")

    statements = ["START TRANSACTION;"]
    for row in rows:
        source_id = int(row["radiationSourceIndex"])
        image_bytes = (IMAGE_DIR / row["imageFile"]).read_bytes()
        image_sha = image_hashes[source_id]
        statements.append(
            "INSERT INTO radiation_source_device_images "
            "(image_id, device_name_zh, device_category, image_file_name, mime_type, "
            "image_sha256, image_bytes, image_data) VALUES (" +
            ",".join((str(source_id), sql_text(row["deviceNameZh"]),
                      sql_text(row["deviceCategory"]), sql_text(row["imageFile"]),
                      sql_text(row["mimeType"]), sql_text(image_sha),
                      str(len(image_bytes)), "0x" + image_bytes.hex())) + ");")
        statements.append(
            "INSERT INTO radiation_source_feature_profiles "
            "(profile_id, radiation_source_index, image_id, rf_min_mhz, rf_max_mhz, "
            "pw_min_ns, pw_max_ns, pri_min_ns, pri_max_ns, doa_azimuth_center_deg, "
            "doa_azimuth_tolerance_deg, doa_elevation_min_deg, doa_elevation_max_deg, "
            "observation_count, source_file_sha256, feature_origin, is_verified) VALUES (" +
            ",".join([str(source_id)] * 3 + profile_values(features[source_id]) +
                     [sql_text(source_sha), sql_text("synthetic_demo"), "FALSE"]) + ");")
    statements.append("COMMIT;")
    mysql_query(args, "\n".join(statements))
    verified = mysql_query(args, "SELECT COUNT(*), SUM(image_bytes), "
                                 "SUM(image_bytes = OCTET_LENGTH(image_data)) "
                                 "FROM radiation_source_device_images;")
    print("已导入图片/总字节/长度校验通过：" + verified.replace("\t", " / "))
    print("演示特征：" + mysql_query(args,
        "SELECT COUNT(*) FROM radiation_source_feature_profiles "
        "WHERE feature_origin='synthetic_demo' AND is_verified=FALSE;"))


def match_image(args: argparse.Namespace) -> None:
    if args.record_file:
        if any(value is not None for value in
               (args.rf_mhz, args.pw_ns, args.pri_ns, args.doa_az_deg, args.doa_el_deg)):
            raise ValueError("--record-file 模式下不再填写手动 RF/PW/PRI/DOA 参数")
        source_id, args.rf_mhz, args.pw_ns, args.pri_ns, args.doa_az_deg, args.doa_el_deg = \
            record_query_values(args.record_file, args.record_index)
        print(f"查询文件中的第 {args.record_index} 条记录（源编号 {source_id}），仅按参数匹配")
    elif any(value is None for value in (args.rf_mhz, args.pw_ns, args.pri_ns, args.doa_az_deg)):
        raise ValueError("手动查询须提供 RF、PW、PRI 和 DOA 方位角")
    rf = Decimal(args.rf_mhz)
    pw = int(args.pw_ns)
    pri = int(args.pri_ns)
    az = Decimal(args.doa_az_deg)
    el = Decimal(args.doa_el_deg) if args.doa_el_deg is not None else None
    if not all(value.is_finite() for value in (rf, az) + ((el,) if el is not None else ())):
        raise ValueError("参数中不能包含 NaN 或无穷大")
    az %= 360
    if rf <= 0 or pw <= 0 or pri <= 0:
        raise ValueError("RF、PW、PRI 必须为正值")
    az_distance = f"LEAST(ABS({az}-p.doa_azimuth_center_deg), " \
                  f"360-ABS({az}-p.doa_azimuth_center_deg))"
    differences = [
        f"ABS({rf}-(p.rf_min_mhz+p.rf_max_mhz)/2)/GREATEST((p.rf_max_mhz-p.rf_min_mhz)/2,1)",
        f"ABS({pw}-(p.pw_min_ns+p.pw_max_ns)/2)/GREATEST((p.pw_max_ns-p.pw_min_ns)/2,1)",
        f"ABS({pri}-(p.pri_min_ns+p.pri_max_ns)/2)/GREATEST((p.pri_max_ns-p.pri_min_ns)/2,1)",
        az_distance + "/GREATEST(p.doa_azimuth_tolerance_deg,1)",
    ]
    conditions = [f"{rf} BETWEEN p.rf_min_mhz AND p.rf_max_mhz",
                  f"{pw} BETWEEN p.pw_min_ns AND p.pw_max_ns",
                  f"{pri} BETWEEN p.pri_min_ns AND p.pri_max_ns",
                  az_distance + " <= p.doa_azimuth_tolerance_deg"]
    if el is not None:
        conditions.append(f"{el} BETWEEN p.doa_elevation_min_deg AND p.doa_elevation_max_deg")
        differences.append(
            f"ABS({el}-(p.doa_elevation_min_deg+p.doa_elevation_max_deg)/2)/"
            "GREATEST((p.doa_elevation_max_deg-p.doa_elevation_min_deg)/2,1)")
    score = "ROUND(100*(1-(" + "+".join(differences) + f")/{len(differences)}),2)"
    columns = "p.radiation_source_index,i.image_id,i.device_name_zh,i.device_category," \
              "i.image_file_name,i.mime_type," + score
    if args.output_image:
        columns += ",HEX(i.image_data)"
    sql = ("SELECT " + columns + " FROM radiation_source_feature_profiles p "
           "JOIN radiation_source_device_images i ON i.image_id=p.image_id WHERE " +
           " AND ".join(conditions) + " ORDER BY 7 DESC,p.profile_id LIMIT 1;")
    row = mysql_query(args, sql)
    if not row:
        print("没有落入已登记特征范围的图片；未强行返回相似设备")
        return
    fields = row.split("\t")
    print("匹配编号/图片编号/设备示意/类别/文件/MIME/排序分数：" + " / ".join(fields[:7]))
    print("匹配类型：模拟样例，未经真实设备验证")
    if args.output_image:
        destination = Path(args.output_image)
        destination.write_bytes(bytes.fromhex(fields[7]))
        print("图片已保存：" + str(destination.resolve()))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mysql-bin", help="mysql 客户端可执行文件路径")
    parser.add_argument("--defaults-extra-file", help="仅本机保存的 MySQL 凭据文件")
    parser.add_argument("--login-path", help="mysql_config_editor 创建的登录路径")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=3306)
    parser.add_argument("--user", help="数据库用户名；也可写入登录路径或凭据文件")
    subcommands = parser.add_subparsers(dest="action", required=True)
    import_parser = subcommands.add_parser("import", help="建表并导入 16 张图片及演示特征")
    import_parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    match_parser = subcommands.add_parser("match", help="用 RF/PW/PRI/DOA 参数查找图片")
    match_parser.add_argument("--rf-mhz")
    match_parser.add_argument("--pw-ns")
    match_parser.add_argument("--pri-ns")
    match_parser.add_argument("--doa-az-deg")
    match_parser.add_argument("--doa-el-deg")
    match_parser.add_argument("--record-file", type=Path,
                              help="从 RadiationSourceDesc 二进制记录提取查询参数")
    match_parser.add_argument("--record-index", type=int, default=0,
                              help="从 0 开始的记录序号，配合 --record-file 使用")
    match_parser.add_argument("--output-image", type=Path)
    subcommands.add_parser("preview", help="不连接数据库，预览即将导入的 16 项特征")
    args = parser.parse_args()
    try:
        if args.action == "import":
            import_catalog(args)
        elif args.action == "match":
            match_image(args)
        else:
            rows = read_manifest(IMAGE_DIR / "manifest.csv")
            features, _ = read_features(DEFAULT_BINARY, set(range(1, 17)))
            for row in rows:
                source_id = int(row["radiationSourceIndex"])
                print(f"{source_id:02d} {row['deviceNameZh']} {profile_values(features[source_id])}")
    except (FileNotFoundError, ValueError, RuntimeError) as error:
        print("错误：" + str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
