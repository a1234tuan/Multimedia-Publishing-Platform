-- Run after the RuoYi seed scripts on the application database.
CREATE TABLE IF NOT EXISTS media_publication (
    id BIGINT NOT NULL AUTO_INCREMENT,
    title VARCHAR(120) NOT NULL,
    type VARCHAR(16) NOT NULL DEFAULT 'text',
    content TEXT NOT NULL,
    status VARCHAR(16) NOT NULL DEFAULT 'draft',
    version INT NOT NULL DEFAULT 1,
    created_by VARCHAR(64) NOT NULL,
    created_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at TIMESTAMP(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    published_at TIMESTAMP(6) NULL,
    PRIMARY KEY (id),
    KEY idx_media_publication_feed (status, published_at DESC, id DESC),
    CONSTRAINT chk_media_publication_status CHECK (status IN ('draft', 'published'))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

START TRANSACTION;

INSERT INTO sys_menu (menu_name, parent_id, order_num, path, route_name, menu_type, icon, create_by, create_time)
SELECT '信息发布', 0, 4, 'media', 'MediaPublishing', 'M', 'message', 'admin', NOW()
WHERE NOT EXISTS (SELECT 1 FROM sys_menu WHERE parent_id = 0 AND path = 'media');

SET @media_root = (SELECT MIN(menu_id) FROM sys_menu WHERE parent_id = 0 AND path = 'media');

INSERT INTO sys_menu (menu_name, parent_id, order_num, path, component, route_name, menu_type, perms, icon, create_by, create_time)
SELECT '文字通知', @media_root, 1, 'publication', 'media/publication/index', 'MediaPublication', 'C',
       'media:publication:list', 'message', 'admin', NOW()
WHERE NOT EXISTS (SELECT 1 FROM sys_menu WHERE parent_id = @media_root AND path = 'publication');

SET @media_page = (SELECT MIN(menu_id) FROM sys_menu WHERE parent_id = @media_root AND path = 'publication');

INSERT INTO sys_menu (menu_name, parent_id, order_num, menu_type, perms, create_by, create_time)
SELECT actions.label, @media_page, actions.sort_order, 'F', actions.permission_key, 'admin', NOW()
FROM (
    SELECT '新建草稿' AS label, 1 AS sort_order, 'media:publication:add' AS permission_key
    UNION ALL SELECT '编辑通知', 2, 'media:publication:edit'
    UNION ALL SELECT '发布通知', 3, 'media:publication:publish'
    UNION ALL SELECT '撤销发布', 4, 'media:publication:withdraw'
    UNION ALL SELECT '读取展示列表', 5, 'media:display:read'
) AS actions
WHERE NOT EXISTS (
    SELECT 1 FROM sys_menu WHERE parent_id = @media_page AND perms = actions.permission_key
);

INSERT INTO sys_role (role_name, role_key, role_sort, status, create_by, create_time, remark)
SELECT '信息展示端', 'media_display', 3, '0', 'admin', NOW(), '仅允许读取已发布的信息'
WHERE NOT EXISTS (SELECT 1 FROM sys_role WHERE role_key = 'media_display' AND del_flag = '0');

INSERT INTO sys_role_menu (role_id, menu_id)
SELECT r.role_id, m.menu_id
FROM sys_role r
JOIN sys_menu m ON m.parent_id = @media_page AND m.perms = 'media:display:read'
WHERE r.role_key = 'media_display' AND r.del_flag = '0'
  AND NOT EXISTS (SELECT 1 FROM sys_role_menu rm WHERE rm.role_id = r.role_id AND rm.menu_id = m.menu_id);

COMMIT;
