-- a comment
/* another */
CREATE TABLE people (id INTEGER PRIMARY KEY, name VARCHAR(40) NOT NULL DEFAULT 'it''s');
SELECT COUNT(*), "name" FROM people WHERE id >= 10 AND name LIKE '%a_' ORDER BY id DESC;
INSERT INTO people VALUES (1, NULL);
