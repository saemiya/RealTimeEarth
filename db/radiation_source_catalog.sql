-- MySQL 8.0 / realtime_gis_map。图片与数值特征分表，避免匹配查询读取 BLOB。
-- 由 tools/radiation_source_catalog.py 导入 16 张演示图片及对应的模拟特征。

CREATE TABLE IF NOT EXISTS radiation_source_device_images (
    image_id SMALLINT UNSIGNED NOT NULL,
    device_name_zh VARCHAR(80) NOT NULL,
    device_category VARCHAR(40) NOT NULL,
    image_file_name VARCHAR(200) NOT NULL,
    mime_type VARCHAR(32) NOT NULL,
    image_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    image_bytes INT UNSIGNED NOT NULL,
    image_data LONGBLOB NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (image_id),
    UNIQUE KEY uq_radiation_image_sha256 (image_sha256)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS radiation_source_feature_profiles (
    profile_id SMALLINT UNSIGNED NOT NULL,
    radiation_source_index SMALLINT UNSIGNED NOT NULL,
    image_id SMALLINT UNSIGNED NOT NULL,
    rf_min_mhz DECIMAL(10,2) NOT NULL,
    rf_max_mhz DECIMAL(10,2) NOT NULL,
    pw_min_ns BIGINT UNSIGNED NOT NULL,
    pw_max_ns BIGINT UNSIGNED NOT NULL,
    pri_min_ns BIGINT UNSIGNED NOT NULL,
    pri_max_ns BIGINT UNSIGNED NOT NULL,
    doa_azimuth_center_deg DECIMAL(6,2) NOT NULL,
    doa_azimuth_tolerance_deg DECIMAL(6,2) NOT NULL,
    doa_elevation_min_deg DECIMAL(6,2) NOT NULL,
    doa_elevation_max_deg DECIMAL(6,2) NOT NULL,
    observation_count INT UNSIGNED NOT NULL,
    source_file_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    feature_origin VARCHAR(32) NOT NULL DEFAULT 'synthetic_demo',
    is_verified BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (profile_id),
    UNIQUE KEY uq_radiation_source_index (radiation_source_index),
    KEY idx_radiation_rf_range (rf_min_mhz, rf_max_mhz),
    KEY idx_radiation_pw_range (pw_min_ns, pw_max_ns),
    KEY idx_radiation_pri_range (pri_min_ns, pri_max_ns),
    KEY idx_radiation_image_id (image_id),
    CONSTRAINT fk_radiation_feature_image FOREIGN KEY (image_id)
        REFERENCES radiation_source_device_images (image_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
