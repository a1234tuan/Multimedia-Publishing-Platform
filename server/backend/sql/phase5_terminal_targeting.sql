-- Run after phase2_image_publication.sql on the application database.
CREATE TABLE IF NOT EXISTS media_terminal (
    terminal_id VARCHAR(64) NOT NULL,
    terminal_name VARCHAR(80) NOT NULL,
    client_ip VARCHAR(64) NOT NULL DEFAULT '',
    current_title VARCHAR(120) NOT NULL DEFAULT '',
    logged_out TINYINT(1) NOT NULL DEFAULT 0,
    last_seen_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    created_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (terminal_id),
    KEY idx_media_terminal_last_seen (last_seen_at DESC)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

SET @target_migration = IF(
    EXISTS (SELECT 1 FROM information_schema.columns WHERE table_schema = DATABASE()
            AND table_name = 'media_publication' AND column_name = 'target_terminal_id'),
    'SELECT 1',
    'ALTER TABLE media_publication
        ADD target_terminal_id VARCHAR(64) NULL AFTER resource_id,
        ADD KEY idx_media_publication_target (status, target_terminal_id, published_at DESC, id DESC)'
);
PREPARE media_target_stmt FROM @target_migration;
EXECUTE media_target_stmt;
DEALLOCATE PREPARE media_target_stmt;

START TRANSACTION;

SET @media_root = (SELECT MIN(menu_id) FROM sys_menu WHERE parent_id = 0 AND path = 'media');

INSERT INTO sys_menu (menu_name, parent_id, order_num, path, component, route_name, menu_type, perms, icon, create_by, create_time)
SELECT '终端监控', @media_root, 2, 'terminal', 'media/terminal/index', 'MediaTerminal', 'C',
       'media:terminal:list', 'monitor', 'admin', NOW()
WHERE @media_root IS NOT NULL
  AND NOT EXISTS (SELECT 1 FROM sys_menu WHERE parent_id = @media_root AND path = 'terminal');

COMMIT;
