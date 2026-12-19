-- A executer UNE SEULE FOIS dans SQL Developer (utilisateur zeineb).
-- Si Linda a deja cree la colonne dans la meme base, NE PAS relancer les 2 premieres lignes.
ALTER TABLE animal ADD presence_cage NUMBER(1) CHECK (presence_cage IN (0,1));
COMMIT;

-- Verification : l'animal numero 7 doit exister avec id = 7
SELECT id_animal, nom_animal, presence_cage FROM animal WHERE id_animal = 7;
