-- Apply after phase5_terminal_targeting.sql. Manual publications always have a NULL source.
SET @ddl = IF(EXISTS(SELECT 1 FROM information_schema.columns
    WHERE table_schema = DATABASE() AND table_name = 'media_publication' AND column_name = 'auto_source'),
    'SELECT 1',
    'ALTER TABLE media_publication ADD auto_source VARCHAR(32) NULL, ADD UNIQUE KEY uk_publication_auto (auto_source)');
PREPARE phase6 FROM @ddl;
EXECUTE phase6;
DEALLOCATE PREPARE phase6;

CREATE TABLE IF NOT EXISTS media_alarm (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    device_id VARCHAR(32) NOT NULL,
    terminal_id VARCHAR(64) NOT NULL,
    trigger_temp DECIMAL(5,1) NOT NULL,
    started_at TIMESTAMP(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),
    ended_at TIMESTAMP(3) NULL,
    end_reason VARCHAR(20) NULL,
    open_device VARCHAR(32) GENERATED ALWAYS AS (IF(ended_at IS NULL, device_id, NULL)) STORED,
    UNIQUE KEY uk_open_device(open_device),
    KEY idx_device_history(device_id,id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

START TRANSACTION;
SET @media_root = (SELECT MIN(menu_id) FROM sys_menu WHERE parent_id = 0 AND path = 'media');
INSERT INTO sys_menu (menu_name,parent_id,order_num,path,component,route_name,menu_type,perms,icon,create_by,create_time)
SELECT '监控大屏',@media_root,3,'monitor','media/monitor/index','MediaMonitor','C','media:monitor:view','chart','admin',NOW()
WHERE @media_root IS NOT NULL AND NOT EXISTS (SELECT 1 FROM sys_menu WHERE parent_id=@media_root AND path='monitor');
SET @board=(SELECT MIN(menu_id) FROM sys_menu WHERE parent_id=@media_root AND path='monitor');
INSERT INTO sys_menu (menu_name,parent_id,order_num,menu_type,perms,create_by,create_time)
SELECT '控制模拟器',@board,1,'F','media:monitor:control','admin',NOW()
WHERE @board IS NOT NULL AND NOT EXISTS (SELECT 1 FROM sys_menu WHERE perms='media:monitor:control');
INSERT INTO sys_menu (menu_name,parent_id,order_num,menu_type,perms,create_by,create_time)
SELECT '告警画面预览',@board,2,'F','media:monitor:preview','admin',NOW()
WHERE @board IS NOT NULL AND NOT EXISTS (SELECT 1 FROM sys_menu WHERE perms='media:monitor:preview');
COMMIT;
