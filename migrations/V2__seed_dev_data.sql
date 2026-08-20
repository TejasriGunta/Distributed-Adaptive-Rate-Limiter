-- ============================================================
--  V2__seed_dev_data.sql
--  Seed data for local development only.
-- ============================================================

INSERT INTO client_configs (client_id, algorithm, rate_per_second, burst_size, window_seconds)
VALUES
    ('dev-client-1', 'GCRA',          100, 200, 60),
    ('dev-client-2', 'TOKEN_BUCKET',   50, 100, 60)
ON CONFLICT (client_id) DO NOTHING;
