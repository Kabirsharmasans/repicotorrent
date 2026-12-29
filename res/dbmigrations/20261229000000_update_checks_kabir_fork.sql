/*
    Point update checks at Kabirsharmasans/repicotorrent GitHub releases.
    A user-set custom URL is preserved.
*/

UPDATE setting
    SET value = CASE
            WHEN value IS NULL OR value = default_value
            THEN '"https://api.github.com/repos/Kabirsharmasans/repicotorrent/releases/latest"'
            ELSE value
        END,
        default_value = '"https://api.github.com/repos/Kabirsharmasans/repicotorrent/releases/latest"'
    WHERE key = 'update_checks.url';
