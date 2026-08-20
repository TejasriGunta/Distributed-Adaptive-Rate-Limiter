-- ============================================================
--  V1__initial_schema.sql
--  Applied automatically on startup by the C++ service's built-in
--  migration runner (darl::db::MigrationRunner) -- a small, dependency-free
--  stand-in for Flyway: it tracks applied files in schema_migrations and
--  applies any *.sql file in this directory that hasn't run yet, in
--  lexical (V-number) order, inside a single transaction per file.
--  Naming convention preserved from the original project:
--  V{version}__{description}.sql
-- ============================================================

CREATE EXTENSION IF NOT EXISTS "uuid-ossp";

-- ── client_configs ───────────────────────────────────────────
CREATE TABLE IF NOT EXISTS client_configs (
    id              UUID PRIMARY KEY DEFAULT uuid_generate_v4(),
    client_id       TEXT NOT NULL UNIQUE,
    algorithm       TEXT NOT NULL DEFAULT 'GCRA'
                        CHECK (algorithm IN ('TOKEN_BUCKET','SLIDING_WINDOW','FIXED_WINDOW','GCRA')),
    rate_per_second INTEGER NOT NULL DEFAULT 100,
    burst_size      INTEGER NOT NULL DEFAULT 200,
    window_seconds  INTEGER NOT NULL DEFAULT 60,
    is_active       BOOLEAN NOT NULL DEFAULT TRUE,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_client_configs_client_id ON client_configs (client_id);
CREATE INDEX IF NOT EXISTS idx_client_configs_active    ON client_configs (is_active) WHERE is_active = TRUE;

-- ── rate_limit_audit_log ─────────────────────────────────────
-- current_count is BIGINT from the start (the original Java project shipped
-- it as INTEGER in V1 and widened it in V3 after hitting overflow under
-- sliding-window sorted-set counts; the C++ port starts correct).
CREATE TABLE IF NOT EXISTS rate_limit_audit_log (
    id              BIGSERIAL PRIMARY KEY,
    client_id       TEXT NOT NULL,
    decision        TEXT NOT NULL CHECK (decision IN ('ALLOWED','REJECTED')),
    algorithm       TEXT NOT NULL,
    limit_applied   INTEGER NOT NULL,
    current_count   BIGINT NOT NULL,
    redis_shard     TEXT,
    trace_id        TEXT,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_audit_client_created ON rate_limit_audit_log (client_id, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_audit_decision        ON rate_limit_audit_log (decision, created_at DESC);

-- ── updated_at trigger ───────────────────────────────────────
CREATE OR REPLACE FUNCTION set_updated_at()
RETURNS TRIGGER LANGUAGE plpgsql AS $$
BEGIN
    NEW.updated_at = NOW();
    RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_client_configs_updated_at ON client_configs;
CREATE TRIGGER trg_client_configs_updated_at
    BEFORE UPDATE ON client_configs
    FOR EACH ROW EXECUTE FUNCTION set_updated_at();
