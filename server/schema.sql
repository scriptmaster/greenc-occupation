CREATE TABLE IF NOT EXISTS occupation_devices (
    id text PRIMARY KEY,
    token_digest bytea UNIQUE NOT NULL,
    username text UNIQUE NOT NULL,
    display_name text NOT NULL,
    email text NOT NULL DEFAULT '',
    device_name text NOT NULL,
    windows_user text NOT NULL,
    mac_address text NOT NULL,
    is_admin boolean NOT NULL DEFAULT false,
    approved boolean NOT NULL DEFAULT true,
    created_at timestamptz NOT NULL DEFAULT now(),
    last_seen timestamptz NOT NULL DEFAULT now()
);

ALTER TABLE occupation_devices ADD COLUMN IF NOT EXISTS approved boolean NOT NULL DEFAULT true;
ALTER TABLE occupation_devices ADD COLUMN IF NOT EXISTS is_developer boolean NOT NULL DEFAULT false;
ALTER TABLE occupation_devices ADD COLUMN IF NOT EXISTS afk boolean NOT NULL DEFAULT false;

CREATE TABLE IF NOT EXISTS occupation_roles (
    id text PRIMARY KEY,
    name text NOT NULL,
    editor boolean NOT NULL DEFAULT false,
    devops boolean NOT NULL DEFAULT false,
    cloud boolean NOT NULL DEFAULT false
);
CREATE UNIQUE INDEX IF NOT EXISTS occupation_roles_name ON occupation_roles (lower(name));

CREATE TABLE IF NOT EXISTS occupation_device_roles (
    device_id text NOT NULL REFERENCES occupation_devices(id) ON DELETE CASCADE,
    role_id text NOT NULL REFERENCES occupation_roles(id) ON DELETE CASCADE,
    PRIMARY KEY (device_id, role_id)
);

-- The initial built-in role copies legacy grants only when this role is first created.
WITH legacy_role AS (
    INSERT INTO occupation_roles (id, name, editor, devops, cloud)
    VALUES ('developer', 'Developer', true, true, true)
    ON CONFLICT (id) DO NOTHING
    RETURNING id
)
INSERT INTO occupation_device_roles (device_id, role_id)
SELECT device.id, legacy_role.id FROM occupation_devices device CROSS JOIN legacy_role
WHERE device.is_developer;

CREATE TABLE IF NOT EXISTS occupation_engage (
    id text PRIMARY KEY,
    label text NOT NULL,
    url text NOT NULL,
    domains text[] NOT NULL,
    enabled boolean NOT NULL DEFAULT false
);
INSERT INTO occupation_engage (id, label, url, domains) VALUES
    ('whatsapp', 'WhatsApp', 'https://web.whatsapp.com/', ARRAY['web.whatsapp.com']),
    ('linkedin', 'LinkedIn', 'https://www.linkedin.com/messaging/', ARRAY['linkedin.com']),
    ('instagram', 'Instagram', 'https://www.instagram.com/direct/inbox/', ARRAY['instagram.com'])
    ON CONFLICT DO NOTHING;

CREATE TABLE IF NOT EXISTS occupation_rooms (
    id text PRIMARY KEY,
    name text UNIQUE NOT NULL,
    owner_id text NOT NULL REFERENCES occupation_devices(id),
    locked boolean NOT NULL DEFAULT false,
    created_at timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS occupation_room_managers (
    room_id text NOT NULL REFERENCES occupation_rooms(id) ON DELETE CASCADE,
    device_id text NOT NULL REFERENCES occupation_devices(id) ON DELETE CASCADE,
    PRIMARY KEY (room_id, device_id)
);

CREATE TABLE IF NOT EXISTS occupation_invitations (
    room_id text NOT NULL REFERENCES occupation_rooms(id) ON DELETE CASCADE,
    device_id text NOT NULL REFERENCES occupation_devices(id) ON DELETE CASCADE,
    expires_at timestamptz NOT NULL,
    PRIMARY KEY (room_id, device_id)
);

CREATE TABLE IF NOT EXISTS occupation_sprints (
    id text PRIMARY KEY,
    starts_on date NOT NULL,
    ends_on date NOT NULL,
    finalized boolean NOT NULL DEFAULT false,
    closed integer NOT NULL DEFAULT 0,
    deferred integer NOT NULL DEFAULT 0,
    remaining integer NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS occupation_tasks (
    id text PRIMARY KEY,
    title text NOT NULL,
    description text NOT NULL DEFAULT '',
    status text NOT NULL CHECK (status IN ('todo', 'in_progress', 'in_review', 'closed', 'deferred')),
    sprint_id text REFERENCES occupation_sprints(id),
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS occupation_task_sprint ON occupation_tasks(sprint_id);

CREATE TABLE IF NOT EXISTS occupation_update_policy (
    singleton boolean PRIMARY KEY CHECK (singleton),
    minimum_version text NOT NULL DEFAULT '',
    updated_at timestamptz NOT NULL DEFAULT now()
);
INSERT INTO occupation_update_policy(singleton) VALUES (true) ON CONFLICT DO NOTHING;
