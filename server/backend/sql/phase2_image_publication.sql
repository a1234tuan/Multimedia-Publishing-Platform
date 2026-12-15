-- Run after phase2_text_publication.sql.
CREATE TABLE IF NOT EXISTS media_asset (
    id CHAR(36) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    content_type VARCHAR(40) NOT NULL,
    size_bytes BIGINT NOT NULL,
    created_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

SET @image_migration = IF(
    EXISTS (SELECT 1 FROM information_schema.columns WHERE table_schema = DATABASE()
            AND table_name = 'media_publication' AND column_name = 'resource_id'),
    'SELECT 1',
    'ALTER TABLE media_publication
        ADD resource_id CHAR(36) CHARACTER SET ascii COLLATE ascii_bin NULL,
        ADD KEY idx_publication_resource_status (resource_id, status),
        ADD CONSTRAINT fk_publication_resource FOREIGN KEY (resource_id) REFERENCES media_asset(id)'
);
PREPARE media_image_stmt FROM @image_migration;
EXECUTE media_image_stmt;
DEALLOCATE PREPARE media_image_stmt;

START TRANSACTION;
UPDATE sys_menu SET menu_name = '通知管理'
WHERE component = 'media/publication/index' AND perms = 'media:publication:list';

INSERT INTO sys_menu (menu_name, parent_id, order_num, menu_type, perms, create_by, create_time)
SELECT '上传图片', page.menu_id, 6, 'F', 'media:publication:upload', 'admin', NOW()
FROM sys_menu page
WHERE page.component = 'media/publication/index' AND page.perms = 'media:publication:list'
  AND NOT EXISTS (
      SELECT 1 FROM sys_menu WHERE parent_id = page.menu_id AND perms = 'media:publication:upload'
  );
COMMIT;
