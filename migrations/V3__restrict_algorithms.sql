-- Restrict existing databases to the two supported algorithms.

DELETE FROM client_configs
WHERE algorithm NOT IN ('TOKEN_BUCKET', 'GCRA');

ALTER TABLE client_configs
    DROP CONSTRAINT IF EXISTS client_configs_algorithm_check;

ALTER TABLE client_configs
    ADD CONSTRAINT client_configs_algorithm_check
    CHECK (algorithm IN ('TOKEN_BUCKET', 'GCRA'));
