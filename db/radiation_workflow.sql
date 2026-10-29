-- MySQL 8 / realtime_gis_map. Qt 的 ensureWorkflowSchema() 使用同一结构自动建表。
-- 观测组 ID 是跨导入批次的主键；文件内 source_index 仅在该批次唯一。
CREATE TABLE IF NOT EXISTS import_batches (
    batch_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    file_name VARCHAR(255) NOT NULL,
    file_sha256 CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    total_records BIGINT UNSIGNED NOT NULL,
    invalid_records BIGINT UNSIGNED NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_file_hash(file_sha256)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS observed_source_groups (
    observation_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    batch_id BIGINT UNSIGNED NOT NULL,
    source_index SMALLINT UNSIGNED NOT NULL,
    record_count BIGINT UNSIGNED NOT NULL,
    located_count BIGINT UNSIGNED NOT NULL,
    first_toa BIGINT UNSIGNED NOT NULL,
    last_toa BIGINT UNSIGNED NOT NULL,
    rf_mhz DOUBLE NOT NULL,
    pw_ns BIGINT UNSIGNED NOT NULL,
    pri_ns BIGINT UNSIGNED NOT NULL,
    doa_az_deg DOUBLE NOT NULL,
    doa_el_deg DOUBLE NOT NULL,
    center_lon DOUBLE NULL,
    center_lat DOUBLE NULL,
    track_summary_json LONGTEXT NOT NULL,
    db_profile_id SMALLINT UNSIGNED NULL,
    db_category VARCHAR(40) NULL,
    db_image_id SMALLINT UNSIGNED NULL,
    review_category VARCHAR(40) NULL,
    review_revision INT UNSIGNED NOT NULL DEFAULT 0,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uq_batch_source(batch_id, source_index),
    FOREIGN KEY(batch_id) REFERENCES import_batches(batch_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS classification_results (
    result_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    observation_id BIGINT UNSIGNED NOT NULL,
    method VARCHAR(20) NOT NULL,
    model_version VARCHAR(100) NOT NULL,
    candidates_json LONGTEXT NOT NULL,
    explanation TEXT NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_classification_observation(observation_id, result_id),
    FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS review_decisions (
    review_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    observation_id BIGINT UNSIGNED NOT NULL,
    category VARCHAR(40) NOT NULL,
    reviewer VARCHAR(80) NOT NULL,
    reason TEXT NOT NULL,
    revision INT UNSIGNED NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uq_review_revision(observation_id, revision),
    FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS priority_targets (
    target_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(120) NOT NULL,
    category VARCHAR(40) NOT NULL,
    image_id SMALLINT UNSIGNED NULL,
    priority VARCHAR(20) NOT NULL,
    notes TEXT NOT NULL,
    created_by VARCHAR(80) NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS priority_target_observations (
    target_id BIGINT UNSIGNED NOT NULL,
    observation_id BIGINT UNSIGNED NOT NULL,
    linked_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY(target_id, observation_id),
    UNIQUE KEY uq_target_observation(observation_id),
    FOREIGN KEY(target_id) REFERENCES priority_targets(target_id),
    FOREIGN KEY(observation_id) REFERENCES observed_source_groups(observation_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS priority_target_edits (
    edit_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    target_id BIGINT UNSIGNED NOT NULL,
    previous_name VARCHAR(120) NOT NULL,
    new_name VARCHAR(120) NOT NULL,
    previous_priority VARCHAR(20) NOT NULL,
    new_priority VARCHAR(20) NOT NULL,
    previous_notes TEXT NOT NULL,
    new_notes TEXT NOT NULL,
    editor VARCHAR(80) NOT NULL,
    reason TEXT NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_target_edits(target_id,edit_id),
    FOREIGN KEY(target_id) REFERENCES priority_targets(target_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
